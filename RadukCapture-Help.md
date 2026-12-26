# RadukCapture Help & Reference
### Built for the stars

---

## Read this first — safety

This telescope is shared with family, including children. These rules come
before everything else in this document.

**Never point the telescope at the Sun.** Not for a moment, not "just to
check", not with sunglasses on. An 8-inch telescope gathers roughly 800 times
more light than an eye does. Looking through it at the Sun destroys sight
instantly, permanently, and without any pain to warn you. It will also cook
the camera and can set the inside of the tube smouldering. There is no safe
way to do this with this equipment and no accessory here that makes it safe.
**If the Sun is above the horizon, the telescope stays capped and parked.**

The app enforces this (3.3.132): no GoTo, from any window, ends within 20°
of the Sun or passes that close on the way while the Sun is up. A refused
slew says why. The GoTo panel's refusal offers one way past it, a *solar
session*, for the day a full-aperture solar filter is fitted to the front of
the telescope and the finder is capped. Without that filter, always answer No.

**Wait until it is properly dark.** If the Sun is visible anywhere in the sky,
it is not time yet.

**Never push, pull or twist the telescope by hand while it is powered on.**
It moves itself with motors, and forcing it strips the gears — an expensive,
permanent repair. To move it, use the arrow keys or the hand controller.

**The stop key is `Space`.** `Esc` does the same thing. Either one halts all
telescope movement immediately, from any window, at any time. If anything at
all looks wrong — the telescope moving when it should not, a cable pulling
tight, a noise you do not recognise, or you are simply not sure — **press
`Space` first and work out why afterwards.** Nothing is damaged by stopping.
Plenty can be damaged by hesitating.

**Mind the cables.** Several cables run from the telescope to the computer. As
the telescope turns to follow the sky they can wrap around the mount or pull a
plug out mid-session. The app watches for this and warns you (see *Cord wrap*),
but look at the actual cables now and then. Never let one go taut.

**It is heavy and top-heavy.** The tube alone is about 6 kg on a tripod that
can tip if knocked. Do not lean on it, hang anything from it, or let anyone
swing on the tripod legs. Keep the legs where nobody will trip over them in
the dark.

**Use red light.** A white torch or a phone screen at full brightness ruins
everyone's night vision for about twenty minutes. Press `N` for the app's
night-vision mode.

---

## First night: a walkthrough for someone who has never done this

Written for someone who has never used a telescope. Follow it in order. You do
not need to understand any of the words to get a picture of a planet.

**What you are doing:** pointing a telescope at a planet, getting it sharp, and
recording a short video of it. Later, software stacks the good frames of that
video into one clean photograph. You are not taking a single photo — you are
collecting thousands of slightly-wobbly ones.

**Why it wobbles:** you are looking through 100 km of moving air. The planet
boils and shimmers. This is called *seeing*, and it is the reason for all the
machinery here. Nothing is broken when the image wobbles.

### 1. Put the telescope outside early

An hour before you want to look, carry the telescope outside and take the cap
off. Glass and metal that are warmer than the night air make heat ripples
inside the tube that blur everything. Nothing you do later fixes this, so give
it time. Forty-five minutes is a minimum; ninety is better.

### 2. Switch on and start the app

Power the mount, plug the camera and focuser into the computer, then start
RadukCapture. It finds the equipment by itself.

If something is missing it says so plainly and tells you which cable to check.
A list appearing is normal and not a failure — read it, fix what it names, and
press **Re-check now**. The list updates live, so you can stand at the
telescope and watch a line turn green as you plug something in.

### 3. Teach the mount where it is pointing

The telescope does not know which way it is facing when it wakes up. Until it
does, it cannot follow anything and **it will refuse to track**.

On the hand controller: **Align → Quick Align**, and accept the prompts. This
needs no stars and takes under a minute.

**Start RadukCapture first, then Quick Align** (phase 199.4). When the app
connects to a mount that is not aligned it sets the hand control's clock (and
the site, when `rig.ini` has it) from the PC, which is what Quick Align then uses; a hand control set up
to take its time and site from the app needs the app running. While you walk
through Quick Align the app keeps running: the mount is not stopped, moves are
not locked, and when the hand control finishes, the log says `Alignment: the
hand control now reports ALIGNED`, READY's Alignment row turns green, and home
is recorded where Quick Align left the mount. Nothing needs restarting.

**An old alignment is worse than none.** If the hand controller says it's
already aligned but the mount or tube has moved since, its model of the sky is
wrong: every GoTo reports "complete" and points somewhere else, the horizon on
2026-11-23. Power-cycle the mount and run Quick Align again. Quick Align
before the app starts is fine (phase 199.2): the readiness list shows it as
aligned and RECHECK reads it again. The app warns when a GoTo to a planet or
the Moon leaves nothing in the frame, which is how an old alignment shows. If you skip this, everything later
appears to work and then quietly does not — this is the single most common
reason a night produces nothing.

### 4. Choose something to look at

Press `G` for the GoTo panel. It lists what is up tonight, brightest first,
and greys out anything below the horizon.

**Good first targets:** the Moon (enormous, bright, impossible to miss),
Jupiter, Saturn. **Not for a first night:** anything faint or fuzzy — galaxies
and nebulae need a different technique entirely.

Pick one and press **GoTo**. The telescope swings round. Let it finish.

### 5. Find it on the screen

Look at the preview. You may see the planet immediately, or you may see
nothing at all, which is normal — the camera sees a patch of sky about the
width of a pencil held at arm's length.

If the screen looks empty:

- Press `B` a couple of times for `BOOST ×2` and `×4`. This brightens the
  display so a dim smudge becomes visible. It does not change what is recorded.
- Nudge the telescope with the **arrow keys** and watch for something moving
  through the frame.
- Open `MOUNT CTRL` and watch the motion plot at the bottom while you
  press an arrow key. If the trail does not move, the telescope is not
  moving — which is a different problem from being pointed at the wrong
  patch of sky, and worth knowing before you hunt any further.
- Check that the lens cap is off. This catches everybody eventually.

A planet looks like a small bright blob at this stage, probably fuzzy. That is
expected — it is not focused yet.

Once it is somewhere on the screen, **`Ctrl` + click on it** to bring it to
the middle, rather than nudging it there with the arrow keys. See
**Centring by clicking** below for what it needs first.

### 6. Get it sharp

Press `A` for autofocus. The focuser steps through a range, measures sharpness
at each position, and drives to the best one. **It takes about a minute. Let it
finish.**

When it is done it reports what it found. If it says the focus got worse and it
has gone back to where it started, that is the app being honest rather than
failing — read what it suggests and try again. If it says focus was *not
bracketed*, the true focus lies outside the range it searched: focus roughly by
hand first, then run it again.

You can also focus by hand with `,` and `.` while watching the picture.

### 7. Watch before you record

Press `B` until the display says `STACK 10 BEST`. The app now keeps the
sharpest recent frames, lines them up, and averages them. The picture goes
quieter and detail that was lost in the shimmer appears — Saturn's rings
separating from the disc, cloud bands on Jupiter.

Two numbers appear top-right: `LIVE` for the single frame, `STACK` for the
combined one. **Higher means sharper.** Watch `STACK` for half a minute. If it
is drifting down, the air is getting worse, and waiting is better than
recording.

### 8. Record

Set a length — a minute or two is plenty — and press **RECORD**. Display
effects switch off automatically so the raw frames are saved untouched.

Then stop, and you are done. The video is in the captures folder, ready for
stacking software.

### If you get stuck

Everything in *Troubleshooting* below is written as a symptom you would
actually notice, not a technical fault name. Look for the one that sounds like
what you are seeing.

---

## What the numbers mean

A beginner will reasonably ask whether a number is good. Honest answers:

| Reading | What it is | What is good |
|---------|-----------|--------------|
| `LIVE` / `STACK` | Sharpness of one frame, and of the stacked frames. A gradient measure, corrected for noise and brightness. | **Relative only.** There is no universal good value. Watch whether it rises or falls as you change focus or as the night goes on. Higher is sharper. |
| `DETAIL` (phase 185) | The finest detail the quick-look stack holds, in arcseconds, beside the finest the aperture can pass at all (`limit`, 0.56" for 203 mm). Shown only while a STACK mode runs; every recording is measured either way, and its best goes in its observation record and FITS header. | **Smaller is finer.** It reads the stack in 16 bits on the colour sensor's 2x2 grid, so at 0.2"/px it cannot read finer than about 0.8" even when the air and the focus are perfect: use it to compare runs, not to chase the limit. Not yet checked against finished images (185.2). |
| `SEEING` (phase 188) | Seeing in arcseconds, worked out every 5 seconds in the mode `SeeingMode` names: `planet` from the target's own motion (shown with `~` on a planet, where it is rough), or `DIMM` from a printed two-hole mask that splits a star. `SHAKE 6.3 Hz` means something was ringing at that rate and that part was left out; a notice names the likely cause (the mount swaying below 2 Hz, the tube or tripod ringing up to 20 Hz, a fan or motor above), at most once every 10 minutes. The same figure is in the status window's `SEEING` row, in Browser mode, in REPORT, and as each recording's median in its observation record. | **Smaller is better**, in the same units as a seeing forecast: under 1" is good for this aperture. An exposure over 10 ms smears the jitter, so the figure is shown as `~` (rough) then too. Not yet checked under the sky. |
| `Seeing n/10` | How this moment compares with the best frame of the last few seconds | **Relative, not absolute (v1.2.2).** It touches 10 whenever a frame is the best seen recently, so it does NOT say whether tonight is a good night - it says whether right now is a good moment. Watch how far it DIPS: steady air stays near 9-10, poor air swings down to 5 or below. |
| `FPS` | Frames per second being captured | Higher is better — more frames to choose from. Shorter exposures raise it. |
| `DROPS` | Frames lost before reaching the disk | Should be **0**. Anything else means a USB or disk problem, and those frames are gone. |
| `TRK` | Whether the mount is following the sky | Must say **ON**. If it says OFF, the planet drifts out of frame within a minute or two. |
| Focuser position | Raw step count of the focus motor | Meaningless on its own. Only the number at best focus matters, and it changes with temperature. |
| Motion plot `"/s` | How fast the telescope is moving right now | Zero when parked with tracking off. Any non-zero value while you hold an arrow key means the command is getting through. |

**The most important thing to understand about sharpness numbers:** they are
only comparable to *other readings taken the same night on the same target*.
They are not a score out of anything, and they changed scale in v1.2.0, so
numbers remembered from earlier sessions no longer compare.

---

## Notes for the assistant

This file is loaded as reference context for the AI assistant. If you are that
assistant, helping someone who does not know this equipment:

**What you can see.** Alongside this file you are given a live session
snapshot: the time, the target and profile in use, the mount's RA/Dec/Alt/Az
and whether it is tracking, gain, exposure, FPS, the seeing score, the
**capture format and whether it is a crop**, the capture limit, **which
display modes are altering the image**, focuser position and temperature,
recording state, tonight's visible objects with their remaining imaging
windows, and the captures already recorded. The filter fitted to the camera
is in your identity block. Use those numbers rather than asking for them, and
do not state a number that is not in them.

**Safety is not negotiable.** If the Sun is up, or could be, refuse to help
point the telescope anywhere and say why. If the person describes a cable
pulling tight, the mount making a grinding noise, or movement they did not
ask for, tell them to press `Space` before anything else.

**Assume no vocabulary.** Say "the knob that moves the focus" rather than
"the EAF", "how steady the air is" rather than "seeing", unless they use the
term first. Explain a word the first time you need it, once.

**Check alignment early.** When someone reports the planet drifting out of
frame, that the mount will not track, or that `TRK` shows OFF, the cause is
almost always that Quick Align was never run. Ask before suggesting anything
more elaborate.

**Give one step at a time** and say what they should expect to see, so they can
tell whether it worked. "Press `A`. The focuser will hum and move for about a
minute — let it finish" is useful. A list of six steps is not.

**Do not invent numbers.** There is no good value for the sharpness readings.
If asked whether a reading is good, explain that it is relative and tell them
what to compare it against.

**Dim results are usually the sky, not the rig.** Poor seeing, a tube that has
not cooled, or a target low to the horizon explain most disappointing nights,
and no setting fixes them. Say so rather than suggesting changes that will not
help.

**Be straight about failure.** This app reports honestly when autofocus made
things worse or when a check did not pass. Relay that plainly instead of
softening it — a beginner who is told everything is fine when it is not learns
to distrust the whole thing.

**Know what the app cannot see.** It has no way to detect which filter is on
the camera, whether the dust cap is off, or whether the tube has cooled. The
filter is the one that silently changes a number: every dispersion figure
assumes the configured band. If someone says they changed or removed a
filter, tell them to set it in SETUP before trusting any ADC reading. Do not
guess a band from the target or the season.

**Autofocus is not a find-focus-from-anywhere button.** It searches ±3000
steps around wherever the focuser already is. If someone is far out of focus,
they need to get roughly sharp by hand first, or it will report `focus not
bracketed` — which is it working correctly, not failing.

**The display stretch is not an exposure change.** If someone says the image
looks too dark or too flat, the stretch (`L`, and the Black/White sliders) is
the first thing to try, because it costs nothing and changes no data. Raising
gain or exposure to fix how something *looks* makes the recording worse.

**Dark and flat correction change the preview, not the recording.** If
someone asks why their saved file looks noisier than the screen, that is why
and it is correct. A master only applies at the resolution and bit depth it
was taken at; the status line says so when it does not.

**Check the display line before blaming the camera.** Several modes change
only what the image *looks* like and nothing about what is captured: RAW
debayer makes it greyscale, night vision makes it red, single-channel makes
it a grey version of one colour, display FX brightens it, and a framing shot
makes it briefly bright and noisy. The snapshot lists whichever of these are
on, and says `Display: normal` when none are. So when someone reports a
picture that looks wrong, read that line first. If it says normal, the
display is not the cause and the cause is exposure, focus, or the sky. If it
lists something, name it and say which key turns it off — do not send them
hunting through the camera sliders for a fault that is not there.

**Do not promise what is not built.** There is no AVI output, no
polar-alignment assistant, no Bahtinov or multi-star FWHM focus aid, no image
annotation and no stellar photometry. Dark and flat correction exist but only
change the preview, so darks for the final image still belong in the stacker.
The section "What is not built yet" is the list. Say it plainly and say what
to do instead.

**Selecting a target sets the camera up.** Picking an object on the map or
in GoTo loads that target's profile: gain, exposure, resolution, bit depth,
focus position. So if someone asks "what settings should I use for Jupiter",
the answer is usually "pick Jupiter and it is already done". If the picture
then looks wrong, it is the profile that wants editing, not the sliders —
sliders changed by hand are lost on the next load unless they press SAVE.

**A crop is recoverable; say so.** The session snapshot tells you the format
and marks it `CROPPED` when it is narrower than the sensor, so you do not
have to ask. If someone says the view has gone narrow, or that they cropped
and cannot get back, the answer is the `FULL` button on the top bar. Do not
suggest restarting the app. If they ask about data rate or
file size, the controls are the resolution buttons and `8b`/`16b`; the USB
slider in the CAMERA section is a different thing and does not change what a
frame contains.

---

## Quick Key Reference

Keys work **whatever window or panel has focus**. Before v1.1.5 they only
reached the mount while the main window was focused, so clicking a text field
or opening Help silently killed them until you clicked the preview again.

Both `Esc` and `Space` stop the mount, and both work unconditionally. Until
v1.1.8 `Space` was listed here but bound to nothing, and `Esc` exited
fullscreen instead of stopping - so there was no stop key at all while
fullscreen.

**When the mount stops answering.** If the hand control stops replying (a
cable pulled, the hand control switched off or restarted), RadukCapture
notices within about 12 seconds. It stops any move it had started, stops
showing the last position as if it were current, and locks moves: no GoTo,
jog, guide pulse or satellite pass goes out, and the notification bar says
**Mount moves locked** with the reason. The same lock comes on if the app
itself froze long enough for the mount's watchdog to stop it. Stopping is
never locked. The lock stays on when the mount starts answering again, so
nothing moves by surprise: check the cable, then press `Space` or `Esc`, which
stops everything else first and then unlocks moves. If the mount is still
silent, the bar says so and moves stay locked.

Since phase 219.2 (2026-12-24, not yet tried on the rig, clear-night item
177) the app also reopens the mount's serial port while the link is lost:
8 seconds after the loss, then 16 and 32 seconds later, then once a minute
for as long as it lasts (`[NexStarMount] Link lost: reopened COM3` in the
log). A USB serial adapter that dropped off the bus and came back is a new
device that the old connection never hears, so before this only a
disconnect and connect found it. Plug it back into the same USB socket, so
Windows gives it the same COM port. A reopen never moves anything: when the
mount answers again the bar says **The mount answers again. Moves are still
locked**, and `Space` or `Esc` unlocks them as before.

**One exception: the command palette (`Ctrl+K`).** While it is open, keys
type into it. `Esc` closes it and does nothing else, because the emergency
stop also ends a recording, and dismissing the palette mid-run must not do
that. Press `Esc` again to stop. The palette closes as soon as you click
anywhere else, and the STOP buttons always work. Its first entry is the
emergency stop.

| Key | Action |
|-----|--------|
| `Space` | Emergency stop all mount movement, a GoTo the hand control is running included |
| `Esc` | Emergency stop (works in fullscreen too; `F11` exits fullscreen). It also ends a survey or a mosaic |
| `Arrow keys` | Jog the mount (hold to slew, release to stop) |
| `?` | Toggle this Help window |
| `Ctrl+K` | **Command palette.** Type part of what you want ("hist", "night", "snap"), `Up`/`Down` to choose, `Enter` to run. Shows each command's own key. Anything that moves the telescope or focuser asks for `Enter` twice. |
| `A` | Toggle Autofocus (start / abort) |
| `B` | Cycle Display FX (Normal → Boost ×2 → Boost ×4 → Stack 3/5/10) |
| `Shift+B` | Live stack sharpening: off → low → medium → high (only while a STACK mode is on) |
| `C` | Toggle Clipping Warning Overlay |
| `F` / `Shift+F` | Focus step **outward**: fine / coarse (the profile's step sizes). For both directions use `+`/`-` and `]`/`[` |
| `Shift+S` | Framing shot — boost gain and exposure for 5s, then restore |
| `Ctrl+Shift+S` | **End the solar session**: the Sun guard is back on at once. See **Sun guard** under the GoTo panel. |
| `F11` | Toggle fullscreen |
| `G` | Open GoTo panel |
| `Shift+G` | **Recall a past capture** — pick its file and the telescope goes back to it. See **Going back to a previous capture**. |
| `Ctrl+Shift+G` | After a recall, put the target back where it sat **in that capture's frame**. |
| `H` | Cycle Channel Mode (All → Red → Green → Blue → All) |
| `M` | Open Map (Sky Map) |
| `Ctrl+M` | Show or hide the **pointing-model points** on the sky maps. Hidden by default; a new point shows them for a minute on its own (3.3.150). |
| `Ctrl+Shift+X` | **Clear the pointing model.** Press twice within 5 seconds. The old points are kept as `data\pointing_model.csv.bak`. GoTos are uncorrected until new ALIGNs, solves or locks teach it again (and, since 2026-12-06, a lock that is held: a point every 3 degrees the target travels while it stays centred) (3.3.150). |
| `F11` *(in the Sky Map window)* | Fill the display the map is on, with no title bar. `Esc` or `F11` again to come back. See **Putting the Sky Map on its own screen**. |
| `Ctrl+Shift+Home` | **Bring every window back to the main screen.** Works from anywhere, even with the app in the background. See **The multi-monitor workspace**. |
| `Ctrl+Shift+End` | **Save the current arrangement** as the layout to open with. |
| `Shift+H` | Open the **Telemetry deck** (212.0); on the open deck, show its **histogram** alone, and again for all five panels. Not yet tried on the rig. |
| `Shift+Q` | Open the **Telemetry deck**; on the open deck, its **sharpness and seeing** alone. |
| `Shift+T` | Open the **Telemetry deck**; on the open deck, its **focus and temperature** ribbons alone. In the deck, `A` opens the **Focus and temperature window** (the AF run curve and focus against temperature). |
| `Shift+D` | Open the **Telemetry deck**; on the open deck, its **capture** panel alone (buffer, retro ring, frame rate, write speed, frames, lost). |
| `Ctrl+Shift+D` | **Run tonight's darks.** The first press shows which dark sets tonight's lights need; cap the scope and press again within a minute to record them. See *RUN DARKS* in the history. |
| `Ctrl+Shift+T` | **Throughput test.** Cap the camera and stop any recording. The first press says what it will run: the full sensor at 8 bits three times, a smaller frame, and the full sensor at 16 bits, 60 s each at 0.1 ms with high-speed on and USB at its ceiling. Press again within a minute to run it. Each run becomes a row in `data\qualification_throughput.md`, in the shape of QUALIFICATION.md's frame-rate table, and the camera is put back as it was. ESC stops it. |
| `Ctrl+Shift+K` | **Retro-record.** Save the last seconds the camera saw, kept in RAM while `rig.ini` `RetroSeconds` is above 0, to `<target>_retro_<time>.ser` in the captures folder, with an observation record marked `capture = retro`. Recording is not touched. Off until `RetroSeconds` is set. The status window (`Shift+D`) shows how many seconds are held. Not yet sky tested. |
| `Ctrl+Shift+R` | **Report a problem to Claude** — describe what happened, press SEND, and carry on; the app gathers the evidence and sends it to Claude Code on this PC (3.3.44). Also REPORT on the left rail. |
| `Shift+W` | Close or reopen the **weather window** — the whole reading (cloud, temperature, humidity, wind, gusts, dew, pressure, seeing, verdict), where it came from and how old, and ↻ REFRESH (3.3.45). `W` alone is still the advisories. |
| `Shift+R` | Close or reopen the **SKY RUN window** — start, watch and stop the unattended test night (3.3.45). `R` alone is still the reticle. |
| `Shift+A` | **ADC alignment window** — for dialling in a dispersion corrector. Inert unless *ADC fitted* is ticked on the READY screen. Until phase 132.7 this key also started or stopped autofocus. |
| `Shift+V` | **Share view** — the image alone, filling a second screen, for people who are not you. See **The share view**. |
| `Ctrl+Shift+V` | Share view in and out of a **movable window**. Works from the control screen, which is the point. |
| `Shift+M` | **A second sky map**, on the control screen, so the first can stay where other people can see it. |
| `N` | Night vision — red preview and HUD. Remembered between sessions |
| `W` | **W**atch — occasional advice from the local AI. Off by default |
| `L` | **L**evels — display stretch on/off, for comparing the two |
| `Shift+L` | Automatic display stretch on/off: the view stretched for the eye on the target (on by default). See [Display stretch](#display-stretch) |
| `P` | Pause / Resume recording |
| `Q` | Toggle Quality Bar Graph |
| `R` | Reticle: off → crosshair → circle → rings → box → off |
| `S` | Save Snapshot (PNG) |
| `E` | Open or close **Before REC**, the checklist for the next recording (220.0). See **The checklist before REC**. |
| `U` | **Clear the view** — hide everything drawn over the image except the reticle. Remembered between sessions |
| `V` | Toggle RGB Align |
| `X` | Toggle Pixel Value Readout |
| `Z` | Cycle Zoom (FIT → 50% → 100% → 200%) |
| `K` | Stac**K** the last finished recording. A SER stacks hidden; a FITS file opens in AutoStakkert's window |
| `Shift+K` | Open the last finished recording in the program Windows has for that file type |
| `J` | **J**upiter: the central meridians now, then the next two days as one list in time order (the Red Spot's transits with their ±, the moons' transits, shadows, occultations and eclipses, and IMCCE's mutual events, overlaps named), then the mutual events of the next 7 days for IMCCE's PHEMU campaign, all judged for this site. See *Jupiter's Red Spot, moons and shadows* and *Mutual events* below |
| `Shift+J` | Record the next mutual event, with the clock checked and the settings locked; again to cancel. Asks twice |
| `↑↓←→` | Jog mount (hold to slew) |
| `+` / `-` | Fine focus step out / in (the profile's fine step; `=` and the numpad's `+` work too) |
| `]` / `[` | Coarse focus step out / in (the profile's coarse step) |
| `Esc` | Close popup panels |
| Mouse wheel | Zoom preview in/out |
| `Ctrl` + click on the image | **Put that spot in the middle.** Needs a guide calibration first; it says so if there is none. See **Centring by clicking**. |
| `[HW]` toolbar button | **Connect or disconnect the camera, focuser and mount.** Shows how many are connected. See **Connecting hardware without restarting**. |

---

## Connecting hardware without restarting

The `[HW]` button on the toolbar says how many of the three devices are
talking to the app — `3/3`, `2/3`, `1/3`, or `OFF` — and it is bold whenever
anything is connected.

Press it and it does the sensible thing for the state you are in:

- **Not everything connected** → it connects what is missing, and leaves alone
  what is already working. This is the one you want when the mount was
  switched on late, or a cable was in the wrong socket, or the camera dropped
  off USB mid-session. You do not lose the camera to go and fetch the mount.
- **All three connected** → it disconnects all three, in the order that is safe:
  recording stopped first, then tracking, then the mount, the focuser and the
  camera. This is the end-of-session press, before you unplug anything.

If a capture is recording when you press it to disconnect, it asks first —
disconnecting closes the file where it is.

**Read the message, not the button.** Afterwards the notification bar says what
actually happened, and it names anything still missing: "Connected camera,
focuser — still no mount" means the telescope is not going to track, however
much of the rest came up. The bar is amber unless all three are connected, for
exactly that reason.

The mount is re-chosen each time rather than merely reopened, so a reconnect
can find CPWI if it has since been started, or the hand control on a different
COM port than last time — Windows moves those when a cable goes into a
different socket.

---

## Centring by clicking

Hold `Ctrl` and click anything on the image, and the telescope moves so that
spot is in the middle of the frame.

It is not a guess. The app learned how the image responds to the mount during
**guide calibration** — it pulsed the mount east, watched which way the picture
went, then pulsed north and watched again. That measurement already contains
everything awkward about the arrangement: which way round the camera sits in
the focuser, the mirror flip of the optical train, and the direction each axis
runs. A click can therefore be exact in a way that jogging by hand is not,
because a jog moves the mount and you have to work out for yourself which way
that pushes the picture.

**What it needs**

- A **guide calibration**. Run it once per session — it is part of the
  tracking workflow, and if there is none the notification says so and nothing
  moves.
- A **connected mount**.
- The tracker **not already centring**. If the tracking loop is working on the
  target, two things would be steering at once, so the click is refused.

**What it will not do**

- **Long moves.** Beyond about ten seconds of pulsing — roughly an arcminute —
  it refuses and says to slew instead. It does not send a shortened pulse,
  because that lands somewhere nobody asked for, and at this plate scale the
  target can leave the frame entirely.
- **Tiny moves.** A click within a few pixels of the middle does nothing.

Every attempt, including a refused one, is written to the session log with the
pixel clicked and the pulse lengths used, so a move you did not expect can be
read back afterwards.

---

## Panels Overview

### Toolbar (top strip)
Across the top of the preview window, in three groups: acquisition, view, and
capture format.

| Button | Key | Function |
|--------|-----|----------|
| `[CENTROID]` | — | **Acquire the planet**: find, calibrate, centre, lock. Press again to cancel. |
| `[LOCK]` | — | Manual override — force the calibration step |
| `[ROI]` | — | Crop the sensor around a locked planet (not a freehand ROI — drag a box on the preview for that) |
| `[COLOR]` | — | COLOR / RAW debayer. **RAW shows the raw greyscale sensor data** — useful for judging focus, but the image goes monochrome |
| `[MAP]` | `M` | Toggle Sky Map window |
| `[GOTO]` | `G` | Open GoTo panel |
| `[RETICLE]` | `R` | Toggle crosshair reticle overlay; lit, it names the shape |
| `[CLIP]` | `C` | Toggle clipping warning (red flash on saturated pixels) |
| `[GH]` | — | Ghost/frame-stack display FX |
| `[?]` | `?` | Toggle this Help window |
| `[AI]` | — | Toggle the AI assistant chat panel |
| `[FOLLOW]` | — | **ROI following.** On a crop, the app moves the ROI on the sensor to hold the target. While the target is locked the mount slowly brings the window back. With PLANET LOCK off (since 2026-12-12) nothing moves the mount: the window takes all of the drift, which is the way to hold a planet high in the sky when the mount cannot keep it centred. It starts once a disc is in the frame, and not during a Moon map, a sky run or HOME. When the window gets within half a frame of the sensor's edge, or the target is past where the window can go, a notice names the edge (`[FOLLOW] near the sensor's left edge`), at most once a minute: nudge the mount to bring the target back to the middle, before it leaves. While PLANET LOCK is locked, pressing `[FOLLOW]` again steps through who centres the planet: plain `FOLLOW` is the mount (the default), `FOLLOW AUTO` hands the centring to the window above 75 degrees (`RoiFollowHighAltDeg` in `rig.ini`) or when the mount has not brought the planet back to the middle for 30 seconds, and back to the mount when the window nears an edge, the planet drops 5 degrees lower, or after five minutes, `FOLLOW WIN` leaves it all to the window and PLANET LOCK stops correcting the mount. Every handover is gradual, over about ten seconds, so the image does not jump (the log says `[FOLLOW] handing the centring`). One more press turns it off. Not yet sky tested (clear-night item 90). The setting is saved. When the target fills the frame, as the Moon and the Sun do, it holds a patch of the surface instead of a disc, and says so. If the camera does not apply moves during capture, it stops and tells you |
| `[DEROT]` | — | **Derotation limit.** Each recording of a planet or the Sun is told how long it has before rotation blurs detail, from tonight's apparent size and the aperture. Jupiter on this telescope is about three minutes. `WARN` warns when that passes, `STOP` ends the run there. Saved. The Moon has no limit |
| `[RUNS]` | — | **A sequence of runs.** Repeats focus, record and a gap, so a night's runs do not each need a press of RECORD. Each run stops at the derotation window whatever `[DEROT]` says; a target with no window uses the frame or time limit. Pressing it means the target is centred and in focus, so that moment is the sequence's **baseline** (since 3.3.77): the focuser position, sharpness, focuser temperature, altitude, where the target sits in the frame, exposure and gain are logged as `[RUNS] baseline`. There is no sweep before run 1. Every third run it trims focus (since 2026-12-06; never a sweep): it scores where the focuser is and 20 steps each side, moves one step only when a side reads at least 3% better and beyond the frames' noise, and never ends more than 60 steps from the baseline. Exposure is held during a trim. A trim that fails leaves focus where it was; a result further than `RunsFocusMaxDrift` steps (2000) from the baseline still sends the focuser back to it. Each run is logged against the baseline (`[RUNS] run N against the baseline`). Every sequence, however it is started, records its baseline, and none sweeps before run 1. The OUTPUT tab has the same thing in its simplest form (since 2026-12-06): type how many runs beside **RUN** and press it; it records what is in the frame now with the focus and exposure it has, each run as long as the Frames or Sec limit, with no GoTo and no lock. Before each run it checks the target is in frame, above 20° and that the disk has room. Lit, it shows the run under way. Press it again, or RECORD, to stop; the file is closed. Auto-stack is skipped during a sequence. With `AutorunSeeingPct` set (0, off, by default since 2026-12-06), it also waits up to 3 minutes for the seeing to come within that share of the best it has reached tonight, before a focus and before a run, then goes anyway. Whatever it waits for between runs is on the buttons: the toolbar reads `#2 WAIT`, and the OUTPUT tab's button says what for and how long (`STOP #2: SEEING 2:12`, `GAP 0:09`, `WRITING` while the last run goes to disk, `NO TARGET 1:40`), and the log has a line when each wait begins. When it ends it writes `autorun_<date>_<time>.txt` beside the captures, listing the runs best first, so you know which to stack. On Jupiter (phase 144) a focus sweep that falls due while the Red Spot is within 50 minutes of the meridian, or a moon or its shadow is crossing the disc, waits until that ends, 30 minutes at most, while the runs go on; the run list shows what was on the disc for each run, in brackets. Events no moon can do (on the disc longer than a central crossing allows) are left out, and a cache holding any is fetched again (since 2026-12-06, when a bad cache had all four shadows on the disc all night). Set in `rig.ini`: `AutorunRuns`, `AutorunGapSec`, `AutorunRefocusEvery`, `AutorunMinAltDeg`, `AutorunSeeingPct` (0 never waits), `AutorunSeeingHoldSec`, `AutorunPrimeDeferMin` (0 never waits), `RunsFocusMaxDrift` |
| `[DEROT]` | — | **Derotation limit.** Each recording of a planet or the Sun is told how long it has before rotation blurs detail, from tonight's apparent size and the aperture. Jupiter on this telescope is about three minutes. `WARN` warns when that passes, `STOP` ends the run there. With `STOP` (and always in `[RUNS]`), pressing RECORD changes OUTPUT's limit to what the window allows, so the frame count and the time left are what will really happen: 100000 frames asked, a 2:43 window at 300 fps, and the box reads 48900 while it records (since 3.3.78). A time limit longer than the window becomes the window. Your own figure comes back when the recording ends, and SAVE keeps your figure, not the window's. Saved. The Moon has no limit |
| `[RUNS]` | — | **A sequence of runs.** Repeats focus, record and a gap, so a night's runs do not each need a press of RECORD. Each run stops at the derotation window whatever `[DEROT]` says; a target with no window uses the frame or time limit. It focuses first and every third run, with AE on. Before each run it checks the target is in frame, above 20° and that the disk has room. Lit, it shows the run under way. Press it again, or RECORD, to stop; the file is closed. Auto-stack is skipped during a sequence. With `AutorunSeeingPct` set (0, off, by default since 2026-12-06), it also waits up to 3 minutes for the seeing to come within that share of the best it has reached tonight, before a focus and before a run, then goes anyway. Whatever it waits for between runs is on the buttons: the toolbar reads `#2 WAIT`, and the OUTPUT tab's button says what for and how long (`STOP #2: SEEING 2:12`, `GAP 0:09`, `WRITING` while the last run goes to disk, `NO TARGET 1:40`), and the log has a line when each wait begins. When it ends it writes `autorun_<date>_<time>.txt` beside the captures, listing the runs best first, so you know which to stack. On Jupiter (phase 144) a focus sweep that falls due while the Red Spot is within 50 minutes of the meridian, or a moon or its shadow is crossing the disc, waits until that ends, 30 minutes at most, while the runs go on; the run list shows what was on the disc for each run, in brackets. Set in `rig.ini`: `AutorunRuns`, `AutorunGapSec`, `AutorunRefocusEvery`, `AutorunMinAltDeg`, `AutorunSeeingPct` (0 never waits), `AutorunSeeingHoldSec`, `AutorunPrimeDeferMin` (0 never waits) |
| `[STACK]` | `K` | Stack the last finished recording. A SER runs hidden and exits; a FITS file opens in AutoStakkert's window |
| `[BRWSR]` | — | **Open Browser mode, already signed in.** Browser mode (called Dash until December 2026) is the page that mirrors the app in a web browser, on this PC, a phone or a tablet. It connects to this PC by itself; see **Browser mode** |
| `[STATS]` | — | **Every session at once.** Reads all session logs, capture records and the pointing map, and opens one page in the browser: totals, each target, each night, and whether the pointing map helps. Real nights and emulator sessions are shown apart |
| `FULL` | — | **Whole sensor, 3840x2160** - the widest field, and the way back from any crop |
| `1920` | — | 1920x1080 |
| `1280` | — | 1280x960 - what `[ROI]` crops to |
| `640` | — | 640x480 - smallest frame, highest frame rate |
| `8b` | — | 8-bit capture (RAW8). Half the data; the normal choice for planets |
| `16b` | — | 16-bit capture (RAW16). Headroom for stacking, twice the data rate |
| `EXIT` | — | Graceful shutdown (confirms if recording) |

Buttons highlight (bold) when their feature is active. The live resolution and
bit depth each carry a dot, so you can see at a glance what you are recording.

### Getting the field back (capture format)

`FULL` exists because a crop used to be a one-way door. `[ROI]` and a dragged
box both narrow the sensor read-out, and until v1.2.3 nothing widened it
again - the only way back to a full field was to restart the app. Press
`FULL` and you are back. `480` is the tightest preset, a 480x360 centre crop:
room for Jupiter at this rig's scale, with space left for `[FOLLOW]` to move it.

Resolution changes keep whatever is in the **middle** of the frame in the
middle of the frame, so widening the field to find a planet that has drifted
out does not also move the field somewhere else.

Changing either setting **closes the current recording**, because a SER file
cannot change format part-way through and the rest of it would be unreadable.
Set the format before you start, not during. If you were recording, a new
file is opened at the new format.

**Which bit depth?** 8-bit for planets: the frames are half the size, so the
disk and USB keep up at high frame rates, and stacking hundreds of frames
recovers the precision anyway. 16-bit when a single frame has to carry the
detail - long exposures, faint targets, or anything you intend to stretch
hard afterwards. The data rate doubles, so watch `LOST` in the status bar.

**Not the same as USB bandwidth.** That is a separate slider in the CAMERA
section of the control panel (40-100%), and it controls how hard the camera
pushes the USB bus, not how much data each frame holds. Lower it if frames
are dropping.

---

## Control Panel Sections

All sections are collapsible — click the section header to expand/collapse.

### IMAGE
- **DARK / FLAT / CLEAR** — Build or clear calibration masters. See [Dark and flat frames](#dark-and-flat-frames).
- **Black / White sliders** — Display stretch. See [Display stretch](#display-stretch).
- **ZOOM: FIT / FULLSCR** — Switch between fit-to-window and fullscreen preview.
- **RGB ALIGN** — Toggle atmospheric dispersion correction on the display. It works out the colour spread from the mount's altitude (the Edlen refractivity model, over your filter's band) and moves blue and red back onto green, together by exactly that spread (3.3.41; before, it moved them 1.5 times too far, which looked like a double image). It moves them along the zenith's direction in the frame, set by rig.ini `CameraZenithAngleDeg` (default 180: zenith toward the bottom). With `ADCFitted=1`, only the Manual slider applies, because the ADC is doing the correcting. Display only — SER data is unaffected.
- **Manual slider** — Fine-tune the RGB align offset ±20px on top of the auto value. Center position = 0px offset.
- HUD shows `RGB ALIGN +N px` in amber when active.
- **[FX] NORMAL** — Cycle Display FX modes (see Display FX section below). Also `B` key.
- **[N] NIGHT** — Toggle Night Vision Mode (red-tinted preview for dark adaptation). Also `N` key. HUD shows `NIGHT VISION` in red when active.
- **[H] CH: ALL** — Cycle single-channel display mode: All → Red → Green → Blue. Shows selected channel as grayscale. Display only — SER data unaffected. Also `H` key. HUD shows channel label in cyan when active.

### CAMERA
The **Exposure** slider covers **0.001 ms to 60 ms**, which spans planetary
work including the auto-exposure assistant's 50 ms ceiling. Longer exposures
are set through the profile editor, which accepts up to 60 s.

- **Gain** — ASI678MC gain (0–600). HCG threshold at 182 — above this gain, the camera switches to high-conversion-gain mode.
- **Exposure** — Exposure time in ms (0.1ms–10000ms).
- **Gamma** — Camera gamma (1–100, 50 is neutral). Greyed and marked `n/a` if the camera does not list the control.
- **WB Red / WB Blue** — White balance for the red and blue channels.
- **USB** — USB bandwidth limit (40–100%). Reduce if you see USB errors during recording.
- **AE OFF / AE ADV / AE AUTO** — Auto-Exposure modes:
  - `AE OFF` — Manual control only.
  - `AE ADV` — Advisory mode: suggests gain/exposure changes but does not apply them.
  - `AE AUTO` — Automatically adjusts gain and exposure to bring the planet's highlights to 185–215 DN. It raises exposure to about 20 ms, then gain, so a dim target keeps a short exposure. The sliders follow what it sets.
  - It measures the planet itself, not the whole frame (phase 140.1): the brightest part of whatever stands clear of the sky, and how much of *that* is clipped. It used to read the whole frame, which on a small planet is mostly sky, so it kept adding light. With nothing in the frame it holds and shows `AE: held for no target in the frame`.
  - Each planet has an **exposure band** (phase 140.2), a shortest and longest exposure. AUTO lengthens the exposure up to the band's longest before it adds gain, and to dim it lowers gain first and shortens the exposure no further than the band's shortest: gain brightens the picture, but only exposure collects light. Starting bands: Jupiter 4-12 ms, Saturn 8-25, Mars 3-10, Venus 1-5, Mercury 1-8, Uranus 10-50, Neptune 15-50, the Moon 1-10. They are starting points, not measurements; set your own in the profile's `.ini` under `[exposure_band]` (`floor_ms`, `ceiling_ms`) after the exposure ladder on a clear night.

Every slider has a box beside it. Type a value and press Enter; Escape restores the current value, and a value out of range clamps and shows the clamp.

AE holds during a recording. **AUTO FOCUS** on a planet or the Moon first sets that target's standard exposure and gain (below, under Autofocus Routine), keeps AE's hands off for the whole run, and afterwards puts AE back the way it was. On any other target it turns AE to AUTO, waits up to 20 seconds for it to settle, holds it for the sweep, and leaves it on afterwards. While it is still on, the autofocus result ends `AE still AUTO: check exposure and gain before recording`, because AE goes on changing them until a recording starts. All these settings are written to the record beside each capture.

### USB TELEMETRY
Under CAMERA (phase 197, 3.3.172). Plug something in or pull it, and within
a second the list changes.

Drawn since 2026-12-23 (the owner: "graphic representations"):

- **The advice line** (top, a dot in its colour): the one thing to do, or
  "No USB trouble seen". Red means act, amber means watch. It names only a
  fix this PC can carry out: another controller is suggested only when the
  PC has one, and sharing a controller is advice only when frames drop in
  step with the drive's writes (then: the other controller, or with one
  controller, recording to a drive that is not on USB).
- **The stream bar**: the camera's stream against what its link carries,
  with the **USB %** ceiling as an amber tick. Cyan is comfortable, amber
  within 10% of the ceiling, red over it (estimates).
- **Each controller** (`C1`, its name) is a trunk; each device hangs off it
  on a branch, with a small square on the branch for each **hub** it is
  behind. On the branch: a **speed badge** (`USB3 5G` green, `USB2 480M`
  cyan, `USB1 12M` dim; amber for a USB3 device that came up at USB2), a
  drawing of what it is (camera, focuser, mount, drive, keyboard, mouse,
  serial adapter), its name, and at the right its drive letter or COM port,
  `in use` for the devices the app has open, or its flag. A flag in amber
  or red also puts a bar at the start of the row; a dim note at the right is
  a fact, such as the camera sharing the controller with a drive.
- **GONE**: a device unplugged in the last 10 minutes.
- What does not fit says `+N more: see the log's [USB] lines`. Each
  device's driver and exact port path are in the log's `[USB]` lines.
  Which other program holds a device is not something Windows tells an app,
  so it is not shown.

**What it cannot do.** Electrical noise on a cable is invisible to software:
Windows has no counter for it. So the flags are **stand-ins** for it, the
things that are measurable and that move with a bad layout:

- the camera and a drive on **one controller** (or one hub): the commonest
  cause of dropped frames while recording to a USB drive, flagged when the
  drops line up with the drive's writes;
- a USB3 camera that came up at **USB2 speed** (a cable, hub or front-panel
  port);
- the camera's stream against its link and the **USB %** setting (estimates);
- **dropped frames that line up with disk writes**, second by second, over
  the last two minutes of a recording;
- a device **dropping off the bus** and coming back (three times in 10
  minutes is a loose plug, a marginal cable or a sagging supply);
- what Windows reports: a **problem code** on a device, or a hub port that
  says **over-current**, **not enough power** or **failed to enumerate**.

Every device at start, every plug, unplug and change, and every change of
advice goes to the log as `[USB]` lines and to `telemetry.db`
(`usb_device`, `usb_event`). The emulator lists the PC's real devices but
never writes to `telemetry.db`. The list is read from Windows' device tree
and the hub driver's own state; nothing is asked of the devices themselves,
so it puts no traffic on the bus, and it does not rescan on a timer while a
recording runs.

### FOCUSER
- **Position readout** — Current EAF stepper position (0–500000).
- **State line** — `AT REST`, `MOVING`, or `POSITION NOT TRUSTED` (confirm the position before moving; see the startup check).
- **Step row** — `−5000 −1000 −100 −10 STOP +10 +100 +1000 +5000`, in order, each labelled with the steps it moves. Minus is IN (lower numbers), plus is OUT (higher numbers). A press while the focuser is still moving adds to that move. Every move ends travelling OUT (`FocuserFinalDirection`), so an IN step goes a little past and comes back: that is the backlash being taken up, not an extra move.
- **MOVE TO / GO TO** — Type a position in MOVE TO and press GO TO. The box stays as you typed it; it is not the position readout, and an empty box sends nothing. A move past `FocuserMaxTravelSteps` asks for a second press.
- **Last** — What the last press did: `Last: −10 from 170933 to 170923`, or why it did not move.
- **TEMP** — Current EAF temperature, in the unit chosen in Settings (°F unless you pick °C).
- **`<< < STOP > >>`** — Step buttons: 1K / 10 / manual / 10 / 1K steps.
- **Input box** — Type a target position and click `GO TO` for a direct move.
- **TEMP** — Current EAF temperature, in °F, or °C if you chose Celsius in Settings (PREFS on the rail).
- **AUTO FOCUS** — Runs the built-in V-curve autofocus routine. Steps outward, measures sharpness at each position, fits a parabola, moves to the computed best focus. Abortable mid-run.
- **ADC: severity (N.N")** — Live atmospheric dispersion measurement. Computed from mount altitude using the Edlen 1966 model, with air pressure derived from your site elevation (T=288K). Shows NONE / MINOR / MODERATE / SIGNIFICANT / SEVERE. Use as a guide for when to apply an ADC or use RGB Align.
- **Filter: name (low–high nm)** — The filter the line above assumes is on the camera, and the wavelength band it computed the dispersion across. This is **configured, not detected** — the app has no way to see what is screwed onto the camera. If it is wrong, the ADC figure above is wrong with it, by up to 4×. Change it in **SETUP**. See [Filters](#filters).

### TELESCOPE
- **Mount name / COM port** — Celestron 8SE over the NexStar serial protocol
  (not ASCOM). The port is auto-detected; the one in use is shown here.
- **Az / Alt / RA / Dec** — Live mount coordinates. Azimuth was read from the
  mount and discarded before v1.1.6, so these showed `--`.
- **Drift** (phase 201) — the same drift figures as the mount window's Drift
  line: HC (the hand control against the motor counts) and sky (since the
  first PLANET LOCK after home), with `!` past a warning line. This row was
  an hour-angle readout that was never filled in and only ever read
  `--:--:--`.
- **Cord wrap** — Appears beside the azimuth once the mount has turned more
  than 30° since the cables were dressed, e.g. `184.2°   wrap +210°`. See
  *Cord wrap* below.
- **CABLES OK** — Press after dressing the cables. Zeroes the wrap count, which
  every later warning is measured from.
- **SETUP** — Opens the rig setup view: a plan of where you stand relative to
  the mount, the keep-out sector and the wrap limit, drawn so the stored
  numbers can be checked against the actual garden.
- **READY** — Reopens the readiness check at any time. It appears by itself
  at startup only when something is wrong; this is how you get back to it
  after fixing whatever it flagged.
- **Acquisition status** — While acquiring, this line shows the stage and what
  is holding it up, e.g. `SEARCHING - planet too faint to detect (frame peak
  3%, needs above 8%)`. It updates continuously, not only when you press
  something.
- **MOUNT CTRL** — Opens the floating mount controller (always-on-top).
- **TRK ON/OFF** — Tracking state toggle.
- **PLANET LOCK** — Engages planetary centroid lock mode.
- **TGT / GOTO** — Type a target name (e.g. Jupiter) or coordinates and slew.
- **POINT SOLVE → SYNC** — Takes its own frame, plate-solves it with ASTAP and syncs the mount. A planet exposure shows almost no stars, so the press puts the camera on the full sensor at rig.ini `SolveExposureMs` (2 s) and `SolveGain` (350) for one frame, holds guiding, then puts your frame, crop, exposure, gain and AE back before it solves (a few seconds in all). It answers on the notification bar whether the GoTo window is open or not. It refuses while recording, during AUTO FOCUS, or while a GoTo is still slewing; ESC during the shot stops it and puts everything back. `SolveExposureMs=0` solves the live frame as it is.

### CAPTURE
Holds the target profile and the recording settings together. They used to
be two sections, PROFILE and CAPTURE, which described the same thing from
opposite ends — and because the profile's copies were never pushed into the
boxes, the boxes silently won every time. One section, one set of values.

- **Target** — The profile, with `LOAD` / `SAVE` / `EDIT`. Picking an object
  on the sky map or in GoTo loads the matching profile automatically; see
  [Profiles](#profiles).
- **Prefix** — Base name for output files (e.g. `Jupiter_`). Filled in by a
  profile load, and read back by `SAVE`.
- **Type dropdown** — Frame type: `Light` / `Dark` / `Flat` / `Bias`. Inserted in filename.
- **Format dropdown** — Beside Type: `SER`, `FITS` or `AVI`. SER is the default and is
  what AutoStakkert stacks. AVI (3.3, phase 147) is for programs that want a
  video file: it holds 8-bit frames only, uncompressed and untouched (Y800
  grey, the colour camera's Bayer mosaic as it came off the sensor), so set
  the camera to RAW8. With the camera in 16-bit, choosing AVI warns at once
  and RECORD says why it did not start. Past 1 GB the file goes on in
  OpenDML parts, which every current player and stacker reads. The frame
  rate in the file is the run's measured mean; each frame's own time is in
  the observation record and quality file beside it. PLAY, QUICK STACK and
  auto-stack read SER; open an AVI in AutoStakkert or PIPP yourself. FITS writes one cube per recording, with the
  observation details in its header and each frame's time and sharpness in a
  table after the image. The choice is saved, and a recording already running
  keeps the format it started with. `K` and `[STACK]` open a FITS file in
  AutoStakkert's own window, where you stack it by hand, because AutoStakkert's
  hidden run does not process FITS. Auto-stack is SER only. `Shift+K` opens the
  last recording in whatever program Windows has for that file type.
- **Output directory** — Where recordings are saved (default: `D:\RadukCapture\captures`).
- **TO SER** — At the end of the output-directory row. Converts FITS
  recordings to SER, for PIPP and AutoStakkert: pick one or several `.fits`
  files, and each gets a `.ser` beside it. The conversion runs in the
  background, and its progress shows on the notification bar.
  - Press **TO SER** again to stop. The file in progress is removed; files
    already done are kept.
  - It will not start during a recording. A recording started mid-conversion
    stops it, because both need the disk and the recording comes first.
  - A FITS recording that was never closed (the app went down mid-run) has a
    header claiming no frames. TO SER counts the whole frames in the file and
    keeps them.
  - Each SER is as large as its FITS, so check the free space first.
  - The same conversion is in TOOLS (the rail) as **FITS to SER**, with `--header` to print the header only.
- **PLAY** — Just before TO SER. Opens a `.ser` in the PLAY window, so you
  can look through a recording before PIPP or AutoStakkert see it. You can
  also drop a `.ser` on the main window or on PLAY itself.
  - The slider doubles as a quality trace. Every frame is scored in the
    background, using the same target finder and planet focus measure that
    autofocus uses. Tall bars are the sharp stretches. Red ticks along the
    bottom are frames with no target in them: the planet drifted out, cloud
    came over, or the camera recorded nothing.
  - **Space** play/pause · **←/→** step (Shift ×10, Ctrl ×100) · **Home/End** ·
    **↑/↓** speed · **B** best frame · **S** auto stretch on/off ·
    **C** colour/RAW · **O** open · mouse wheel zoom, drag to pan, double-click
    to fit · **F11** full screen · **Esc** close · **Q** QUICK STACK ·
    **V** stack or frames. Click or drag on the trace to scrub.
  - **QUICK STACK** (or **Q**) stacks the open recording while you keep
    looking: every frame is ranked, the best 25% are lined up on the best
    frame to a fraction of a pixel and averaged in 16 bits. The button shows
    `STACKING 40%` while it works; press it again to stop. The stack then
    shows in the window (**VIEW FRAMES** / **V** goes back) and is saved
    beside the recording as `<name>_quickstack25.fits`, `.csv` and `.ppm`.
    Your master dark (and flat) is applied when it was taken at the
    recording's size and bit depth. `QuickStackPercent` in `rig.ini` changes
    the share. See *QUICK STACK, inside RadukCapture*.
  - The arrow keys step frames here. They do not jog the mount while this
    window has focus.
  - It reads recordings the app never closed (it counts the frames from the
    file size) and 16-bit files from other programs whose byte-order flag is
    wrong. FITS recordings need converting with TO SER first.
- **Frames / Sec radio** — Capture limit mode: by frame count or by time. Also
  set by a profile load — a time-limited profile selects **Sec** for you,
  which it previously did not, so it loaded its seconds into the box and
  still stopped on the frame count.
- **MIN SEEING / GATE** — Quality gate: only record frames where seeing score ≥ threshold. Enable with the GATE checkbox. The setting survives collapsing the section — until v1.2.3 it did not, and collapsing CAPTURE silently switched the gate off.
- **▶ RECORD** — Start recording. Button turns red while recording. Press again to stop.
  - Press `P` while recording to **pause** (amber `⏸ PAUSED` state). Press `P` again to resume.

### STILL IMAGE (TIFF)
Its own section under CAPTURE (3.3, phase 148): one picture, not a video.

- **Data dropdown** — What the picture holds. `RAW (as sent)`: the frame
  exactly as the camera sent it, one grey channel, a colour camera's Bayer
  mosaic untouched, 8-bit or 16-bit as the camera is set, nothing stretched.
  A raw processor (Siril, PixInsight) debayers it its own way; the pattern
  is written in the file's description. `RGB (debayered)`: a colour camera's
  mosaic made into colour here by plain bilinear interpolation, the same
  depth, still linear. Quick to look at, not a stacker's debayer. A mono
  camera always gives RAW. The choice is saved.
- **TAKE TIFF** — Takes the first frame the camera delivers after the press
  and saves it in the output directory as
  `<Prefix>_<date>_<time>_Still_<width>x<height>_<bits>bit_<RAW|RGB>_0001.tif`.
  The line under it and the notification bar say what was saved. The file
  is baseline TIFF, uncompressed, which every image program opens; its
  description records the target, exposure, gain, Bayer pattern, camera,
  sensor temperature and UTC time.
  - TAKE TIFF is greyed out while any video records (a recording, RUNS, an
    autorun, a moon map), and a press still waiting for its frame is
    dropped if a recording starts.
  - At a long exposure it waits for the next whole frame; if none comes
    within 5 seconds plus three exposures it says so.

### STATUS
- **HDD** — Free disk space in GB.
- **BUF** — Write buffer fill level (slots used / total).
- **FPS** — Live frames per second.
- **LOST** — Frames dropped (write buffer overflow).

### HISTOGRAM and TEMPERATURE — moved to the preview (v1.2.4)

Both left the control panel. They are now permanent panels on the live
image itself, one either side of the target, and there is nothing to
expand — see **Side panels** under Preview Overlays.

They moved because they were the wrong shape for this panel: every
section here starts collapsed, so the two readouts you want to watch
continuously were the two you had to open first, and opening them
pushed everything else down. The dark sky either side of a planet was
going spare.

### NOTES  (saved with profile)
- Free-text notes for the current session. **Saved and restored with the active profile** — click SAVE on the profile to persist, click LOAD to restore. Notes are also editable in the profile EDIT dialog.

### DEW HEATER
The **DEW** tab (2026-12-23) drives a **Celestron Smart DewHeater Controller 2x**
through its own USB-C port: two heater outputs, two thermistor jacks for the
straps, a switched 12 V jack, and its own air temperature and humidity sensor.
Plug the USB-C into this PC and power the controller from 12 V. It is found by
its USB id (15A2:A50F); `DewHeaterPort=COM7` under `[Rig]` in rig.ini pins a
port. No other COM port is opened while looking for it. Close CPWI or any
ASCOM driver that holds its port first.

- **What is on each port** — `DewHeater1Name` and `DewHeater2Name` under `[Rig]` in rig.ini, `RING` and `CAMERA` unless you set them (the dew ring on heater 1, the camera's strap on heater 2). The names label everything below, the temperature lines and the telemetry.
- **The strip** — the temperatures on one scale. Red is below the dew point, amber is within 2 °C above it, green is beyond. `DEW` marks the dew point, `AIR` the air, and each strap's thermistor is marked by its name. A strap in the green is keeping its glass dry.
- **HEATER 1 / HEATER 2** — the name, the mode the controller reports, the watts it is putting into the strap, and a bar for its power. Under it, how far that strap is from the dew point, or what is wrong (`SHORTED`, nothing plugged in).
- **A strap you leave OFF still reports.** Its thermistor reads whether the heater is on or not, so the camera's strap can be there for its temperature alone. A heater you left off gets no advice; only every heater off with the air near the dew point does.
- **OFF** — the heater at zero. It is sent as MANUAL at 0, because AUTO at its lowest still heats.
- **MANUAL** — a fixed power, the POWER slider's value.
- **AUTO** — the controller keeps the ring above the dew point by itself, as hard as the AUTO LEVEL slider says (1 gentle, 10 strongest). This is the one to use with a dew ring and its thermistor.
- **POWER** and **AUTO LEVEL** sliders — send when you let go. Moving POWER puts that heater in MANUAL; moving AUTO LEVEL puts it in AUTO.
- **12 V OUTPUT** — switches the controller's 12 V jack.
- **On the temperature panels** — while the controller is connected, the Focus and temperature window, the Telemetry window's first scene and the preview's lower-right panel draw more dotted lines on the TEMP lane: one for each strap's thermistor by its name (`RING`, `CAMERA`) and `SCOPE` (the controller's own air sensor, at the telescope). `CAMERA` is the outside of the camera, where its window would mist; the camera's own `CAM` reading is its sensor, inside, which runs warm. When the weather source has nothing fresh, the controller's dew point and humidity fill the DEW and RH lines. Once a minute telemetry.db gets `dew_controller_air`, `dew_controller_dew_point` and each strap's thermistor (`dew_heater_ring`, `dew_heater_camera`) in its temperature table, and the humidity and each heater's watts and percent as samples.
- The **supply** line goes amber below 11.5 V and red below 11 V or on over current. The advice line under it says the one thing to do, if anything: raise POWER or AUTO LEVEL, press AUTO, check a strap, change the battery.

Connecting never changes a setting. The controller runs on its own settings
whatever RadukCapture does, so closing the app, or pulling the cable, leaves
the heaters as they were. A 4x (Smart DewHeater & Power Controller) is refused
for now: its ports are laid out differently and it has not been tried. The
protocol is Celestron's AUX, which they do not publish. The layouts come from
community work checked on a real 2x, and this app's use of them is clear-night
item 173 until your own unit has answered. The log's `[DEW]` lines say what was
found, sent and acknowledged.

### STORAGE
Under NOTES (2026-12-23): the drives, drawn, so how much room tonight has
is seen without opening anything.

- **The capture drive** (where the output folder is): its letter, what is
  free and the drive's size, and a bar. Grey is used; then **this plan**,
  what the CAPTURE card is set to record (FRAMES or SEC, times RUNS), laid on
  the free part, green when it fits, amber when it would leave under 100 GB,
  red when it does not fit (with a red end mark); the rest is free. Thin
  amber and red ticks mark where 100 GB and 20 GB would be left, the same
  marks the telemetry deck's disk tank uses. The free figure is amber under
  100 GB and red under 20 GB.
- **Recording time**: how long the camera's stream as it is now (frame
  size times frame rate) can record into what is free.
- **The plan**: its size and whether it fits, or how many of the runs would.
  With no limit set it says a run records until you stop it.
- **Memory buffer**: the frames held in RAM on their way to the drive, as a
  bar (green while recording, amber over half full, red over 80%), with the
  **safety stop** (Settings, 95% unless changed) as a red tick, the slots in
  use and free, and while it fills, how long until the stop. It was the RAM
  line under CAPTURE until 2026-12-23.
- **Other drives**: every other fixed drive, smaller, with what is free.

Sizes are decimal (1 GB = 1,000,000,000 bytes). The drives are read every
few seconds on their own thread, so a sleeping USB drive never stalls the
preview; its numbers may be a few seconds old.

---

## The multi-monitor workspace (v1.2.4)

The app counts the displays at launch, loads the layout for that count,
and opens with each window already on the screen it belongs on. Nothing
to arrange by hand at the start of a session.

**Layouts are keyed by how many screens are attached**, not by one saved
arrangement. Five screens get the five-screen layout; plug in only the
laptop panel and it uses the one-screen layout instead. If there is no
layout for the exact number found, it steps *down* to the largest one
that fits, so a five-screen layout still does something sensible on
three and everything ultimately falls back to the one-screen layout.
This matters on a rig whose screens come from two graphics cards: the
set changes when a cable or a driver does, and a single remembered
arrangement would be wrong the moment it did.

The layout lives in **`workspace.ini`** next to the program, written on
first run so it can be edited rather than guessed at:

```ini
[monitors.5]
main   = \\.\DISPLAY5
skymap = \\.\DISPLAY4 maximized
goto   = \\.\DISPLAY2
mount  = \\.\DISPLAY1
help   = \\.\DISPLAY3
aichat = \\.\DISPLAY3
```

Each line is `role = display [maximized] [x,y,w,h]`. The sizes, if given,
are fractions of that screen, so a layout written on one monitor size
still means something on another. **A role with no size is moved, not
resized** — the mount and GoTo panels place their controls at fixed
positions, so stretching one would leave its buttons in a corner of an
empty window. Only the map and the preview actually scale.

**More than one window can name the same screen.** Five screens means
one for the main window and four to share between five panels, so two
of them double up — help and AI chat by default, both being panels you
read occasionally rather than watch. Change the file if you would
rather pair a different two.

### Arrange it by hand, then keep it

Drag the windows wherever you want them and press **`Ctrl+Shift+End`**.
That records exactly where everything is — to the pixel, including which
windows are maximised and which are full screen (F11) — and the app
opens that way from then on. A full-screen window comes back full screen
on the same screen, and F11 still takes it back to its earlier size.
(Not yet tested on the rig. A layout saved before this has no record of
full screen: press `Ctrl+Shift+End` once more after updating.)

**The screen-burn rotation does not change what is saved.** Every 15
minutes the four panel screens swap round, one screen along, with
everything on them: full-screen and ordinary windows alike, each keeping
its size and whether it is full screen. The main screen never moves.
Saving in the middle of that records the screen each window was given,
not the one it happens to be on, so a restart puts everything back on
its own screen. `rig.ini` `[Rig] ScreenRotateMinutes` sets the interval
(0 turns it off).

This is the intended way to set the layout up. A generated default
spreads the windows one per screen because it has nothing better to go
on; it will never guess an arrangement you built deliberately. Saved
entries use the `@x,y,w,h` form, which is exact screen coordinates
rather than fractions, so what you get back is what you had.

The layout in use on this rig gives the histogram window DISPLAY2 and
the sharpness window DISPLAY1, with the map on DISPLAY4, the main window
and mount controller on DISPLAY5, and help, AI chat and GoTo sharing
DISPLAY3. A copy lives in `docs/workspace-5monitor.ini`.

### When a screen comes or goes (v1.2.6)

Unplug a monitor, let one sleep, change a resolution, or have a driver
reset the topology, and the app reapplies the whole saved layout by
itself. No restart, no keystroke.

It **re-places** rather than merely rescuing. A monitor waking from
sleep is by far the commonest case, and its windows should go back
where they belong rather than pile onto the main screen for you to sort
out by hand. Anything still unreachable afterwards is brought home and
the notification bar says so.

What it did goes to the session log, because this fires during exactly
the moments the rig is most fragile — driver installs, resolution
changes, a panel waking — and a 3am misbehaviour has to be diagnosable
the next morning.

A window dragged to a screen with a different scale factor is resized to
match it. Five panels of mixed vintage will not share a scale, and
without this a window keeps its old pixel size and either overflows the
smaller screen or shrinks on the larger one.

### Which GPU the preview is on

The rig drives five screens from two cards. The live preview presents
through whichever adapter drives the screen it is on, so moving it to a
screen hanging off the other card costs a cross-adapter copy on every
single frame — for nothing, since both show the same picture.

The app reads which card drives each screen at startup and names it in
the log:

```
[LAYOUT]   \.\DISPLAY5  1920x1080 at (0,0)  [primary]
[LAYOUT]       driven by NVIDIA GeForce RTX 2060
[LAYOUT]   \.\DISPLAY2  1920x1080 at (-562,1080)
[LAYOUT]       driven by NVIDIA Quadro P1000
```

If the preview ends up on a card other than the primary's, you get one
warning in the notification bar — at startup, and again if a display
change moves it. Once each, never per frame.

This is also why the generated default layout pins the main window to
the primary screen and never moves it. Every other window can go
anywhere; the preview is the one with a cost attached.

### Panels snap together (phase 134.1)

Drag one panel near another or near a screen edge and it snaps flush, so
panels line up without fiddling. This applies to Histogram, Sharpness,
Temperature, Status, ADC, both sky maps, GoTo and the SER player. Resizing
snaps the edge you drag in the same way. No panel goes smaller than 240 by
120. **Hold Shift** while dragging to place a panel freely. `PanelSnap=0` in
`rig.ini` turns snapping off.

**Panels that touch form a group** (phase 134.2). Drag any one of them and
the whole group moves, snapping as one block. Drag the edge two panels share
and both resize, like a splitter, and the joint stays closed. To take a panel
out, **hold Shift as you start dragging it**. Once it is no longer flush, it
has left. A group spread over two monitors with different scaling moves one
panel at a time for now.

**F11 on a panel in a group fills the monitor with the whole group**
(phase 134.3). The panels keep their proportions, lose their title bars, and
leave no gaps, so the group reads as one instrument. Press F11 again to put
every panel back where it was. Esc stays the emergency stop, as everywhere. F11 on a panel that is not in a group still
makes that one panel fullscreen.

**The dock window** (phase 134.4a) holds panels as one window. Right-click
a panel's title, or press Alt+Space with the panel focused, and choose
**Dock**. The dock opens where that panel was. Each panel you add takes half
the space beside or below the others, and you drag the bars between panels
to share the space differently. F11 on the dock, or on any panel in it,
fills the monitor; press F11 again to return. To take a panel out, choose
**Undock** from its title menu or **Shift-drag** it away. Closing the dock
returns every panel to where it was. The dock snaps to other panels like a
panel.

**Dragging onto the dock** (phase 134.4b). With the dock open, drag a panel
by its title over the dock. A highlight shows where it will go. Near an edge,
the panel goes on that side of everything already docked, taking half the
space. In the middle, it is added as **Dock** adds one. Let go to dock it, or
drag away again to cancel. This works for a panel dragged on its own, so
Shift-drag one out of a group first. The first panel still goes in through
**Dock** on its title menu, because the dock is closed while it is empty.

**Ctrl+Shift+End remembers the dock too** (phase 134.5): which panels are
in it, how the space is split, its size and place, and whether it was
fullscreen. A group left in group fullscreen is remembered the same way.
Both come back at the next start. A panel you closed before starting stays
closed, and the dock lays out without it. This is kept in `dock.ini`, beside
`workspace.ini`. Delete it to forget the dock.

### Why a window can be stuck

A window can be on screen, fully drawn, and still impossible to move,
because the only part you can drag is its title bar — and that can end
up somewhere you cannot click. Two ways it happens on a multi-monitor
desktop:

- **Under a taskbar.** Monitors can each have one.
- **In the gap between screens.** Monitors arranged at different
  vertical offsets leave bands that belong to no display at all. On this
  rig there is a 19-pixel band between the bottom of one row and the top
  of the next, and the GoTo panel's title bar landed exactly in it.

So placement does not ask "is this window on the desktop" — the desktop
as Windows reports it is the *bounding box* of all the monitors, dead
space included. It asks whether the **title bar** overlaps some
monitor's usable area, taskbars excluded. Anything that fails is put on
the main screen instead, and the log says so.

If one gets stuck anyway, `Ctrl+Shift+Home`.

### If a window goes missing

Press **`Ctrl+Shift+Home`**. Every window comes back to the main screen
at a usable size, and anything that was maximised is maximised again.

This exists because a window placed on a monitor that is no longer there
is not minimised and not closed — it is invisible, focusable, and still
taking keystrokes, which looks exactly like a feature that stopped
working. The shortcut is registered with Windows rather than handled by
the app's own window, so it works whatever has focus, including when the
window you would otherwise click on is the one that went missing.

Two safeguards usually prevent you needing it. Every position is checked
against the screens that actually exist before it is used, and anything
that would land off every screen goes to the main one instead. Screens
are matched by device name rather than by position in a list, because
that order changes when the graphics drivers re-enumerate.

**The preview stays on the main screen** and is not moved by any layout.
The live image is drawn by whichever card drives its monitor, and moving
it onto a screen belonging to the other card costs a copy on every
frame. Until the app knows which screens belong to which card, leaving
it alone is the safe default rather than a considered choice.

---

## Putting the Sky Map on its own screen (v1.2.4)

**Which way round it is** (since 2026-12-19): North at the top and
**East on the right**, the sky drawn as the ground lies, seen from above.
Stand facing north with the top of the screen towards north and the
map matches the sky in front of you and on either side: a scope pointed
east shows on the right. Zooming in keeps east of north on the right.
Before this the whole-sky view drew East on the left, the way a printed
chart is read when held overhead, and the zoomed view disagreed with it.

**What flies over it** (phase 213.0, 2026-12-20; proven on the bench and
in the mock-ups in `docs/images/phase213`, not yet under the sky). The
whole-sky view is drawn like a planetarium's: the sky's colour follows
the Sun (night, astronomical, nautical and civil twilight, day) with a
warm glow on the Sun's side at dusk and dawn, a bezel round the horizon
with a tick every 5 degrees of azimuth, all eight compass points inside
the rim, dashed rings at 30 and 60 degrees, and a soft halo on the bright
stars. It is always the view from overhead, like a planetarium: the
zenith at the centre and **the telescope drawn at the centre**, where you
stand, seen from above, turned toward where the mount points with a
dashed green beam out to the crosshair; the tube shortens as it rises,
as a tube seen from above does (hover it for its altitude and azimuth).
Zoomed in, the map keeps its grid and the telescope is left out, since
the centre is then no longer where you stand. The planets, the Moon and
the Sun are small lit **globes** floating on soft shadows: each lit from
the Sun's side at its real phase angle (Venus a crescent when it is one,
the Moon at its phase), Jupiter with belts, Saturn with its rings, Mars
with markings, the Moon with its maria, the Sun a limb-darkened disc in a
glow. Real: the phase, the side the light comes from, and each globe's
orientation, its pole from the IAU's rotation elements turned through the
map's own projection, so Saturn's rings open by that night's true tilt
(edge-on when they are; -6.2 degrees on 2026-12-20, matching JPL), Jupiter's
and Saturn's belts run along their real equators and both are flattened
by their real oblateness, and the Moon's maria sit at their selenographic
places through that night's libration. A likeness: the colours, the belt
pattern, Mars's markings, Mercury's mottling and the Sun's face (no Great
Red Spot is drawn, since its place that night is not known here). Each
globe is rendered once and kept until its phase, lit side or orientation
changes, so it costs nothing extra while recording. Over the stars:

| Mark | What it is | Where it comes from |
|---|---|---|
| White airliner, red and green wing lights, fading trail | An aircraft, pointing the way it flies, with its flight and height. The trail is the last 90 seconds. **Amber ring, NEAR SCOPE**: within 3 degrees of where the scope points. | Phase 204's feed: adsb.fi, or your ADS-B receiver with `FlightSource=receiver`. Straight from this PC, never Leoben or Elminster. Each position is dead-reckoned to now (at most 30 s). |
| Satellite with blue solar wings, dashed line ahead | A sunlit satellite, along its path; the line is where it will be in 30 s. The ISS is larger, gold and named first. | CelesTrak's visual group, as since phase 130. |
| Small grey rocket | A spent rocket stage in orbit, sunlit. | The same list. |
| Dim dot | A satellite or stage in Earth's shadow: there, but not to be seen. | |
| Rocket on the horizon, with a countdown | A launch from a pad within 1,200 km in the next 48 hours, at the pad's bearing: from here that is Vandenberg, to the west. Its flame lights and it reads **LIFTOFF T+** for the first 15 minutes after the due time; watch low in that direction. | The Space Devs' Launch Library 2, asked every 30 minutes and only while a map is open. |
| Red car with Starman | The Tesla Roadster SpaceX launched in 2018, and how far away it is. Below the horizon it waits on the rim at its azimuth, faded. | JPL Horizons (id -143205), a table a day. JPL's solution is fitted to telescope positions from February and March 2018 and gives no uncertainty; take it as where the car is, not something to point at: it is about 1 au away and near magnitude 28. |

**Hover** any of these for its details (an aircraft's type, height,
distance and elevation; the Roadster's distance in kilometres; a launch's
full name). None of them takes a click, so none can start a GoTo.

**The wall map** (`M`, the one meant for other people to watch) also has
a legend at the lower left with what is up and adsb.fi's credit (their
terms ask to be named), and at the upper right a **NEXT LAUNCH** card:
the rocket and mission, the provider and pad, a live countdown (amber in
the last hour) and whether it can be seen from here ("watch low in the W
after liftoff", or "too far to see from here"). The map you drive from
(`Shift+M`) shows the marks but not the legend or the card.

**What it costs.** The map redraws once a second as before, every 2 s
while recording, and twice as seldom again after a draw that took over
25 ms. Once a minute while it is open the log has a `[SKYMAP]` line with
the average and longest draw. The launch schedule and the Roadster's
table are fetched on their own threads; offline (`Offline=1`) nothing is
asked and the card and the car stay off. The log says what each fetch
found (`[LAUNCHES]`, `[ROADSTER]`).

The map has always been a window you could drag to any display. What it
had no way to do was **fill** one, and the reason was two window flags
rather than anything to do with monitors: it was created as a tool
window, which suppresses the minimise and maximise buttons outright,
and without `WS_MAXIMIZEBOX`, so the system menu's Maximize was greyed
and double-clicking the title bar did nothing. There was no "make this
fill the screen" control anywhere because Windows had been told not to
offer one.

Three ways now, all of which act on **whichever display the window is
currently on** — drag it where you want it first:

| | What it does |
|---|---|
| **Maximise button**, or double-click the title bar | Fills that display, keeping the title bar and respecting the taskbar. |
| **`F11`** | Fills that display completely, with no title bar and over the taskbar. `Esc` or `F11` returns it. |
| **Drag the edges** | Still works; the map redraws at any size. |

The map is also now in the taskbar and Alt-Tab, which it was not before
— useful once it lives on a screen of its own rather than on top of the
capture window.

Measured on this rig's five displays: `F11` with the map on DISPLAY2 at
(-504,1088) filled that screen, not the primary.

**The other floating panels do not get this**, deliberately. Mount
Controller, GoTo and Object Info lay their controls out at fixed
positions and have no sizing border, so maximising one would strand its
buttons in a corner of an empty window. The map and the preview are the
two surfaces that actually scale.

---

## Mount Controller (Floating Panel)

Open with `MOUNT CTRL` button or from the TELESCOPE section. Always stays on top.

**Tracking without the hand control (3.3.43).** After power-on, let the hand
control finish **Quick Align** (it needs no stars); from then on the app does
the rest:

1. GoTo the target from the GoTo panel.
2. Centre it roughly and press **★ ALIGN**: it syncs and switches tracking on.
   (`T` or TRACKING also switches it on.)
3. Press **PLANET LOCK**. It measures the mount's own tracking, then drives the
   axes itself; the line reads **TRK: APP (lock)**.
4. Fine-tune with the arrow keys (or the controller's stick), never the hand
   control: the lock re-sends the axis rates every quarter second, so a hand
   control press is undone.

**On the Moon** (phase 211, not yet tried on the sky). PLANET LOCK works the
same way when the Moon fills the frame: it holds a patch of the surface
instead of a disc, and the log says `guiding on the surface itself`. With the
Moon's profile loaded, the lock's rates also carry the Moon's own motion
against the stars (about 0.4 "/s from here, worked out for this site every
30 seconds), and if the surface drops out of sight, for a slip or while a 4K
recording catches up, it keeps those rates for 45 seconds before handing
tracking back, instead of 8. Starting a Moon recording without the lock puts
up a reminder. `rig.ini`: `MoonLockMotion` (1; 0 for a fixed point),
`MoonLostGraceSec` (45). The hand control tracks at the sidereal rate on its
own: on 2026-12-19 it ran 23' off the Moon in 23 minutes with nothing else
driving it.

**Where ALIGN says a planet is** (fixed 2026-12-19, not yet tested on
the mount). The planets and the Moon in the ALIGN list come from the same
ephemeris as the sky map's GoTo, so ALIGN on a planet the GoTo just
centred tells the mount the position it slewed to. Before the fix the
list kept its own table and ALIGN on Jupiter or Saturn was 0.39 degrees
off, so the next GoTo missed. The Moon is seen from your site, as the map
draws it. Since the same night the planets themselves are worked out with
the planets' pull on each other (Simon et al. 1994): every planet is
within about a minute of arc of where it really is, where the older mean
elements had Uranus a whole degree off and Neptune 0.6. So ALIGN on any
planet the camera has centred, Uranus included.

**The Moon map as the reference** (phase 216, not yet tried on the sky). With
the Moon's profile loaded and the surface filling the frame, every 15 seconds
a frame is matched against tonight's Moon drawn from the map's picture (the
LRO WAC mosaic), in the background. The log says where the frame is
(`[MOONMAP] frame matched: lat .. lon .., camera up at .. deg`) and how far
the mount's own idea of where it points is off. A match is used only when the
next one agrees with it. Then:

- A recording's place on the Moon map is where the picture says, with the
  camera's angle, so the map draws the frame's rectangle instead of a circle,
  and the observation record says `moon_pointing_source = image`.
- **Hold.** GoTo a feature (`Moon - Copernicus`), press PLANET LOCK, and once
  the picture is matched the lock moves its aim, 25 pixels a second, until
  the feature is in the middle. GoTo the Moon itself and it holds wherever
  PLANET LOCK first locked. If the scope slips, or the lock finds the surface
  again somewhere else, the next matches bring it back
  (`[MOONMAP] Copernicus is .. px from the middle: moving the aim`).
- Near the terminator the map has no shadows, so fewer frames match there;
  the bench found no wrong matches accepted, only fewer answers.

`rig.ini`: `MoonAnchor` (1; 0 off), `MoonAnchorEverySec` (15),
`MoonAnchorAgreeArcsec` (30), `MoonHoldTolPx` (25), `MoonHoldRampPxPerSec` (25).

**Every ALIGN is a point** (since 2026-12-19, not yet tested on the
mount). Each ALIGN, plate solve and centred PLANET LOCK is stamped in
`telemetry.db` (table `align_point`): the target, where it really was,
where the hand control said it pointed, the offset, and what the pointing
model did with it. With the model on (`rig.ini` `[Rig] AltAzModel=1`, the
default), the points build up: ALIGN on Saturn, slew to Uranus and ALIGN
again, and every GoTo after is corrected from both, with no bright star
needed. Two points far enough apart (60 degrees of azimuth) fit four of
the model's six terms; points from a dozen degrees of sky fit only the zero
points, which is no better than a sync. With `AltAzModel=0` an ALIGN syncs
the hand control instead, and each sync replaces the last. The **Model**
line under Drift shows which: the points, terms and rms; `off`; or
`old, unchecked` in amber, which is points saved on an earlier night,
held back until the first ALIGN of the night agrees with them (within
half a degree). If it does not, they belong to another Quick Align: they
are kept as `data\pointing_model_<date>.csv` and the model starts again.
PLANET LOCK works out its rates where the model says the tube really
points (since 2026-12-19): with the model on, the hand control is not
synced, so its own position keeps Quick Align's error, and high up the
azimuth rate changes by more than a second of arc a second for each degree
of altitude. The log says `[GUIDE] position from the pointing model` once
per lock. Points on probation, or a correction over 5 degrees, are not used.

**Near the meridian** (since 2026-12-06) the altitude rate falls through zero
and the altitude gears float in their slack. While an axis turns slower than
5 "/s, the lock corrects it more gently: errors under 3" are left, the motor
is not reversed more than once in 4 seconds, and the slow-acting part of the
correction runs at a quarter speed unless the planet has stayed off to one
side for 15 seconds. Calibration takes up the slack with a short move before
it measures that axis, and an altitude response cut short by the slack is
given the size the plate scale says it must have (`[CAL] alt response ...` in
the log). Not yet sky tested (clear-night item 79).

**When the altitude tube lags its motor** (since 2026-12-06, second look).
On the night of 2026-12-05/06 the logs showed the tube not keeping up with
the altitude motor while it turned slowly: it fell behind, then caught up in
a jump, sometimes after the motor had stopped. Calibration now waits for the
planet to stop moving before it reads each step (`[CAL] alt: the planet kept
moving N s ... (lag)`), and refuses with "the altitude axis did not follow
its motor" when the planet never arrived; the hand control keeps tracking.
With a lag, the lock steers altitude in moves: it moves most of the way to
centre, then waits for the tube to arrive before it looks again. Expect the
planet to step toward centre a few seconds apart and to wander a few
arcseconds once locked; it stays in the frame. Not yet sky tested
(clear-night item 81).

**When the lock starts to swing** (since 2026-12-12). At Jupiter's meridian
that night calibration found no lag, the lock held for a minute and a half,
then the altitude error swung back and forth every 40 seconds or so, growing,
until the lock gave up. Now, while altitude turns slower than 5 "/s, the lock
watches for that: once the planet has gone more than 5" off one way, then the
other way, then back, each within 40 seconds, it steers altitude in moves as
above, waiting 6 seconds after each, for the rest of that lock (`[GUIDE] alt
swing caught` in the log). It keeps the rate the planet needed before the
swing began, so between moves the planet does not slide away. Not yet sky
tested (clear-night item 92).

**When the lock gives up** (since 2026-12-12). If the planet keeps moving
away, the lock still stops both axes and hands tracking back to the hand
control. It now tries again by itself: 20 seconds later, once the planet is
in view, no run is recording and no GoTo is moving, it calibrates and locks
as PLANET LOCK would (`[RELOCK] try 1 of 2` in the log). A sequence of runs
waits while it does. It tries at most twice in 20 minutes; a third loss is
left to you, with a note on the bar. STOP, PLANET LOCK or a GoTo in the
meantime cancels the try. Right at the meridian, where the planet's altitude
rate is under 5 "/s, it also waits for the altitude axis to speed up, because a
calibration there fails in the gears' slack (`[RELOCK] waiting: the planet's
altitude rate is ...` in the log). The hand control keeps tracking meanwhile,
and the wait uses up no try. High up this can be half an hour after the
meridian. Not yet sky tested (clear-night item 95).

**When the altitude motor falls behind** (phase 218.0, since 2026-12-20,
not yet sky tested, clear-night item 166). At 03:40 that morning Jupiter
was locked at 1 to 2" when the altitude motor itself stopped keeping up:
the app asked for about 7.5 "/s and the mount's own altitude reading
slowed to 3.6 "/s. The lock barely raised its command and gave up 51
seconds later, and threw its calibration away. Now the lock reads the
mount's altitude every 2 seconds while it drives, and compares it with
what it asked for:

- When the motor is more than 1 "/s behind on two readings in a row, the
  lock adds the shortfall to the altitude command, up to the axis's own
  rate (never more than double speed) and 8 "/s at most, and lets the
  image correction use that much more room too (`[GUIDE] alt catch-up: the
  motor reads ...` in the log). The moment the motor runs ahead, most of
  the push is taken off, so the planet is not carried past.
- This is not the tube lag above: there the motor turns as asked and the
  tube hangs behind it, and pushing harder makes it worse. The lock tells
  the two apart by the mount's reading, so a lagging tube is steered
  exactly as before.
- While that push is still building, the "corrections were making it
  worse" check waits for it, for 40 seconds at most and never with the
  planet near the edge of the frame.
- If the lock is lost anyway, it says `the altitude motor fell behind its
  command ... calibration kept`. The calibration was not what went wrong,
  so it is kept, and two seconds later the lock takes the axes back and
  centres the planet with no calibration moves, so it does this even
  while a run records (`[RELOCK] ... the lock resumes on the kept
  calibration`). If that cannot start (the planet has left the frame),
  the wait above follows.
- The lock's learned rate now moves into its base rate after a minute of
  ordinary seeing, judged on the error smoothed over 10 seconds. That
  night the raw error never stayed under 2" for a minute, so 2.3 "/s of the
  model's error stayed in the slow-acting part of the correction and left
  0.3 "/s of room when altitude fell behind.
- Each `[GUIDE]` line now ends with `alt motor N "/s`, the mount's own
  altitude rate.
- `rig.ini` `[Rig] LockAltCatchup=0` turns it off.

**Centred, not yet LOCKED** (phase 219.0, since 2026-12-24, not yet sky
tested, clear-night item 175). LOCK on the toolbar calibrates and centres
but goes to LOCKED only with ROI, so a planet can stay centred in CENTERING
for as long as you leave it. On 2026-12-19 Saturn did, for ten minutes,
under the centring law, which may drive the altitude motor at up to 30 "/s
to pull a GoTo's error in. When the altitude axis stalled at 20:15 the
correction climbed to four times its rate while the planet drifted the
other way, the gears wound up, and the lock was abandoned. Now the limit
LOCKED already has (on a fast axis the altitude correction stays within
half its rate either way) applies from the moment the planet is first
centred (`[GUIDE] centred: the altitude correction now stays within 50%
of its rate` in the log), until the lock starts again. The pull-in from a
GoTo before that is as fast as before.

**When the azimuth base lags its motor** (phase 219.1, since 2026-12-24,
not yet sky tested, clear-night item 176). The lock's setup steps each
axis and waits for the planet to stop. If azimuth keeps moving long after
its motor went back to its rate, the base is dragging or slipping: a
loose azimuth clutch, a cable or dew strap catching the base as it turns,
or a scope out of balance. On 2026-12-17 three calibrations in a row
failed this way, and the bar said only to press PLANET LOCK again, which
failed the same way. Now the bar says what it is and what to check; a
second such failure within half an hour says how many times it has
happened and that a retry will not fix it. A calibration that passes but
saw azimuth keep moving for two seconds or more says so too (`Calibrated,
but the azimuth axis kept moving N s`), since guiding may fall behind in
azimuth. Each is logged with `[AZLAG]`. The app cannot free the axis: the
fix is at the mount.

**A GoTo ends lifting the tube** (phase 219.3, since 2026-12-24, not yet
sky tested, clear-night item 178). A tube a little heavier at the front
sits on whichever side of the altitude gear teeth the last move left it,
because friction outweighs the imbalance near level; a GoTo that ended
moving down leaves the slack for the first upward correction to take up.
So once a GoTo arrives, the altitude axis moves 360" down and 360" back up
(3 seconds each), so the last thing the gears did was lift the heavy
front, and the mount ends where the GoTo put it (`[GOTO] altitude approach
done` in the log). The tube's weight holds the gears there in proportion
to cos(altitude): 71% of its level hold at 45 deg, half at 60, a quarter
at 75. Above 70 deg the log says the hold is weak, and above 85 deg the
moves are not made. The first move's reading is checked: if altitude went
the wrong way it stops there and says so. STOP or a new GoTo ends it.
`rig.ini` `[Rig] GoToAltApproach=up` (the default), `down` for a
back-heavy tube, or `off`; `GoToAltApproachAs` sets the move (360").
This is for the app's GoTos; the hand control's own GoTo Approach setting
does the same for GoTos started from the hand control. The PLANET LOCK's
preload below is separate.

**Loading the altitude gears before setup** (phase 218.0). Before the
setup measurement, the lock now gives the altitude axis a short push the
way it is turning (10 "/s more for 1.5 seconds, `LockAltPreloadMs`), so the
gear teeth are already in contact on the driving side (`[CAL] altitude
gears loaded upward` in the log). That night setup failed twice with "the
altitude axis kept moving long after the motor stopped" until about 20
up-jogs had loaded the gears. Where the altitude rate changes sign within
the next minute, there is no push (`[CAL] no altitude preload`). A
second, optional help at the meridian is off until the scope says how
much slack the gears have: with `rig.ini` `LockAltSlackTakeUpAs` set (20
to start), when the sky model says the altitude axis reverses during a
lock, the motor is driven that many arcseconds the new way at 30 "/s at
once, across the slack, instead of creeping across it (`[GUIDE] altitude
slack taken up the new way`). On a mount with no slack the push carries
the planet that far off and the lock pulls it back, which is why it is off
by default (clear-night item 167).

**Taking up the slack until the planet moves** (2026-12-23). Near the
meridian the altitude axis turns slowly, and the setup step on it first
takes up the gears' slack. That was a fixed 15": on 2026-12-21 at 19:05,
with Saturn at 57 degrees, the step that followed moved the planet 20 of
197 px and setup failed with "the altitude axis did not follow its motor".
Now the take-up goes on in 15" pushes, each read in the image, until a
push moves the planet by 40% of what it should (`[CAL] alt take-up push N
... the gears are engaged`), up to 120". If the planet has still not
followed after 120", the log says so and the step decides: then the tube
is slipping, not in slack (clear-night item 170).

**The lock's rates where the tube points** (2026-12-23). The lock works
out its base rates, its zenith lockout and its altitude scaling from where
the tube points. It used to take that from the hand control, which on
2026-12-21 was 13 to 20 degrees off (never synced), so the altitude rate
was 6.82 "/s where 2.61 was right. Now, after a GoTo, it uses where the
GoTo target really is, as long as the hand control keeps the offset it had
from the target when the GoTo arrived (the tube tracked, nudged or
LOCATE'd onto it, within 3 degrees). After a slew by hand elsewhere it
falls back to the pointing model, or to the hand control. The log says
which, once per setup: `[GUIDE] rates worked out at alt ... where the tube
points`.

**A jog during setup** (phase 218.0). Pressing the arrows while PLANET
LOCK measures used to fail it ("azimuth measurement failed or aborted")
and end the auto-acquire. Now the measurement pauses, and when the jog
ends tracking goes back to the hand control for a moment and the
measurement starts again from the beginning (`[CAL] paused by a jog` and
`[CAL] the jog ended: measuring again`). Three pauses in one acquisition
are allowed; a fourth jog fails it as before. A jog at speed 9 while the
lock holds the planet puts a warning on the bar once per lock: a fast jog
can slip the clutch, and the mount's count then no longer says where the
tube points (the GoTos after the 2026-12-20 loss missed by 1.7 degrees).

**A search that finds nothing in a small frame** (phase 218.0). When
PLANET LOCK searches in a frame smaller than the sensor and finds nothing
for 10 seconds, the full sensor opens (`[ACQ] Search: nothing in the WxH
frame for 10 s - opening the full sensor`), once per search, never while
recording or while LOCATE has the frame, and never when you changed the
frame yourself during that search. Your frame comes back, centred on
the planet, when the lock locks. Not yet sky tested (clear-night item
168).

**A pointing model whose points disagree** (phase 218.0). A model fitted
through points that disagree corrects nothing: that night it held 10 points
at an rms of 158.6' and the GoTos it aimed missed by 1.7 degrees. Over 10'
rms (`PointingModelMaxRmsArcmin`) the model is now held back (`[POINT]
model: held back` in the log), GoTos go where the hand control says, and
your next ALIGN starts the model again from that one point, so all its
points are measured in one frame; the old points are kept beside it as
`data\pointing_model_<date>.csv`. Not yet sky tested (clear-night item 169).

The **TRK** line: `ALT/AZ` (the hand control tracks), `APP (lock)` (PLANET LOCK
drives), `OFF`, or `?` (the mode is not confirmed yet). Some hand controls
acknowledge a tracking command but do not answer the mode query right after
it; the app then says "tracking sent, confirming" and the position poll settles
it within about a second, logging "confirmed by the position poll" or "NOT
RUNNING (mount likely unaligned)". Before 3.3.43 that case was reported as
"mount refused tracking", and `T` could then switch tracking off when you meant
on; `T` now asks for on whenever the mode is not known.

- **N / S / E / W** — Hold to slew. Release to stop.
- **9× / FAST / MED / FINE** — Slew rate selector. **This also sets the
  speed of the arrow keys**, and it is currently the only place the rate
  can be changed — the main panel has no rate row. Before v1.2.1 the two
  panels each kept their own copy of the rate and never told each other,
  so picking FINE here highlighted the button but left the arrow keys
  slewing at 9×. If you tried to slow the arrow keys down and nothing
  happened, that was why.
- **STOP** — Immediately halt all movement (also `Space` key).
- **★ ALIGN** — One-point align on a centred object: syncs the mount to the
  object's computed position **and** switches tracking on. Pick the target from
  the list; planets are offered first. The result is reported honestly —
  "Aligned ... tracking ALT-AZ", "Synced ... mount refused tracking", or
  "Mount refused the sync".
- **PARK** (beside ALIGN, 3.3.39) — Slews to the park position you set in
  `rig.ini` as `SkyParkAltAz=az:alt` (for example `180:20`), converted to
  RA/Dec for that moment and sent with the ordinary GoTo, then turns
  tracking off. The mount has no park of its own, so there is **no default
  position**: with the key unset, PARK refuses and says so. It also refuses
  outside the slew bounds (`SkySlewAltMax`, `SkySlewAz`), with the mount not
  connected or not aligned, or with no site set, and nothing moves. A park
  below your horizon profile is allowed, since that is for imaging over the
  trees. A slew that takes over 200 s is cancelled. Jogging or slewing more
  than a degree away ends the parked state. Browser mode's PARK (two taps) and the
  sky run park the same way.
  The button shows the state (3.3.45): **PARKING...** while it slews,
  **PARKED** once tracking is off, **PARK FAILED** (with the reason in a
  notice), or **PARK (unset)** when `SkyParkAltAz` is not set.
- **HOME** and **SET HOME** (under PARK, phase 199.0, not yet tested on the
  mount) — HOME turns the mount back to where Quick Align left it (tube level,
  pointing north), so the app and the mount agree on where it points. It
  goes back **the way it came**: the app counts every turn in azimuth, so
  after the mount has turned 200 degrees one way, HOME turns 200 degrees back,
  never the 160-degree short way, and the cables unwind. It counts with the
  motor controllers' own position (which a sync or ALIGN does not move), or
  with the hand control's alt/az if the mount gives no motor position. Home
  is recorded by itself when the app sees the mount aligned at the Quick
  Align position. If Quick Align happened before the app started and the
  mount has moved since (phase 199.2), home is worked out from the hand
  control instead: it is where the hand control reads alt 0 az 0, put into
  the motor count once the first slews have shown which way each motor
  counts (a couple of degrees on each axis). Such a home is marked **HOME ?**
  and HOME asks before its first move, because a sync on the hand control
  since Quick Align, or turns the mount made before the app started, would
  put it off; if it stops away from level and north, SET HOME there.
  **SET HOME** makes where the mount points now its home (asks first): use it
  when the tube is level and pointing north but HOME stopped somewhere else.
  The home and the turn count are saved (`mount_home.txt` in the data folder)
  and come back after a restart if the mount is still aligned; losing the
  alignment (a power cycle) drops the home. The app believes the alignment
  is lost only after the hand control says so three times in a row (phase
  199.2), so one misread reply on a busy link no longer drops home, and the
  log says each time the alignment comes or goes. HOME drives both axes together,
  fast when far and slowing to stop within 0.02 degrees, with tracking off,
  and stops on STOP, ESC, a jog, a GoTo, or HOME pressed again. It gives up
  and says why if an axis does not move, moves the wrong way twice, or the
  position cannot be read. It refuses with the Sun up unless a solar session
  is on, and asks first when the turn count may be a whole turn out (the
  button reads **HOME ?**). The button reads **HOMING...**, **AT HOME**,
  **HOME FAILED**, or **HOME (unset)**. At home, a notice says if the hand
  control's position no longer matches the one recorded with home.
  Every move after that is written down (phase 199.1): each jog, GoTo,
  HOME, planet-lock drive or hand-control slew is one row in telemetry.db's
  `mount_move` table, with where it started and ended in HOME's turn count,
  what caused it (blank for the hand control), how far home was, and the
  hand control's own reading, so the way back is on record even if the app
  closes. Tracking's slow creep is a row every half degree. HOME setting,
  dropping, starting and ending are rows too. The log gets a `[HOME]` line
  for each. Writing never holds up a move or STOP.
- **RA / Dec readout** — Live coordinates updated every 500ms.
- **ALT / AZ and Drift** (under TRK, phase 201, not yet tested on the
  mount) — where the scope points, from north and level as Quick Align left
  it, and how far that has drifted. The two lines answer a REPORT from the
  night of 2026-12-05/06: "Show at all times where the scope points,
  relative to north and level from Quick Align, to see drift."
  **ALT / AZ** is counted by the motor controllers since home (the same
  count HOME uses), added to the hand control's reading at home, so a sync
  or a re-alignment does not move it. Once the mount has turned about 18
  degrees (a twentieth of a turn) from home, the line adds the turns in
  azimuth, e.g.
  `ALT 34.2°  AZ 181.5°  +0.4 turn`. The app does not assume which way
  each motor counts or that its count is in degrees: it compares the
  motors with the hand control over the first slews, and until 2 degrees
  of movement on each axis agree (or if the mount gives no motor counts)
  the hand control's own reading is shown with **(HC)** after it. The log
  says what it measured (`[DRIFT] azimuth motor counts follow the hand
  control at ...`); counts that are not degrees are never used.
  **Drift** has two figures. **HC** is how far the hand control's position
  has moved away from the motor counts, measured only while the mount is
  still. It stays near zero unless the hand control is synced, re-aligned,
  or loses its alignment; past half a degree the line turns amber and a
  notice says so. **sky** is measured while PLANET LOCK holds a target from
  the GoTo panel centred: every two minutes, where the target really is
  against where the counts say the scope points. The first such check after
  home is the reference (it holds Quick Align's own error, which is not
  drift); the figure is how far it has moved since. The motors cannot see
  that kind of movement (a slipping clutch, a knock, the tripod settling),
  so past a degree it turns amber and a notice says to check the clutches
  and the tripod. The log gets a `[DRIFT]` line for each check. Setting a
  new home starts both over. The main panel's TELESCOPE section shows the
  same figures on its **Drift** row.
- **Motion plot** (bottom) — see below.

### LOCATE and CHASE (208.0)

**LOCATE** on MOUNT CONTROL finds a planet that is not in the frame and hands it
to PLANET LOCK. It does one of two things, and says which on the bar and in the
log (`[LOCATE]` lines):

- **It chases.** When PLANET LOCK was on and the planet left the frame in the
  last 15 minutes (`ChaseMaxAgeSec`), the bar says so once ("The planet left the
  frame ... Press LOCATE to chase it") and nothing moves until you press LOCATE.
  LOCATE then works out what made it leave from the last frames, the lock's
  calibration and where the hand control pointed: an altitude runaway, an
  altitude stick-slip snap, a drift on the hand control's tracking, a drift
  while PLANET LOCK drove, or a jolt. It searches where that says the planet has
  gone first, along the path it was taking, never more than `ChaseMaxDeg`
  (0.75 deg) from where it was last seen. A drift is followed while it searches.
- **It searches round where you pointed it.** Otherwise it starts from where
  the hand control points now: if you aligned the tube on the planet through the
  finder after the GoTo, that is where it starts, not where the GoTo landed. It
  searches nearest first, in rings out to `LocateMaxDeg` (0.5 deg), stretched
  along azimuth, in steps of half the frame (`LocateStepFrac`, 0.5), so nothing
  between two looks is missed. `LocateFrom=target` in `rig.ini` searches round
  the GoTo target instead, aimed by the last centred lock's offset when there is
  one (below), as before.

Either way it looks at the full sensor, settles a second at each point, and
**goes back to the starting point and looks there after every look**
(`LocateReturnHome=point`; `ring` goes back only between rings, `off` never). It
stops at `LocateTimeLimitSec` (900 s), or when every point is refused (the
horizon or a 10 degree floor, the slew bounds, cord wrap, the Sun guard), and
ends back at the starting point. Pressing LOCATE again also goes back to the
start before it stops; STOP stops where it is. A planet found off the middle of
the frame is centred by one GoTo first, by the session's last lock calibration,
because PLANET LOCK will not calibrate on a planet near the edge. Every frame is
watched while the mount slews between looks too: a planet that crosses the frame
mid-move ends that move, and LOCATE goes back to where the mount pointed then and
looks there and around it (on 2026-12-20 Jupiter crossed the frame twice during a
search and was never looked for there). The hand control's position read mid-move can be
wrong by degrees (on 2026-12-21 a 0.1 deg move read 4.8 deg away): a sighting
further from the move than about a degree is not believed, and LOCATE looks
along the move itself instead. Each look's offset and ring, where the
hand control said it pointed, and every frame looked at, with why nothing was
found, are in the log.

**A find with no lock calibration (208.2).** Before the first PLANET LOCK of the
session there is no calibration to centre a find by, and that is when a missed
GoTo is likeliest. Then LOCATE moves the mount twice to learn the frame's
directions from the planet itself: first in altitude, half the way to the
nearest edge and 30" at least, the way `CameraZenithAngleDeg` says brings it
toward the middle; then the same in azimuth. A probe that loses the planet goes
back and tries the other way. The two measured directions and the plate scale
give one GoTo to the middle; if that leaves it more than a tenth of the half
frame off (a find cut off by the edge measures the first probe crooked), the
centring move's own direction corrects it and it centres again, twice at most.
Then PLANET LOCK takes it. A probe that moved the planet under a quarter of what
it asked, lost it both ways, or read the two directions more than 45 deg from
square gives up, and PLANET LOCK starts where the planet is, as before. Each
step and each frame are in the log (`[LOCATE] probe ...`, `altitude probe:`,
`azimuth probe:`, `centring by`, `centred:`). Emulator scenario `locate-edge`.

A planet over a bright sky is no longer taken for a frame filled by the Moon:
when the sky round the planet is over a third of its peak, the full-frame
surface test said "filled" and the planet's position was thrown away. A
disc the finder sees in the sky, on under a tenth of the frame's border, keeps
its position.

**The last lock's offset.** Every 30 s of a held, centred PLANET LOCK, the app
measures where the hand control says it points against where the target really
is (`[OFFSET]` lines). The next GoTo is aimed by it, when the alt-az model is not
applied (`GoToLockOffset=1`; no older than `GoToLockOffsetMaxMin`, 45 minutes, and
no more than 2 degrees). A slow creep is fitted and carried forward (on 2026-12-19
the azimuth crept about 0.015 deg a minute all evening, so a GoTo an hour later
would have missed by nearly a degree). When it jumps by more than 0.05 deg beyond
that creep on the same target, the drive has slipped (on 2026-12-19 each altitude slip added about 0.09 deg):
the bar asks for an ALIGN on a star. An ALIGN or a sync starts it again.

Not yet tested at the scope: clear-night items 145, 146 and 174.

### Motion plot (v1.2.1)

A trail at the bottom of the panel showing where the telescope has
actually moved over the last ten seconds, with the current speed:

```
CAMERA  4.8"/s   ±8"
```

The number turns green while something is moving. ±8" is the width of
the plot in arcseconds — it rescales itself, so read the scale before
judging how far the trail has travelled.

**What it is for.** At FINE rate a short press moves the telescope a few
arcseconds. Nothing on screen changes enough to notice, so a command that
did nothing and a command that did something small look identical. This
tells them apart: press an arrow key and either the trail moves or it
does not.

**The two sources are not equivalent, which is why the plot says which
one it is using:**

| Source | Where it comes from | Resolution |
|--------|--------------------|------------|
| `CAMERA` | The planet's position in the image, every analysed frame | Fractions of an arcsecond, effectively instant. Preferred. |
| `MOUNT` | Alt/az read back from the mount over the cable | Polled every 500ms, or 2s while recording — a short nudge appears as one jump, not a line. |

`CAMERA` is used whenever a planet is being detected; the plot falls back
to `MOUNT` otherwise. A switch to `MOUNT` is itself useful: it usually
means the planet has left the frame, which is worth knowing at once
rather than a minute later.

A trail drifting steadily with no input from you is normal when tracking
is off, and is exactly what tracking exists to cancel.

---

## GoTo Panel (`G` key)

- **Object list** — 110 Messier objects + 7 planets, sorted by altitude (highest first).
- **GOTO** — Slew to selected object.
- **Sun guard** (3.3.132) — Every GoTo, from this panel, the sky maps, a mosaic, LOCATE, the satellite desk, RUNS or park, is checked against the Sun first. While the Sun is up (or no site is set, so nobody can tell), a slew is refused if it would end within 20° of the Sun, or pass within 20° on the way: the mount drives both axes at once, the short way round, and that route is checked every half degree. With a site set and the Sun up, a slew is also refused when the mount's position cannot be read (just after connecting, before its first reading, or when it does not answer), because the route cannot be checked without it. A refused GoTo leaves the mount where it is, says why on the notification bar and in the log (`[SUNGUARD]`), and from this panel also in a dialog. That dialog asks whether a full-aperture solar filter is fitted and the finder capped: Yes (No is the default) starts a solar session, which turns the guard off and shows **SOLAR SESSION** in red at the left of the status bar for as long as it lasts. It ends at sunset, after 12 hours when no site is set (the app cannot tell when the Sun sets), when you press `Ctrl+Shift+S` (also in the command palette), or when RadukCapture closes, whichever comes first, and the notification bar and the dashboard say when it does. Satellite and comet tracking obey the guard too: a pass that comes within 20° of a risen Sun is refused before anything moves, a refused slew to the start of a pass ends it with nothing moved, and a pass that closes on the Sun while it flies stops both axes on the spot. It is never saved and never offered by anything unattended, or to a GoTo sent from the dashboard. Moving the telescope by hand (arrow keys, gamepad, Mount Control) is not stopped, but the moment it points within 20° of a risen Sun the app sounds the fault tone and says so, here and on the dashboard. A park whose route would cross the Sun is refused too: jog away from the Sun first, then park.
- **Manual RA/Dec** — Enter coordinates directly and slew.
- **Plate Solve → Sync** — Runs ASTAP on the current frame, computes actual pointing, syncs mount.
- Objects below the horizon are shown greyed out.
- **Tonight tab** — Objects by imaging time left tonight. Tick planets and stars, then PLAN TONIGHT and RUN TONIGHT: see *A night of planets and stars*.
- **Transits tab** (phase 190.1) — Satellites crossing the Moon, Sun and planets from your site, the drive to each band, and a countdown that points, locks exposure and saves the retro clip: see *Satellite transits*. Not yet tried on the sky.
- **GOTO + RUNS** (3.3.128) — On the GoTo tab, below GOTO SELECTED. Pick an object, choose how the session ends on the RUNS row, and press GOTO + RUNS: the mount slews, the target's profile loads, PLANET LOCK runs its full acquisition, and a RUNS sequence starts and waits for the lock. The session ends by the rule you picked:
  - **N runs**: as the rail's RUNS, with your count instead of `AutorunRuns`.
  - **for minutes**: after that many minutes from the start.
  - **until time**: at a local clock time, typed as HH:MM (tomorrow if it is already past).
  - **until window**: when the target's sky window, the MOUNT CONTROL lamp, falls to MARGINAL, POOR or TOO LOW (POOR by default). As the target sinks the window falls, so this stops the session when the target is no longer worth it.
  - **or poor seeing**, ticked: also ends it when the measured seeing has stayed poor for `AutorunSeeingHoldSec` (or 10 minutes).
  A run in progress always finishes; the rule is checked before the next sweep or run. Everything else RUNS does is unchanged: focus every few runs, the altitude floor (20 degrees), the seeing hold, and the ranked list at the end. The rail's RUNS button keeps `AutorunRuns`, and a night plan's visit keeps its own window. A GoTo to a different object before the slew lands drops the GOTO + RUNS.

---

## Preview Overlays

### Clearing the view — `U` (v1.2.6)

`U` hides everything drawn over the image **except the reticle**: both
side panels, the sharpness graph, the ADC arrow, the caption, the zoom
hint, the mode labels, the pixel readout and the LIVE status line. Press
it again to bring them back. The setting is saved, so the app opens the
way you left it.

The reticle stays because it is the one overlay you look *through* the
image with rather than read off it. Clearing the view to judge focus or
contrast is exactly when you still want to know where centre is.

Two reasons to reach for it:

- **Judging the image.** Numbers next to an image change how you read
  the image. With five screens the readouts already have screens of
  their own, so on the preview they are a second copy sitting on top of
  the thing they describe.
- **Showing someone.** Handing over a view of Saturn is better without
  a HUD across it.

It is `U` for **u**ncluttered, and it takes either case — this is a key
you reach for in the dark, and caps lock is not a mode anyone tracks at
2am. It replaced an earlier `Shift+O` that only covered the side panels
and the sharpness graph, which meant pressing it left the caption and
HUD line still over the image and the view not actually cleared.

### Focus and temperature, lower right (174.10)

Since 174.10 the focus figures that sat at the top left (174.7) and the
small temperature chart at the lower right are **one panel in the
lower right**, drawn the way the temperature chart was: each plot in a
thin frame with a label row under it, the range dim on the left and a
key for every line on the right, in that line's own colour, with its
reading now beside it. It uses the corner's room: up to 520 wide, and
down to just above the FRAMES line when no ADC box is showing. Since
207.0 it moves into the band under the image whenever the image leaves
room for one (Where the instruments go, below).

At the top, in words:

- **AF**: how long ago the last autofocus ran, its best position, R²,
  and **trusted**, or **POOR** and why in amber (that run is kept out of
  the temperature model).
- **since AF**: how far the focuser's temperature has moved since that
  run, and how many steps the model puts on it, marked "model not
  trusted yet" until it is.
- The focuser's **trend** over the last hour and **Tube-air**, how far
  the tube is from the air. It turns amber and says DEW RISK when the
  weather does. While the Mirror line below gives the tube against the
  air (learning, steady), this line keeps the trend and leaves that
  figure to it, so it is said once (207.0).
- **Mirror** (phase 189.1): the app's estimate of the mirror against the
  air and when it will be at the night's temperature, learned from how
  fast this tube is cooling. Amber while it cools ("Mirror about +10°F
  against the air, ready in about 70 min"), plain when it says **ready**
  (within about 2°F, 1°C), and amber with "it will trail by about ..."
  when the air is falling faster than the mirror can follow, so no time
  would be honest. For the first ten minutes it says it is learning how
  fast the tube cools; if the tube sits a steady few degrees off the air
  for 20 minutes it says "tube steady, probably settled" (the focuser's
  probe and the weather station never quite agree). It needs the weather
  on for the air temperature. Every run's observation file keeps the
  estimate as the run started, and Browser mode shows it on the EAF FOCUSER card.
  The forecast is a model, not a measurement, until a few nights check it.
- Under the plots (207.0), a clock: local times on whole steps of 1, 2,
  5, 10, 15 or 30 minutes or whole hours as the night grows, a faint line
  at each through every plot, and **now** at the right end. Each line
  ends in a dot at its newest reading. (Until 207.0 the first line said
  "last 15 min" at its right instead.)

Then three plots on one time axis, the same lines as the `Shift+T`
window's lanes, from the same history (a point every 10 s, the whole
night):

| Plot | Lines | Range on the left |
|---|---|---|
| Focus | **FOCUS** (blue), the focuser's position; **SHARP** (violet, dotted), the live sharpness on its own scale | Lowest to highest position, never narrower than 200 steps |
| Temperature | **FOC** focuser (amber), **AIR** (white), **CAM** camera sensor (green), **DEW** dew point (blue, dashed), and a plugged-in sensor (pink, dotted) when one is set up | Lowest to highest, in the unit chosen in Settings, never narrower than 2°C so a steady night reads flat |
| Air | **RH** humidity (cyan), **CLOUD** (grey, dashed) | 0-100% |

A tick runs down each plot where an autofocus ran (amber if the run was
not trusted, dim for a keeper move), so a FOCUS line that climbs or
falls between ticks is focus following the temperature. A line with no
reading at all (no weather source, no focuser) is left out, and so is a
plot with nothing to draw; a device that is closed, or the EAF while its
knob is turned by hand, leaves a gap. Night vision turns every colour
red; the dashed and dotted lines stay dashed and dotted.

In a short window the Air plot goes first, then the words from the
bottom up, then the Focus plot; the Temperature plot stays. In a
narrow one the keys drop their readings, then the range. `U` hides the
panel with everything else.

### Where the instruments go (207.0)

The owner, 2026-12-19: "allow more of the view field to be available",
and no telemetry repeated. A frame rarely has the preview's shape, so a
fitted image leaves spare room: above and below a wide frame, beside a
square one. The view now uses it:

- **Band below** (`[VIEW] layout dock-bottom` in the log): the image at
  the top, and one band along the bottom: the histogram, the sharpness
  graph and, right under them, the FRAMES line on the left, the focus
  and temperature panel the rest. The FRAMES line also gives the frame
  rate and, while recording, **WRITE** and the megabytes that reached the
  disk in the last second (207.0b). In that width the panel's words run
  along one row and each plot's key sits beside the plot, the plot's
  name and range on top and two readings to a row under it. The plots
  share out the band's height.
- **Column beside** (`dock-right`): the same in a column at the right,
  when that leaves the image larger (a square ROI on a wide screen). The
  tool row's chips end at the column's edge.
- **Corners** (`overlay`): only with `U`, or a preview too small for
  either: the instruments float over the image in the corners, as before.

Since 207.0b the band (or column) stays whatever the frame: an ROI
change on a slew, a target's profile, a zoom. When the frame leaves
room the band takes only that room and the image is as large as plain
FIT; when it does not, the band keeps its standard height (244) and the
image is fitted into what is left. A band stays a band through an ROI
change unless a column would give the image a quarter more room, so the
view does not jump. Nothing in a band or column is drawn over the image.
The image starts under the 36 of the tool row and leaves 8 below (it was
30). The "scroll = zoom" hint under ZOOM went.

Since 207.0c every overlay and readout has one home (the full table is
`docs/View-Layout-Contract.md`):

- **The tool row**, the top 36 of the view: the view buttons on the left
  (COLOR, RETICLE, CLIP, GHOST), and on the right the view's states as
  short chips: ZOOM, CLIP n%, NIGHT VISION, the channel, RGB ALIGN,
  DISPLAY STRETCHED and the display FX. A narrow window gets their short
  forms (FIT, NIGHT, RGB +12, STRETCH). RETICLE ON and GHOST no longer
  appear as text: their buttons light up.
- **The image** carries only what belongs on the pixels: the reticle, the
  clip flash, the ghost frame, the collimation ring, the ADC arrow, the
  direction rose (top left, under the tool row) and the ROI box.
- **The band's info lines**, under FRAMES: SEEING, LIVE/STACK and DETAIL,
  in a smaller font, flowing from one line to the next.

The view lays itself out in the part of the window your screen shows:
when the window reaches past the screen's edge (or under the taskbar),
the band and the right-hand labels stay on the visible part, and the
`[VIEW]` line says how much was off.

Each reading is on screen once. While the panel shows the focuser's
position (its FOCUS key) and the camera and focuser temperatures (its
TEMP keys) with their readings, the status strip leaves out `EAF
<position>` and `CAM .. FOC ..`, and while the band's FRAMES line shows
the frame rate the strip leaves out its FPS; whenever the panel or the
line is not showing them (`U`, a small window) the strip carries them
again. `EAF MOVING`
stays in the strip either way. The UI tour photographs the main view at
1280x720, 1600x900, 1920x1080 and 2560x1440 (`view1280` to `view2560`).

### Side panels — histogram and temperature (v1.2.4)

Always on, one either side of the image, low down — the histogram just
above the sharpness graph on the left, and on the right the focus and
temperature panel (174.10, above). `U` hides them along with the rest.

They were vertically centred until v1.2.6, which put them level with
the target: a planet is centred too, so at any real zoom the two panels
were the things closest to the thing being judged, one either side of
it. Low and bottom-aligned leaves the whole middle band of the image
clear and reads as one row of instruments rather than two floating
boxes. At a very short window they stop short rather than ride up into
the caption.

**Left — histogram.** One row per Bayer channel, R, G and B, each with
its own bar chart, a white tick at the channel mean and the **clipped
percentage** on the right. The percentage is the number to watch: it
turns amber past 0.1% and red past 1%. Below the rows is the **seeing
score** out of 10.

Two details worth knowing:

- Bins 0 and 1 are not drawn. On a planetary frame that is sky, and it
  is most of the pixels.
- **Counts are on a log scale.** A planetary frame holds orders of
  magnitude more sky pixels than planet pixels, so scaled linearly
  everything except the sky spike came out under one pixel tall and the
  rows read as empty. The control panel version had the same problem
  and it mattered less there, collapsed behind a header. Log scaling
  shows the distribution; the price is that read noise is visible too.

Because the three channels share a scale you can read the **colour
balance** straight off how far each row extends to the right — on
Jupiter, R reaches furthest and B stops soonest.

**Right — focus and temperature.** Until 174.10 this was a small chart
of the camera's and the focuser's temperature over the last minute
(camera green, focuser amber, the range bottom-left and the CAM and FOC
key bottom-right). It is now the focus and temperature panel described
above, in the same design with every line of telemetry in it. The whole
night, with the autofocus runs and the temperature model, is in the
**Focus and temperature window** (`Shift+T`).

Both panels hide themselves if the window is too narrow to hold them
without covering the target.

### The share view (`Shift+V`, v1.2.7)

For a screen other people are looking at.

The main window is built for you: controls, histogram, temperature,
sharpness, reticle, a status bar and a HUD. That is the right window
to work in and the wrong one to point at a crowd, because almost none
of it is the planet.

`Shift+V` opens a second window that is the planet and nothing else.
It fills whichever screen it is on, borderless, with the image centred
and never stretched. Along the bottom: what you are looking at, then
one quiet line of scope, camera, exposure, gain, frame rate and how
high the target is. A red **REC** dot in the corner while you are
recording, so nobody has to ask.

Nothing on it is clickable. It will not take focus from the control
screen when you open it, which matters — the arrow keys jog the
mount, and a window that quietly captured them would be a hazard
rather than an inconvenience.

**Getting it back into a movable window:** `Ctrl+Shift+V`, from the
control screen. It fills its screen borderlessly, so there is no
caption to drag and no close button, and it does not take focus on its
own — which is why the way out is a key you press where you are
standing rather than one you press over there. Once it is windowed it
has a normal caption and edges, so drag and resize it as usual, and
`Ctrl+Shift+V` again puts it back. Whichever state you leave it in is
the state it comes back in next time you open it.

A reminder of all this appears across the top for a few seconds
whenever the view goes fullscreen, then fades so the screen is clean.

If you click on the view it takes focus, and then `F11` fills and
unfills the screen and `C` hides the caption for photographing it.
Those two keys are the only ones this window takes — everything else,
`Escape` above all, still goes where it always goes.

**Where it opens.** On whatever screen your saved layout puts it — it
is an ordinary workspace role called `share`. Drag it where you want
it and press `Ctrl+Shift+End`. Until you do, it takes a generated
default, which on a five-screen rig is the first spare screen after
the sky map's.

**What it costs.** Close to nothing. It is handed the finished image
the preview has already built rather than working one out for itself,
it shows at most 30 frames a second however fast the camera runs, and
when the window is closed the whole feature is one branch per frame.
A star party is still an imaging session and the frames still matter.

**What it does not do.** It ignores the `Z` zoom — that is a tool for
inspecting pixels, and the share view always fits the whole frame to
the screen. For a 640×480 crop on a 1920×1080 monitor that is already
a 2.25× enlargement.

**If you want the moons in it,** you need the field of view, which
means the full sensor. Press **FULL** on the toolbar. At 1280×960 the
field is 4.3 arcmin and even Io falls outside it; the whole sensor is
about 14 arcmin and holds Io, Europa and Ganymede, with Callisto
drifting in and out as it swings around.

> **An earlier version of this page warned that the full sensor is
> slow to preview. That was wrong** and the measurement behind it was
> misread — the figure quoted was the camera's frame rate, not the
> preview's, and the cause was a cost that exists only in the
> emulator. On the real camera the whole sensor previews at the rate
> the loop runs. Crop for frame rate when you want frame rate, not
> because the display cannot keep up.

### The object panel's profile: the target at a glance (phase 221.0)

Under the object panel's figures and sentences, a short table says the
rest of what you would look up before recording, one line each:

- **AZIMUTH**, a card beside ALTITUDE NOW: the bearing and its compass
  point ("157° SSE").
- **WHERE**: the same in words, low (under 20°) or high (over 70°), and
  whether it is rising, setting or below the horizon.
- **LIT**, for Mercury, Venus and Mars: how much of the disc is lit and
  the phase angle. The outer planets are always above 99%, so they get
  no line.
- For **Jupiter**:
  - **CENTRAL MERIDIAN**: Systems I, II and III now.
  - **RED SPOT**: how far it is from the meridian when it is near the
    middle of the disc, otherwise the next time it crosses the meridian
    that your site sees (Jupiter up and the Sun down), with its ± (when
    the longitude comes from the measurement table, phase 225) and its
    System II longitude. If the longitude is more than 60 days old an
    amber line under it says so: the times may be minutes out. Then where
    the longitude comes from: `from JUPOS, 6,311 measurements, newest
    2026-07-07`, or `from rig.ini GrsLonSys2 (set by hand)`. Above that
    source line, when the next thing the spot does is not that transit,
    a line says what it is and when (phase 215.0): `next: comes into view
    00:43 UTC ±5 min, in 40 min`, or `well placed`, `past its best`,
    `goes out of view`. The main view's `GRS` line reads the same answer.
  - **ON THE DISC**: the moons and shadows crossing it now, and when each
    ends; or "no moon or shadow crossing now".
  - **NEXT**: the next two moon events in the coming 12 hours that your
    site sees, with how long until each.
  - When the moons' events have not been fetched from JPL Horizons yet
    (the app was offline), one amber **MOONS** line says so and nothing
    is guessed.

Every line is computed from what the app already has (the ephemeris, the
Red Spot model, the cached moon events). A line with nothing true to say
is left out, and a line that would not fit the window is left off rather
than squeezed.

### The object panel (`Shift+I`): one fact at a time (phase 214.0)

The object panel is the caption to the share view's picture: what the
target is, how big and bright it is tonight, and how much of the frame it
fills. Under those figures it shows **one fact at a time**, and a new one
comes up each time the screens rotate (every 15 minutes, `ScreenRotateMinutes`),
so someone who stays to watch keeps learning something new. No fact comes
round again until every one has been shown, and pointing at a new target
puts one of its facts up straight away.

**Where the facts come from.** Two places, and a small label over each fact
says which:

- **FROM THE KNOWLEDGE BASE**: `object_knowledge.db`'s own words about the
  target (its summary, how it was discovered, its mythology and how it is
  imaged), a sentence or two at a time. Most planets have 10 to 13 of
  these (Mercury only 4, because its summary is another article), the Moon
  and the Sun 11; a named star has 2 or 3 on average, and many deep-sky
  objects have none, only figures.
- **FROM THIS TELESCOPE'S LOG**: what `telemetry.db` holds about your own
  recordings of it: how many times and on how many nights, the first and
  latest nights, how many frames and hours, how many are stacked and how many
  are kept as golden. One recording is one SER, counted as the SER record
  counts it, and darks, flats and bias frames are left out. The panel says
  "this telescope", not your name. A target you have never recorded gets no
  line rather than "0 times".

**The local AI chooses and words them, and makes nothing up.** Three facts
are kept ready ahead. When the screens rotate one of them goes up at once,
and only then is the AI (the assistant's Ollama model on this PC) asked for
the next: it is shown four facts, picks the one a passer-by would find most
interesting and rewords it in one sentence. Before that sentence can reach
the screen it is checked against the fact it came from: every number and
every word that says something must be in the fact, in the fact's order,
with the same "not"s. If it fails, the fact goes up in the knowledge base's
own words, and the label then has no **WORDED BY THE LOCAL AI** on it. The
same happens when the model is not running (it is left alone for 10
minutes) and while you record.

**It never gets in the way of a capture.** Nothing is asked of the model
while a recording runs; starting one cancels a request already out, and the
panel carries on with the knowledge base's words. The rest of the time the
model gets 2 CPU threads (`FactThreads`) and the work runs at background
priority. A rotation itself only swaps one line of text.

**What changed.** The panel used to show the whole summary at once. 163 of
the knowledge base's 701 summaries turned out to be another Wikipedia
article that shares the name (a disambiguation page, or the French
department Ain for the star Ain); those are no longer shown.

Settings in `rig.ini` `[Rig]`: `FactWording=0` shows the knowledge base's
words only, `FactModel` picks the model, `FactRotateMinutes` gives the facts
their own interval. Logged as `[FACTS]`.

### Reading the histogram (v1.2.7)

Each row is one colour channel. The bars are the distribution of pixel
values, on a **log** scale — a planetary frame is mostly sky, so on a
linear scale the sky spike is the only thing tall enough to see and
the planet works out under one pixel high.

**The number on the right is the PEAK LEVEL**, as a percentage of full
scale. It is the brightness of the brightest real thing in that
channel, which on a planet is the planet. That is the figure you set
exposure by: wind the gain or exposure up until it reaches about three
quarters, and stop before any channel reaches the end.

The bright vertical mark on each bar sits at that same level, so the
picture and the number explain each other. The faint grey tick is 75%
— where you are aiming.

Colours, which match the advice line underneath exactly:

| Reading | Meaning |
|---|---|
| **Red** | Clipping. Pixels are stuck at the top and that detail is gone for good |
| **Amber, 84% and up** | At the limit. A moment of good seeing will clip it |
| **Green, 50–84%** | Good |
| **Amber, 12–50%** | Under-exposed. Usable, but you are giving away range |
| **Grey, under 12%** | Far under — the planet is near the noise floor |

Comparing the three numbers is how you read colour balance. On Jupiter
through an 8SE you would expect red highest and blue lowest; if blue
is far behind, that is atmospheric extinction and altitude, not the
camera.

> **It used to show something else.** Before v1.2.7 this column was the
> *clipped fraction* — the proportion of pixels stuck at 255. That is
> a good alarm and a useless readout, because on any correctly exposed
> frame it reads 0.0%, which is what three rows of a working rig looked
> like. Clipping has not been dropped: a clipped channel's peak is at
> the top by definition, so it reads 100% and turns red.

### The histogram window (`Shift+H`, v1.2.4)

The same per-channel histogram as the preview panel, in a window you can
put on a screen of its own. `F11` fills that screen, `Esc` closes it.

It is the identical display, not a second implementation — one piece of
code draws both, so the log scale, the skipped bins and the clip
colouring cannot drift apart between them. What the window adds is room:
rows a third of a screen tall instead of 24 pixels, where the shape of
each channel reads from across the room and the gap between R, G and B
is obvious rather than inferred.

The small panel on the preview stays as it is, for working on one
screen or with the preview full screen.

`Shift+H` rather than a letter of its own, the same way `Shift+S` is the
framing shot — and `H` already cycles the channel display mode, which is
the same question asked a different way.

### What the histogram window adds below the bars (v1.2.6)

Three single lines under the three bar charts. The copy drawn on the
preview has none of them — it is 104 px tall and already full — so this
is the stand-alone window only (`Shift+H`).

**SEEING n/10.** Unchanged.

**Exposure headroom.** How much more exposure the channel that clips
*first* could take, in stops. That channel is the one that decides the
exposure; the others have room to spare, and raising exposure to suit
them would clip it.

| Reads | Means |
|---|---|
| `CLIPPING in R - 4.2% of pixels at 255` | Already lost. The percentage, not a stop count — a clipped channel has lost the information needed to say how far past 255 it went, so any stop figure would be invented |
| `at the limit - any more clips` | Under a quarter stop left |
| `good - 0.6 stops left in R` | Where you want to be |
| `under by 2.0 stops` | Room to raise exposure |
| `far under - the planet is near the noise floor` | Over three stops under |

Stops rather than DN because a stop is the unit the adjustment is made
in: "half a stop under" tells you to move the exposure by a factor of
1.4, where "highlight at 181 DN" does not. It is measured from the
99.9th-percentile highlight, not the mean, for the same reason
auto-exposure stopped using the mean — on a planetary frame the mean is
sky and barely moves however the planet is exposed.

**Gr/Gb split.** The difference between the two greens, as a percentage.

This is the one number here that **cannot be seen in the bars above at
all**, by construction. A Bayer quad has two greens and the G row is
their mean, so a frame with Gr=20 and Gb=180 draws a G histogram
occupying one bin at 100 — identical to a frame with Gr=Gb=100. A
160-count split, completely invisible.

| Split | Reads |
|---|---|
| under 3% | `normal` |
| 3–10% | `slight - usually just crosstalk` |
| 10–25% | `high - suspect the flat, or the Bayer phase` |
| over 25% | `very high - wrong Bayer phase, or a sensor fault` |

Every colour sensor has some, from crosstalk differing between the
green next to red and the green next to blue, which is why a few percent
says `normal` rather than warning. A large one is a real signal: it is
what a bad flat, or a debayer applied to the wrong Bayer phase, looks
like.

Worth knowing while reading the rows: because G is the mean of two
samples and R and B are single samples, **the G row is about √2 quieter
than the other two for a reason that is not the sensor's colour
response.** Comparing how far each row extends is the point of having
three rows, and one of them is being quietly denoised relative to the
others. The split figure is there so the averaging is at least visible
rather than silent.


### The sharpness window (`Shift+Q`, v1.2.4)

The rolling sharpness graph on a screen of its own, and **not** just a
larger copy of the corner overlay.

The overlay keeps 200 samples, about five seconds. That is the right
amount for *is it sharp right now* while your hand is on the focuser.
A screen of its own can answer a different question — has the seeing
settled, is focus drifting as the tube cools, was that a gust or the
mount — and that needs minutes. So this window keeps its own history of
4000 samples, fed from the same stream: roughly 90 seconds at 40fps,
longer at lower frame rates.

It also draws **gridlines at 30% and 60%**, the two thresholds the bars
are coloured by, so a value can be read off rather than guessed. Those
same thresholds are what autofocus and the capture quality gate act on.

`F11` fills the screen it is on, `Esc` closes it.

**Every window opens at startup**, on the screen its layout names —
sharpness, histogram, the sky map, GoTo, help and AI chat. A readout you
have to remember to open is one you will not be looking at when it
matters, and on a five-screen desk there is no reason to hide any of
them. The shortcuts close them when a screen is wanted for something
else.

They open *without taking focus*, so the main window keeps it and the
first keystroke of a session goes where you expect.

One change worth knowing: the GoTo panel used to start hidden
deliberately, to stop a mis-click starting a slew while imaging. That
was a fair worry when it opened over the imaging controls; it now sits
on a screen of its own, well away from anything you touch during a
capture. Press `G` if you would rather have it shut.

### The Telemetry deck (212.0, not yet tried on the rig)

The histogram, sharpness, Focus and temperature and status windows used
to be four windows on the spare screen. They are one now, the
**Telemetry** deck, and it is built to fill that screen (`F11`) and be
read from across the room. It opens where the Focus and temperature window
was; `Shift+H`, `Shift+Q`, `Shift+T` and `Shift+D` open it.

Five panels, in 3D:

- **1 Focus and temperature**: the main view's focus and temperature panel
  (the same FOCUS, TEMP and AIR lines, keys, colours and readings) as lit
  ribbons standing on a floor, the clock along it, each autofocus run and
  keeper move a sheet of light through every line. The panel's lines (the
  last AF, since AF, the trend) run along its title.
- **2 Sky and mount**: the sky as a dome seen from the north, the planets'
  side away from you; the tube a beam to where the mount says it points,
  with its altitude, azimuth and airmass; the last half hour of where it
  pointed as a trail on the dome, so a slip or a creep shows as a kink or a
  drift.
- **3 Histogram**: a frame's histogram once a second for a minute, newest
  in front, on a log scale so a planet's few per cent of the frame shows.
  On a colour camera (2026-12-23) it is three see-through sheets, red,
  green and blue, on one shared scale, the newest row outlined in each
  colour, and the clipping line names the channel that clips
  (`CLIP R 1.5%  B 0.2%`); a mono camera keeps the one sheet.
- **4 Sharpness and seeing**: the live sharpness and the seeing in
  arcseconds over the last ten minutes.
- **5 Capture**: the write buffer and the retro ring as glass tanks (the
  buffer turns amber at 60% and red at 85%; the ring is meant to be full),
  and (2026-12-23) a third tank for the recording drive, filled to the
  share in use, with its free space and size under it (`E: 413 GB`,
  `free of 1.00 TB`); it turns amber under 100 GB free (about nine
  minutes at 190 MB/s) and red under 20 GB. Every other drive stands
  behind, smaller and dimmed (2026-12-24), with what is free above it
  (`C: 320 GB`) and the same amber and red: the drive the recording
  fills is the one brought forward, beside the buffer. Change the output
  folder to another drive and that drive comes forward, the old one
  goes back. Up to eight stand at the back; more are counted (`+3`).
  Then the last minute's writing as bars, and the frame rate, write
  speed, frames, lost, written and frame size.

The header has only the clock and, while recording, REC with its timer.
`1` to `5` shows one panel alone, `0` or `Esc` the five again; drag a
panel to turn it, double-click to put it back; `Space` holds them still;
`A` opens the Focus and temperature window below.

It does not take from a recording. The 3D is drawn by the processor on a
thread of its own at the lowest priority, so the graphics card stays the
debayer's; up to 20 frames a second at rest and 5 while recording, and
while recording the panels stand still and are drawn again only when a
reading changes (about once a second). Hidden or minimised, it draws
nothing. It measures what each frame cost and draws smaller or less often
to stay under a quarter of one core at rest and 4% while recording; the
log's `[DECK]` line says what it spent each minute. `rig.ini`
`TelemetryDeckFps` and `TelemetryDeckRecFps` set the rates;
`TelemetryDeckWhileRecording=0` holds the picture still until the
recording ends. Clear-night item 152.

### The Focus and temperature window (`Shift+T`, 174.4; 212.0: `A` in the Telemetry deck)

What focus follows, through the night. As the tube cools, focus walks;
this window shows it walk, beside the temperatures that drive it and the
air that explains the rest. It keeps a point every 10 seconds for 12
hours, whether it is showing or not. The text grows with the window, so
drag it larger or press `F11` to read it from the scope (174.5).

**The header** is the part to read from across the room. First line: the
focuser's temperature, the area's air (with where it came from and how
old it is), **tube-air** (how far the tube is from the air), the dew
point and how far below the air it is, humidity and cloud. It turns
amber when the weather says dew risk is elevated. Second line: the focus
position, the focuser's **trend** over the last hour, and **since
autofocus**: how far the temperature has moved since the last run and how
many steps the temperature model puts on that. Until the model has
enough behind it (see **Focus against temperature**) that figure says
"model not trusted yet".

**Left, three lanes on one time axis:**

- **FOCUS**: the focuser's position. Each autofocus run is a line marked
  **AF** (dashed, **AF?**, if it failed), each keeper move **K**.
- **TEMP**: the focuser (the bright line), the area's air, its dew point
  (dashed), the camera sensor (dim: it warms itself, so it is no
  thermometer), and a plugged-in temperature when there is one (dotted).
- **RH** and cloud (dashed), 0 to 100%.

**Top right, the autofocus run** (174.6): the newest run's V-curve, its
error bars, the samples it set aside, the fitted curve and its best
position, the two trend lines, R², the temperatures and the settings it
ran with. It says **trusted**, or **POOR** and why, in which case the run
is kept out of the temperature model. `Left` and `Right` step through
older runs, as do the arrows on the panel and a click on an **AF** mark.

**Right, focus against the focuser's temperature**, for the target and
filter in use: every autofocus point, each night shifted onto the latest
night's offset so they share one line (an SCT's focuser count moves
between nights). Tonight's points are filled. The line is solid once the
model is trusted, dashed before. The cross marks where focus is now, when
tonight has a line. Under it, the model says its slope or why it has none.
The chart is hidden when the window is narrower than 760 pixels.

Reading it:

- A tube still well above the air, or a fast trend, means the tube is
  still settling: a focus set now will walk.
- Humidity and cloud are context, not inputs. Dew on the corrector and
  thin cloud both soften the image and can look like focus drift.
- The EAF reads whole degrees, so the temperature line steps and the
  trend is coarse. A closed device, or the EAF while its knob is turned
  by hand, is a gap, never 0.

`F11` fills the screen it is on, `Esc` closes it.

### The ADC alignment window (`Shift+A`, v1.2.6)

For dialling in an atmospheric dispersion corrector. **Hidden, and
inert, unless *ADC fitted to the imaging train* is ticked on the READY
screen** — see below.

The ADC *advisor* (the FOCUSER readout and the arrow on the preview)
predicts how much dispersion the atmosphere is producing at the current
altitude. It is a model and it never looks at the image, so it cannot
tell you whether the corrector you fitted is doing its job. This window
measures the dispersion **actually present in the live frame**, which is
what is left after the corrector has done whatever it is currently
doing. Turn the prisms, watch the residual fall, stop when it stops
falling.

| What it shows | Meaning |
|---|---|
| **Measured residual** | Arcsec and pixels of red-to-blue displacement still in the image. Green below 0.15″, amber to 0.40″, red beyond |
| **Predicted, uncorrected** | What the model says would be there with no corrector, and what percentage of it is left. A small residual at 70° altitude proves nothing; a percentage is comparable between nights |
| **Guidance** | What to do with your hands — spread the prisms, back them off, or rotate the ADC body |
| **Dial** | Which way the residual points, against the zenith axis. A correctly *rotated* corrector leaves a residual at 0° or 180°; off that axis means the ADC body itself is turned wrong, which no prism angle will fix |
| **Residual over time** | Whether the last nudge helped. Seeing moves the current number by more than a good nudge does, so the trend is the honest answer |

Three things about how it measures, because they decide whether to
believe it:

- **It reads the raw sensor mosaic, not the preview.** The preview's
  debayer takes red from a 2×2 block's top-left and blue from its
  bottom-right, which bakes a one-pixel diagonal offset into the two
  channels. Measured against the preview buffer on a target with no
  dispersion at all, that read **1.70 px of residual that no corrector
  could ever remove**. Reading the mosaic exposes the sampling grid, so
  the offset is a known constant to subtract.
- **It matches structure, not centroids.** Jupiter's and Saturn's belts
  are red-brown, so red's centre of brightness sits elsewhere on the
  disc than blue's for reasons that have nothing to do with the
  atmosphere. A centroid difference read **0.63″ on a banded planet with
  no dispersion**, drifting as the planet rotated — a number that would
  have you chasing cloud belts with a corrector.
- **It matches on edges.** Same reason an experienced imager watches the
  *limb* rather than the disc: the limb is in both channels at the same
  place with the same shape, while the belts are in both at wildly
  different contrast. On the same banded target, matching brightness
  invented 0.24″; matching edges reads 0.04″.

Together those take a dispersion-free target from 0.63″ of phantom
residual to **0.01″**. The floor is about 0.05″, set by red and blue
each being sampled on half the sensor grid.

It keeps a rolling window of 45 frames and shows the median, not the
latest frame. A single frame's reading at this plate scale is dominated
by seeing — consecutive frames disagree by more than the residual being
hunted, and dialling a corrector against a number that jumps is
guesswork.

**Use a bright target at the altitude you intend to image at.** There is
no dispersion worth correcting near the zenith, so there is nothing to
dial against up there.

`F11` fills the screen it is on, `Esc` closes it.

#### "ADC fitted to the imaging train" (READY screen)

A checkbox at the bottom of the READY list, **off by default**. It is
not a readiness condition — not owning a corrector never blocks
Continue — it is a statement about what is bolted to the train, and it
is remembered between sessions.

With it off, the ADC arrow on the preview, the FOCUSER readout (which
reads `ADC: not fitted`) and `Shift+A` all stay dark. The figures would
still be *true* with no corrector fitted, because the atmosphere
disperses either way — but a readout about a part you do not own is
noise, and an alignment window showing a residual is an invitation to go
and adjust something that is not there.

It saves the moment you tick it rather than when you press Continue,
because `Esc` and the close box also end that dialog, and a setting that
only persists down one of three exits is one that sometimes silently
does not.

### The status window (`Shift+D`, v1.2.6)

Capture health and disk space, one bar per row.

| Row | Bar | Right |
|---|---|---|
| `REC` | How much of the capture drive's free space this recording has used | Live FPS |
| `BUF` | Ring-buffer slots in use — amber past 50%, red past 80% | Frames lost |
| `WX` | The weather (see **Weather**): cloud, wind, dew risk, the reading's age and its source. With Leoben's reading, its imaging score as the bar, green GO / amber CAUTION / red NO-GO; with RadukCapture's own, the bar shows how fresh the reading is. Hidden with `WeatherSource=off` | Air temperature, coloured by dew risk |
| `RETRO` | Retro-record (`Ctrl+Shift+K`): the seconds held in RAM against those asked for, `30 s held of 30 s`. Amber with `RAM caps it at x of y s` when `RetroRamPercent` cuts the ring; `saving` while a save runs (new frames are not kept until it ends). Hidden while `RetroSeconds` is 0 | RAM the ring takes |
| `SEEING` | Seeing in arcseconds (see `SEEING` on the HUD), in the mode `SeeingMode` names, with why a figure is rough (`disc` on a planet, `exposure` over 10 ms) and any shake left out. Green under 1.5", amber under 2.5", red above or with a shake; `collecting frames` until the first figure | The figure, `~` when rough |
| one per drive | Space **used** | Percent **free** |

**`REC` is bytes written by the current recording**, not disk usage. It
was labelled `HDD` until v1.2.6 and scaled against a flat 500 GB, which
on a 2 TB drive meant nothing and, sitting directly above a list of real
drive capacities, read as a disk with 0.188 GB on it. It is now scaled
against the free space on the drive being written to, so the bar answers
the question actually being asked mid-run: how much of tonight's
headroom is gone.

**One row per fixed drive**, by letter, with the capture drive marked
`*`. The bar grows as a drive fills — the same direction as every other
bar in the app — but the number spelled out is **free** space, because
that is what decides whether tonight's capture completes. Free turns
amber under 100 GB and red under 20 GB. Those thresholds are in
gigabytes rather than percent on purpose: 2% is ample on a 4 TB drive
and nothing on a 256 GB one, and a night of SER files is tens of GB
whatever the drive's size.

Fixed drives only. A network share can hang far longer than a sleeping
disk, a CD-ROM's free space means nothing, and a RAM disk is not where
anyone keeps a night's data.

The free-space figure is the space available **to you**, which under a
disk quota is smaller than the raw free total — and the smaller number
is the one that decides whether the capture fits.

Space is re-read every five seconds **on a background thread**. A
sleeping external USB drive can take seconds to answer while it spins
up, and doing that on the UI thread would stall the preview and the
capture loop with it. A slow drive shows numbers a few seconds stale
instead.

`F11` fills the screen it is on, `Esc` closes it.

### Reticle (`R` key, or the `[+]` toolbar button)

One control, four shapes. Each press steps to the next and the fifth
turns it off, so a single press still just switches the reticle on:

**off → crosshair → circle → rings → box → off**

| Shape | Use |
|-------|-----|
| **Crosshair** | Centring a target before tracking. Spans the frame with a gap at the middle, so the target itself is never covered. |
| **Circle** | A single ring, for judging whether a disc sits centred. |
| **Rings** | Three concentric rings for **collimation** — defocus a star until it shows as a donut and check the donut is centred in these. |
| **Box** | Corner brackets framing a region, for deciding on a crop before committing to one. Brackets rather than a full rectangle so the edge does not hide the detail just inside it. |

All four keep a centre dot — the only part that marks an exact pixel, and
what you nudge the planet onto. The toolbar button names the live shape.

### Moving, sizing and rotating it

| Gesture | Effect |
|---------|--------|
| `Ctrl` + drag | Move it anywhere in the frame |
| `Ctrl` + wheel | Make it bigger or smaller |
| `Shift` + wheel | Rotate it, 5° a notch |

Modifiers rather than plain gestures on purpose: a plain drag is the ROI
rubber band and a plain wheel is the preview zoom, both used constantly. The
reticle takes the modifiers so neither is disturbed.

**Rotation only applies to crosshair and box.** A circle and three
concentric rings look identical rotated, so the app says so rather than
accepting the input and appearing to do nothing.

The position is stored as a fraction of the frame, so it stays where you put
it when the window is resized or you change zoom. **Cycling the reticle off
resets position, size and rotation**, which is how you recover from a stray
`Ctrl`+drag without hunting for a reset button.

### Clipping Warning (`C` key)
Any pixel where R, G, or B = 255 flashes red at ~2.5Hz. The `CLIP X.X%` label appears top-right in the HUD. Useful for dialing in exposure without clipping planetary detail.

### ADC Overlay
Shown automatically when mount altitude > 0°. Bottom-right corner box showing:
- Dispersion in arcseconds
- Severity level (color-coded)
- Blue upward arrow indicating the direction of dispersion

The number depends on which filter is fitted — see [Filters](#filters). The
FOCUSER section states the band in use directly beneath the ADC readout.

### Quality Bar Graph (`Q` key)
Rolling 200-frame sharpness history shown bottom-left, above the status bar.
- **Green bars** — Sharpness ≥ 60% (excellent seeing)
- **Amber bars** — Sharpness ≥ 30% (acceptable)
- **Red bars** — Sharpness < 30% (poor seeing / turbulence)
- **PK** — Peak sharpness in current window
- **AV** — Mean sharpness in current window

Watch for a burst of green bars during a good seeing cell — that's when to capture.

### RGB Align (`V` key)
Shifts blue channel UP and red channel DOWN during the display debayer pass to correct atmospheric dispersion. Auto value computed from mount altitude + Edlen model. Manual slider adds ±20px fine-tune.
- HUD shows `RGB ALIGN +N px` in amber when active
- Plate scale: 0.203 arcsec/px (8SE + ASI678MC at f/10)


### Pixel Value Readout (`X` key)
Toggle with `X`. When active, hover the cursor over any pixel in the preview to see a tooltip:
- **`R:NNN  G:NNN  B:NNN`** — raw 8-bit channel values from the debayered RGB buffer
- **`[fx, fy]`** — sensor pixel coordinates (accounts for zoom and pan)

**Click** to lock the readout to that pixel — tooltip turns green and `PIXEL LOCK` appears in the HUD top-right. Click again to unlock. Useful for:
- Checking exact exposure level on a planet's limb vs. disk center
- Confirming clipping (R/G/B = 255) on specific detail
- Verifying white balance by checking neutral gray stars

### Display FX (`B` key)
Cycles through six display modes — all display-only, SER data is always raw:

| Mode | Effect |
|------|--------|
| `NORMAL` | Unmodified debayered output |
| `BOOST ×2` | Each channel multiplied ×2, clamped at 255 |
| `BOOST ×4` | Each channel multiplied ×4, clamped at 255 |
| `STACK 3 BEST` | Aligned stack of the best 3 recent frames |
| `STACK 5 BEST` | Aligned stack of the best 5 recent frames |
| `STACK 10 BEST` | Aligned stack of the best 10 recent frames |

Active mode shown in amber HUD top-right (e.g. `BOOST ×2` or `STACK 5 BEST`). **FX automatically resets to NORMAL when recording starts** — you always capture raw frames. Also accessible via `[FX]` button in the IMAGE panel section.

Use Boost to find a dim target or check focus in poor seeing.

### The quick-look stacker (v1.2.0)

The three STACK modes are a **quick-look stacker**: they keep only the
sharpest recent frames, line them up on the planet, and average those.
Two numbers appear in the HUD:

```
LIVE 0.062  STACK 0.071  (10)
```

`LIVE` scores the current single frame, `STACK` the combined image, and
`(10)` is how many frames are in it. Both use the same measure over the
same area, so they are directly comparable. **Higher is sharper.**
While the first 32 frames are still being measured it shows
`learning...` instead of a threshold.

What this is for: deciding **at the telescope** whether what you are
capturing is sharp, instead of finding out the next morning. Watch
`STACK` while you nudge focus, and watch it over a few minutes to see
whether the air is improving or deteriorating.

Only about the top 15% of frames are admitted. Skipped frames are
normal and are the point — the whole value of lucky imaging is throwing
most frames away.

**Sharpening and saving (3.3.148).** The stack is kept in 16 bits and
lines each frame up to a fraction of a pixel, so it is smoother than one
frame and can take sharpening. `Shift+B` steps the sharpening: `SHARPEN OFF`,
`LOW`, `MED`, `HIGH`, shown at the end of the HUD line. It is wavelet
sharpening on the finest detail, the same kind as the sliders in
AutoStakkert or RegiStax. The `STACK` number always scores the unsharpened
stack, so sharpening cannot flatter it. At the full sensor the sharpened
picture refreshes about four times a second; the stack itself takes every
frame. `S` (snapshot) while a stack is showing also saves it beside the
snapshot: `_stack.png` as you see it, and `_stack.fits`, the unsharpened stack
in 16 bits, three colour planes, for processing elsewhere. In `rig.ini`,
`LiveStackGains=3,2.2,1.5,1.1,1,1` sets your own HIGH step (six numbers, finest
first; 1 leaves a layer alone), and `LiveStackExponential=1` weights recent
frames more instead of keeping a fixed number.

This is a **preview**, not a substitute for AutoStakkert. It aligns the
whole frame as one piece, where AutoStakkert corrects distortion
separately across dozens of small patches and will always produce a
better final image from the same video. Record the video regardless.

**Before v1.2.0 these modes averaged every recent frame at fixed pixel
positions.** Because the planet wanders 10-25 px with the seeing, that
smeared it — `STACK 10f` produced an image *softer* than a single frame
while the label implied otherwise. If you learned to avoid the stack
modes because they looked worse, that was why, and it is fixed.

### HUD Status Bar (bottom)
`LIVE 3840×2160 RAW8 38.3 FPS FRAMES: 2151 DROPS: 0`
- Click on the resolution readout to get a reset popup (reset to full sensor resolution).

---

## Autofocus Routine

**Your press fine-tunes, at your exposure.** (2026-12-23, after the
2026-12-21 night: autofocus "works well during Runs but poorly on a
manual click".) In REFINE mode (the default), the AUTO FOCUS button, the
`A` key and Browser mode's autofocus focus the way Runs keep focus: at the
exposure and gain you have on the camera, held, with no standard
exposure and no wait for auto-exposure. They fine-tune an image that is
already focused: probes one focus zone (66 steps) either side instead of
two, a correction of at most one zone, and never the long walk or the
search widened toward tonight's baseline. Focus inside half a zone is
left alone. The log says `[AF] fine-tune pressed at pos=... exposure ...
as set, held`. The focuser still makes its slack take-up trip
(`FocuserOvershootSteps`, 1,500 steps until the slack is measured) before
the probes, so the image goes soft for a moment and comes back. For a
planet far from focus use Shift+click (focus from far). Autorun and the
Moon map still run the full REFINE at the target's standard exposure,
as described next. Not yet sky tested.

**Exposure first, then focus.** On the seven planets and the Moon,
AUTO FOCUS sets the target's standard exposure and gain before the first
measurement and holds it for the whole run, so the brightness cannot
change part way through. Auto-exposure changes nothing while focus runs,
and goes back to how it was afterwards. A deep-sky object or a target
with no standard figure still settles auto-exposure first, as before.
Not yet sky tested (clear-night item 96).

**Your exposure comes back, and the standard never clips.** (2026-12-19,
after the 2026-12-17 night, when Jupiter's standard 5 ms was two and a
half times the light of the 2 ms you were recording at and stayed on
afterwards.) When autofocus ends, however it ends (done, refused,
aborted or stopped), your own exposure and gain go back on the camera and
the log says `[AF] exposure and gain put back as before autofocus`.
Before the standard goes on, the planet's brightness in the frames on
screen predicts how bright it will be at the standard; if that would be
over about 90% of full scale, the standard is shortened to land near 70%
(gain is not touched, and a standard is never lengthened). When the
planet is clipped already, nothing can be predicted, so the standard goes
on and is checked a moment later: a clipped disc halves the exposure and
looks again, up to three times, before focus starts. Because autofocus
sets the exposure itself, the button no longer asks for a second press
just because the planet is clipped or faint at your own settings.
Not yet sky tested (clear-night item 139).

**On a star.** Load the Star profile and centre a bright star,
magnitude 1 to 2. AUTO FOCUS sets 1 ms at gain 150, which keeps the
star's core from clipping, and the final fine pass measures how small the
star is (its half-flux diameter) instead of how sharp a planet's edge is,
since a star has no edge. A fainter star needs a longer exposure through
`FocusPresets=Star:ms:gain`. For a deep-sky object, focus on a bright
star near it first. Not yet sky tested (clear-night item 97).

| Target | Exposure | Gain | Where it comes from |
|---|---|---|---|
| Mercury | 2 ms | 150 | bright and low in twilight |
| Venus | 1 ms | 100 | brilliant: about a millisecond at low gain |
| Mars | 4 ms | 300 | small and bright near opposition; scaled from Jupiter |
| Jupiter | 5 ms | 300 | 10 ms at f/20 (BAA 2025) is about 5 ms on this f/10 rig |
| Saturn | 12 ms | 350 | dimmer than Jupiter, so longer (Sky at Night); scaled, not measured |
| Uranus | 15 ms | 400 | 10-20 ms with high gain (Sky at Night) |
| Neptune | 20 ms | 450 | 10-20 ms with high gain (Sky at Night), the dimmest |
| Moon | 2 ms | 100 | brilliant extended surface |
| Star | 1 ms | 150 | the Star profile's own setting: a magnitude 1-2 star's core at 20-40% of full scale; estimated, not measured |

Change any of them in rig.ini with `FocusPresets`, for example
`FocusPresets=Jupiter:6:320,Saturn:14:350` (name, milliseconds, gain).
Each figure is still held inside the target's exposure and gain range.
`AutofocusExposure=auto` goes back to settling auto-exposure first on
every target.

1. Press `A` or click `★ AUTO FOCUS`.
2. The focuser sweeps 11 positions across ±3000 steps, averaging **8
   separate measurements** at each one.
3. A parabola is fitted to the peak sample and its two neighbours.
4. The focuser drives to the fitted position, approaching from one side
   to take up backlash.
5. Sharpness is measured again there and compared with where it started.
6. Press `A` again to abort mid-run.

**It takes about a minute.** That is expected. Each position waits for 8
genuinely new measurements at the analyser's own rate, which is what
makes the curve fittable rather than seeing noise.

**The red glow (3.3.130).** While autofocus runs, the edges of the preview glow
red and slowly pulse, about once every two and a half seconds, so you can tell
at a glance from across the room that the app is busy focusing. It fades in
when the run starts and fades out when it ends, whether it finished or you
aborted it.

### The fine pass, and which way moves end (phase 145)

After that coarse sweep, a **fine pass** narrows it. The coarse sweep measures
the planet's half-flux diameter, which finds focus from far out but barely
changes near focus on a big disc such as Jupiter. The fine pass sweeps 7 points
across the coarse curve's width and reads **edge contrast** instead
(Tenengrad: smoothed, with sensor noise gated out, and normalised so exposure
cancels). It scores about 20 frames at each point and keeps their 75th
percentile, which is the focus as it looks in the steadier moments, and each
point is approached the final way. If the best point lands at an end, it
sweeps once more centred there. If anything goes wrong, the coarse result
stands. **On the Moon**, or anything else that fills the frame, there is no
disc, so the fine pass runs on its own round where the focuser is. The fine pass reads its centre point again at the
end (phase 145.5): if the light changed by 10% to 40% while it swept (dew,
haze), the scores are corrected for it, and beyond 40% the coarse result
stands. On the Moon it scores the start first and returns there if the
result is really worse.
`AutofocusFineStage=0` in rig.ini turns the fine pass off.

**Every focuser move ends travelling one way**, by at least the backlash
(phase 139), so a step number means one focus position. On an SCT that last
travel should push the primary mirror **toward the corrector**, against
gravity, so it does not sag back as the scope slews. Which step direction
that is depends on how the EAF is mounted and on its reverse setting, so
check it once. Watch the focus knob while stepping to higher numbers, and
compare it with the knob direction your scope's manual gives for moving the
mirror forward. Then set `FocuserFinalDirection=out` (rising numbers, the
default) or `in` in rig.ini.

**Checking the backlash by hand.** Autofocus estimates the backlash from
every sweep (`Backlash measured on this sweep` in the log), but one sweep's
figure scatters widely. To check it:
1. Focus on a bright star, finishing the final way.
2. Step back the other way 10 steps at a time, watching the preview at 200%.
3. Count the steps until the image first changes: that is the slack.
4. Set `FocuserBacklashSteps` in rig.ini a little above it, and leave the
   EAF's own backlash at 0, which the app already does while connected.

**When REFINE's probes find no peak (phase 198.6).** REFINE probes two
focus zones either side of where the focuser is. If the sharpness keeps
rising toward one side with no peak, as it did on Jupiter at 1:37 AM on
20 December (focus was 5,110 steps in), REFINE no longer gives up. When
the rise is steady and clear of the seeing's noise, it walks that way from
the best probe in steps that double while the sharpness keeps rising (one
zone, two, four, up to sixteen), and once a step reads no better it has
the peak between two points and narrows it with short passes, then checks
the new position against where it began and goes back if it is worse. It
also remembers tonight: the newest autofocus result or hand correction for
this target, filter and optical train since the evening began, moved for
the temperature when the temperature model is confident (widened when it
is not). When REFINE starts far from that, with no clear slope, it looks
there first. The picture always wins: a peak near the start, or a slope
the other way, beats the memory. It walks at most `AutofocusWalkSteps`
steps (8,000, about 1.4 turns; 0 turns walking off) and never during the
in-run keeper's small checks. The log's `[REFINE] slope:`, `walking`,
`walk`, `fine` and `baseline` lines say each step and why.

**Your hand corrections teach it.** After every autofocus, the app watches
the focuser for 15 minutes. Each place you set it by hand and leave it for
five seconds is written to the focus history and the database at once (a
`[FOCUSHIST] hand correction` line), marked with the run it corrects and
what that run decided, and counted as a touch-up (200 steps or less) or a
hunt (more). The next REFINE uses it as tonight's baseline straight away,
and the temperature model weighs it as a touch-up or a hunt, as it always
has. Not yet sky tested (clear-night items 161 and 162).

**Focus from far: when the planet is a blur.** Hold `Shift` and click
**AUTO FOCUS**. For a planet the focuser is a long way from, hundreds or
thousands of steps, where REFINE's small probes cannot reach. The planet
must be in the frame, even as a soft disc (LOCATE puts it there). It sets
the target's standard exposure, as AUTO FOCUS does, and holds it. Then it
measures how big the disc is (its half-flux diameter) and steps the final
way, in steps that grow while the disc shrinks; if the disc grows it turns
round once. Once it has passed the smallest disc, it measures a few short
passes round it, travelling the final way, until it knows where the
smallest disc is to about one focus zone, then runs REFINE from there.
The status line says each point, and the log has an `[APPROACH]` line for
each one. It refuses, and puts the focuser back where it began, when there
is no disc where the focuser is, when the disc fades to nothing before
focus is passed, or when focus would be past the focuser's travel limit.
It is for planets: a star at its standard exposure fades within a few
hundred steps. Not while recording. Not yet sky tested (clear-night item
108).

**CALIBRATE FOCUS: measuring what a step does.** Hold `Ctrl` and click
**AUTO FOCUS** (or send the remote command `calibrate_focus`). Run autofocus
first: the calibration starts from where the focuser is and takes that as
focus. On a planet or a bright star, well up in the sky, not while
recording. It takes a few minutes and ends where it began. Auto-exposure
settles first, as for autofocus, and gets a turn before each wing. It
measures:
- **How well a position repeats:** the same step approached five times.
- **The knob's slack:** it moves out to where the image is clearly softer,
  then reverses in small moves until the image answers. That count is what
  belongs in `FocuserBacklashSteps`, and `FocuserOvershootSteps` must be
  larger than it.
- **Steps to defocus:** how fast the target's half-flux diameter grows on
  both sides of focus. With the pixel size, focal ratio and
  `CentralObstruction` from rig.ini, that is the focal-plane travel of one
  step, and so the width of the focus zone in steps.

The status line gives the result (for example "3.4 um a step, the focus zone
is 79 steps; slack 590 steps"), and a block is appended to
`focus_calibration.ini` in the data folder with the time, the EAF's
temperature, the altitude and every figure. Blocks are never overwritten:
run it again at another altitude or temperature and compare. A figure it
could not measure is left out and the status line says why; a target that
fills the frame (the Moon) gives the slack but not the steps to defocus,
which need a disc with sky round it. On a disc the steps-to-defocus figure
reads about 3% low, from the arithmetic of a blurred disc; a star reads
true.

**Tips:**
- Start near focus. The sweep covers ±3000 steps; if true focus is
  outside that it will say so rather than guess.
- Use a bright star or a planetary disk, never a faint fuzzy object.
- Check the EAF is connected (FOCUSER shows a position, not dashes).

### What it reports, and why you can trust it (v1.2.0)

Autofocus now checks its own work and says plainly when it did not help:

| Message | Meaning |
|---------|---------|
| `AF done: pos=… +24.0%` | Worked. Sharpness improved by that much. |
| `focus not bracketed — scan wider or recentre` | The sharpest point was at the edge of the sweep, so true focus is probably outside it. Focus roughly by hand, then re-run. |
| `Focus got worse (… → …) — reverted to start` | The fit landed somewhere worse, so it put the focuser back. Usually too little contrast to work with: centre the target, or wait for steadier air. |
| `…  \|  AE still AUTO: check exposure and gain before recording` | Autofocus turned AE to AUTO and it is still on, so exposure and gain may still change before you record. Set them as you want them, or turn AE off. A brighter image also reads as sharper on the live gauge. |

Three faults were fixed in v1.2.0, and together they mean **results from
before that version were not meaningful**:

- Each of the 8 measurements per position was the *same* reading copied 8
  times, so every point on the curve carried full single-frame seeing
  noise instead of an average.
- The confirming measurement after the move collected nothing at all, so
  the reported sharpness was always `0.0%` and the improvement figure was
  meaningless.
- Success was reported unconditionally. A curve fitted to noise could
  drive the focuser somewhere clearly worse and still say `AF done`.

Separately, the sharpness measure itself was computing a red-minus-green
colour difference rather than detail, because it compared neighbouring
pixels that belong to different colours on the sensor. It barely
responded to focus at all. **Sharpness readings changed scale when this
was fixed, so numbers you remember from earlier sessions no longer
compare.**

---

## Recording Workflow

1. **Set target name** in the CAPTURE section file prefix box.
2. **Select frame type** (Light for normal captures, Dark/Flat/Bias for calibration frames).
3. **Set limit** — frames (e.g. 5000) or time (e.g. 120 sec).
4. **Optionally enable GATE** — set MIN SEEING threshold so only sharp frames are recorded.
5. **Click ▶ RECORD** — SER file opens immediately. Button turns red.
6. **Press `P`** to pause if seeing deteriorates. Press again to resume.
7. **Click ■ STOP RECORDING** or wait for the limit to be reached.

**Output filename format:**
`Jupiter_20260322_213045_Light_3840x2160_8bit_0001.ser`

`prefix _ timestamp _ frametype _ WxH _ bitdepth _ runnumber .ser`

When a Light finishes, the middle of the run in UT goes on the front so WinJUPOS can read it: `2026-03-22-2130_4-Jupiter_20260322_213045_Light_3840x2160_8bit_0001.ser`. The last digit is tenths of a minute. `WinJuposNames=0` in `rig.ini` turns this off.

**WinJUPOS-ready names and sidecar (phase 192.1, off by default).** Set `NameConvention=WinJUPOS` in `rig.ini` and a finished Light is named exactly the way WinJUPOS reads it, `yyyy-mm-dd-hhmm_t-Observer-Info.ser`, from the middle of the run in UT rounded to the tenth of a minute: `2026-12-15-0411_0-RW-Jupiter.ser`. The observer is `ObserverCode`, the info is the file prefix from CAPTURE (the target's name), with spaces, dashes and underscores taken out. A small `_winjupos.txt` is written beside it with the midpoint, the span, Jupiter's central meridians (Systems I, II and III), the filter, telescope and camera, and whether the run was long enough to need derotation. `PackageRename=0` keeps the plain name and puts the WinJUPOS name in that file instead. `NameConvention=PVOL` uses PVOL's `jyyyy-mm-dd_hh-mm-ss_Filter_Observer` form, for Jupiter only for now (no source found for the other planets' letters; other targets keep the plain name and still get the file). With a convention set, it takes the place of the stamp-in-front rename above. Darks, flats and bias frames are never renamed. Not yet checked by opening a packaged night in WinJUPOS (clear-night checklist).

A `_quality.txt` file is written alongside each SER with per-frame sharpness scores, mean, and peak.

### The checklist before REC (`E`, phase 220.0)

`E` opens the **Before REC** window: what the app already knows about the next recording, in one place, twice a second.

| Line | What it reads |
|---|---|
| **Frame** | The target in the recording's frame: missing, close to an edge, cut by it, or in a frame so large that a smaller one would run faster |
| **Tracking** | PLANET LOCK holding, still searching, or off; the mount tracking or not |
| **Focus** | FOCUSED, SOFT or OUT against the sharpness just after the last autofocus on this target; not known without one |
| **Exposure** | How bright the target peaks, and how much of it is clipped |
| **Sky** | Only when the target is fading: dew or cloud |
| **Run length** | How long the run will go, against the target's rotation window, and whether it stops there |
| **Disk** | The space the run needs against what is free, and whether the drive can keep up |

`OK` is fine. `NOTE` is fine, with something to know. `CHECK` will make the run worse. `FIX` leaves little to record. `?` means nothing measured it, which is neither a pass nor a fault. Darks, flats and bias show only the last two lines.

**It never stops you recording.** The window's RECORD is the same as the panel's, and stays on whatever the list says. When you press RECORD with a CHECK or FIX, one notice names the worst; when nothing is wrong it says nothing. Sequences, the Moon map and the sky run get no notice. Every run writes its list to the log as `[RECCHECK]`, and during a run the window keeps the list as it was at the start. Not yet sky tested (clear-night item 181).

### What protects a recording (phase 135)

- **A recording stops before its memory cache overflows (phase 210.0).** Frames go from the camera into a cache in RAM (the write buffer, up to 4,096 frames and half the free memory), and from there to disk. When the disk cannot keep up the cache fills, and a full cache used to drop every new frame while the run went on. Now, when the cache reaches the **safety stop** (95% unless you change it in **Settings**, PREFS on the rail), the run stops taking frames and every frame already in the cache is written: the status line reads **FLUSHING** with the frames left and the time to go, the file closes whole with every frame counted, and the bar says "Recording stopped: the recording memory cache reached 95% because the disk could not keep up". Nothing is dropped, and nothing is stacked automatically, because the run ended early. The log has `[CAPTURE] Recording cache 95% full (...)` when it trips and `Stopped at the 95% recording cache safety stop` when the last frame is written, and the run's `_observation.txt` (and so `telemetry.db`) says `cache_stop_pct = 95`. While a run records, the MEMORY BUFFER bar in the STORAGE picture under NOTES (it was a RAM line under RECORD until 2026-12-23) says how long until the stop at the rate the cache is filling, for example `stop at 95% in ~3:42`; it shows nothing while the disk keeps up.
- **A disk that fails or fills stops the run, and says so.**
  - A failed write ends the run with an error on screen: the frames still in memory are lost, so check the drive.
  - The free space is checked once a second. Below the floor (the larger of 256 MB and what is still waiting in memory), nothing more is accepted, and every frame already captured is still written.
- **A crash does not leave a file that says it is empty.** The frame count in the SER or FITS header is updated on disk once a second during the run.
- **A crash, a kill or a power-off of the app keeps the timestamps and the record (roadmap item 1, 2026-12-13).** While a run records, two small files sit beside it: `<file>.journal`, one entry per frame (its time and sharpness) written as the frame is written, and `<file>.journal.obs`, the observation record as it stood at the start. A run that ends normally removes both. If the app stops before the run is finished, the next launch finds them and finishes the file: every frame that reached the disk with its own timestamp (the SER trailer, or the FITS FRAMES table and header), the `_quality.txt`, and the `_observation.txt` with `ended = recovered`. The bar says how many recordings it finished, and the log has a `[RECOVER]` line for each. A frame whose pixels or time did not reach the disk is cut, never given a made-up time. Leave the `.journal` files alone while the app is closed; they are what the next launch uses.
- **Closing the app finishes the recording first.** EXIT while recording, or EXIT while the bar still says FLUSHING after a STOP, writes every frame still in memory, the trailer and the record before anything else closes. The log says `[EXIT] finishing the recording before closing` and then `[EXIT] recording finished`. A large buffer can take a minute or more; the window is gone by then, so watch for `Goodbye.` in the log before switching the PC off. Windows shutting down or logging off does the same, as far as Windows allows it the time; anything it cuts short is finished from the journal at the next launch.
- **The records are never left half written.** `_observation.txt` and `_quality.txt` are written to a temporary file and renamed into place, so a crash leaves the old file or the new one, never an empty one. Every record now says how its file was finished: `ended = complete`, `recovered`, or `incomplete` (the file did not close whole, and the next launch finishes it).
- **A stalled camera recovers in about 1.5 s.** If no frame arrives for 1.5 s, or for 10 frame intervals on a long exposure, the camera is restarted. It used to take at least 10 s. Each restart writes a `Pipeline wedge` line in the log.
- **A camera that never comes back ends the run (phase 157.0).** If the camera sends nothing for 15 s, or for five frame intervals on a long exposure, the recording is stopped and the bar says so. Every frame it sent before is on disk with its record. A short USB drop that recovers inside that time does not stop the run. Before this, a run limited by time stayed open for ever, because the limit is only checked when a frame arrives.
- **A GoTo that never arrives is stopped (phase 157.0b).** If the mount still says it is slewing after 3 minutes, the GoTo panel stops it, says "GOTO DID NOT FINISH", and does not start acquiring. A survey whose slew does not finish in 90 s stops, instead of solving wherever the mount happened to be.
- **A run that records nothing leaves nothing behind.** No empty file, sidecar or record, and no line in the night's DeTeCt or submission lists.

### Where every frame went (phase 146)

At the end of each run, one line in the log, `[CAPTURE] Frames: ...`, says what happened to every frame the run did not keep. The same figures go into the observation record (`dropped_sdk`, `frames_dropped`, `skipped_by_choice`, `timestamp_gaps`, `frames_unexplained`, `median_interval_ms`, `effective_fps`, `rate_limit`, and `camera`, the camera's own name).

**A retro save** (`Ctrl+Shift+K`, phase 186.1b) writes the same record beside its SER, with `capture = retro`. Its gain, exposure, target and weather are those at the moment of the save, not at the start of the seconds saved; its start and end times are the first and last frame's own. It keeps the recording's disk rules: before it starts, if the whole window does not fit above the disk floor, only the newest seconds that fit are written and `retro_frames_cut` says how many of the oldest were left out; during it, free space is checked once a second and a disk that fills ends the save with the file whole; a save that wrote nothing removes its empty file and writes no record. When it ends, the app reads the SER back through the drop audit and logs `[RETRO] audit: ...`: on a whole ring, `timestamp gaps 0 ... implying 0 missing, 0 unexplained`.

- **The camera or USB lost it** (`dropped_sdk`): the camera driver's own count, only this run's share.
- **Skipped on purpose** (`skipped_by_choice`): the quality gate was shut or the run was paused. Never a loss.
- **Our buffer was full** (`frames_dropped`).
- **Nobody reported it** (`frames_unexplained`): a gap in the frame times, more than 1.5 times the usual spacing, that none of the above accounts for. Anything above 0 here is worth knowing about. A gap that the next frames make up, arriving in a quick burst, is counted as **caught up** and implies nothing missing: the frame times are taken when each frame reaches the computer, so a moment's pause on the computer's side makes a long gap and then a burst, with no frame lost. The log line gives the count, as `timestamp gaps 10 (10 caught up)`.

The line also says whether the run was **exposure-limited** (each frame waited on its exposure) or **transfer-limited** (frames came as fast as USB, the camera or the disk allowed), and the effective frame rate.

**Any SER, after the fact:** TOOLS (the rail) → **SER drop audit**, then choose the file. It reads the file's frame times and gives the same breakdown. With the run's `_observation.txt` beside it, it separates gate skips and camera drops from real losses; without one, every gap counts as unexplained, and it says so. It works on older recordings too.

**Measuring the camera itself (146.2).** About 30 minutes indoors; no sky needed, because frame rate over USB does not depend on what the sensor sees.
1. Cap the telescope, or take the camera off it with its cap on. Plug it into a USB 3 port on its own controller (this PC has two, Intel and ASMedia) with the cable you use at night.
2. FULL resolution, RAW8, high-speed mode on, the USB bandwidth control at its highest, exposure 0.1 ms, gain anywhere, the gate off.
3. Record three runs of 60 seconds. Note the `[CAPTURE] Frames:` line after each.
4. Then one 60-second run at 1280×960 RAW8, and one at FULL RAW16.
5. Send the five lines. If the first runs show camera or USB drops, try the other USB controller and a shorter cable before anything else, and say which you used.

If the full-sensor RAW8 rate is above what the disk can write (this PC's disk measured about 292 MB/s), the run will show our buffer dropping frames once it fills. That is the right answer, not a fault in the measurement.

### What goes beside each Jupiter run (phases 142 to 144)

- **The observation record** (`_observation.txt`) and **the FITS header** also carry:
  - the filter (`filter`, `FILTER`, from `FilterName`);
  - Jupiter's central meridians at mid-run (`cm_sys1_deg` to `cm_sys3_deg`, `CMSYS1` to `CMSYS3`);
  - whether the PC clock was checked (`clock_confirmed`, `clock_offset_ms`, `CLOCKOK`, `CLOCKOFF`), from the check the app makes at start and every 30 minutes (a mutual event checks just before it too);
  - what was on the disc as the run started (`jupiter_disc`, `JUPDISC`).
- **The aircraft it caught** (phase 204.3, any target, record and telemetry only): `aircraft`, each aircraft that came within 2 deg of where the scope pointed while it recorded, closest first, with when, about which frame, and how long it was in the field. See **Flights overhead**. Not yet tried on the rig.
- **The run's seeing** (phase 188.1b, record only): the median of the seeing figures worked out while it recorded (`seeing_arcsec`), how many (`seeing_figures`), the mode (`seeing_mode`, `planet` or `dimm`), whether any was rough (`seeing_rough`, 1 or 0), and the last shake left out (`seeing_shake_hz`). A run too short for a figure has none of these lines. The log has a `[SEEING] run:` line at every stop. Not yet sky tested.
- **AstroBin acquisition details.** `python tools/astrobin_csv.py <capture folder> --rig <rig.ini>` writes `<name>_astrobin.csv` beside each Light run's observation record: date and time (the run's start, local), frames, fps, exposure per frame, focal length, gain and Jupiter's three central meridians, in AstroBin's video-based columns. A Saturn run gets Saturn's System III meridian at mid-run in the third column (worked out by the script, good to about 0.2 degrees); its first two stay blank. A Saturn CSV written before this has none: run it again with `--force`. Paste it into the acquisition section of the image on AstroBin. For an image stacked from several runs, `--join image.csv` with those runs' records gives one row per run. Seeing and transparency are left for you to set on AstroBin. The time format AstroBin wants is not yet confirmed: if the time does not take, run it again with `--time-format HH-MM --force`.
- **`detect_jupiter_<date>.txt`** in the capture folder lists each Jupiter Light run, with its start and length, for DeTeCt's impact-flash search. Run DeTeCt over the folder yourself. The log keeps the night's Jupiter minutes: empty hours count toward the impact statistics too.
- **`submission_<date>.txt`** gets one line per Light run with what a measurer or an archive asks for: the file, target, mid-run UTC, length, frames, meridians, telescope, camera, filter, site and clock. The clock comes from the check the app makes against `TimeServer` at start and every 30 minutes: `yes` means the offset was measured to within 0.05 s, `clock_offset_s` is that offset (UTC minus the PC clock), and a blank means no check under 45 minutes old.

---

## Night vision (`N`)

Turns the **preview and HUD** deep red: the image is reduced to luminance and
pushed into the red channel, which keeps detail visible while giving your eyes
far less to re-adapt from. **Remembered between sessions**, so if you finish a
night with it on, the next launch comes up red rather than blinding you.

**The whole interface goes red, not just the image.** The control panel, the
toolbar, the status bar, the floating windows and the dialogs all follow.
Measured by capturing the rendered windows: of the pixels sampled in the
control panel, 21% were blue- or green-dominant in day mode and **0%** with
night vision on; the status bar went from 77% to 0%.

The toolbar retains about 3% blue, and that is the anti-aliasing of the
button labels rather than any colour the app chooses — removing it would mean
changing how every font in the application is rendered.

**Accent colours converge.** Cyan, amber and green are distinguishable by
hue in day mode and all become the same red at night, because they have
almost the same brightness. That is unavoidable in a red-only palette: any
transform that kept them apart would have to put back the blue and green
that night vision exists to remove. Section headers still carry their names
in text.

One known gap: a few overlays drawn on top of the preview keep their day
colours if you switch night vision on **during** a session. Start with it on,
or press `N` twice, and they follow. The main surfaces are unaffected either
way.

Pair it with the `[FX]` brightness modes rather than raising gain if the
screen is still too bright.

---

## Framing shot (`Shift+S`, or the `[FRAME]` button)

A faint target is invisible at planetary settings, so checking whether it is
even in the frame used to mean winding gain and exposure up by hand and
remembering what they were.

One press saves your gain and exposure, goes to **gain 570 and a 2-second
exposure** for **five seconds**, then puts both back exactly as they were. The
preview is live throughout — nothing is captured to disk and the recording
settings are untouched.

**It refuses while recording**, and says so. Boosting gain mid-file would
bury unusable frames in the middle of a capture, and you would not find out
until you came to stack it.

The restore is automatic, so there is nothing to undo if you walk away. It is
`Shift+S` rather than `F` — a framing shot is a boosted snapshot, and `F` has
stepped the focuser since long before this existed.

---

## Snapshot (`S` key)

Saves the current debayered frame as a PNG to the captures directory. Uses the same prefix and output directory as the SER recorder.

**Output filename format:**
`Jupiter_20260322_213045_snap_0001.png`

---

## File Organization

All files go to the configured output directory (default: `D:\RadukCapture\captures`):

| File | Contents |
|------|----------|
| `*.ser` | Raw Bayer video frames, SER format |
| `*_quality.txt` | Per-frame sharpness scores + summary |
| `*.ser.journal`, `*.ser.journal.obs` | Only while a run records, or after one the app did not finish: the next launch finishes the file from them and removes them |
| `*_snap_*.png` | Single-frame PNG snapshots |
| `session_log.txt` | Session events, temperatures, status |

**The validation log** (from 3.3.37). Beside the session logs, in the logs
folder, each run writes `validation_<night>_<time>.json`. It holds the
night's evidence for the clear-night checklist: each plate solve's measured
scale, the real frames' sharpness by target, exposure and gain, the seeing
figure through the night, every autofocus result with the backlash it
measured and the fine pass's figures, and the target's brightness and clipping against the profile's
exposure band. It is written every 5 minutes and at exit, and a run that saw
nothing writes nothing.

To see what the nights add up to, run this from the repository:

```
python tools\validation_report.py <the logs folder>
```

The report gives each figure with a 95% confidence interval. It recommends a
new value (the measured plate scale, the backlash, whether `SHARP_CEIL` is too
low or too high) only when enough nights agree, and otherwise says what is
missing. It changes no setting.

---

## Browser mode (remote monitoring)

Browser mode was called Dash until December 2026; only the name changed. Its page,
`RadukCaptureDashboard.html`, connects to RadukCapture over a WebSocket on
port 8765 to show telemetry and send commands, including commands that
move the mount and focuser.

**It needs an access token.** RadukCapture refuses any connection that does
not present one. On first launch it generates a random token and stores it in
`rig.ini` next to the executable, as `WsToken` under `[Rig]`. The session log
says that a token was generated and where it is, and never shows the token
itself.

**The quick way, on the capture PC: press `[BRWSR]`** on the toolbar. It
opens Browser mode in your default browser with the token already in
it, switches to the RadukCapture tab and connects. Nothing to copy. The
token travels in the part of the link after `#`, which a browser never
sends anywhere, and Browser mode clears it from the address bar as
soon as it has read it.

From another machine, or by hand:

1. Open `rig.ini` on the capture PC and copy the `WsToken` value.
2. In Browser mode, paste it into the **access token** box under the URL.
3. Press **CONNECT**.

Browser mode keeps the token in that browser only. It is deliberately not
saved with the URL, because the URL is also synced to the dashboard's helper
server, where anything on the same WiFi could read it. Pasting a URL that ends
in `?token=…` works too: the token is moved into its own box.

**The preview picture.** Once connected, Browser mode's centre panel
shows the telescope's view, updated about twice a second. It is a small,
brightened copy for framing at a glance, not the recorded image: what
goes into the SER file is untouched. It costs the capture nothing
measurable, and it pauses when no Browser mode page is connected.

**Why a token, when the server only listens on this PC?** Browsers let any
web page open a WebSocket to `localhost`. Without a token, a page open in
another tab could connect and slew the telescope. The token is the one thing
such a page cannot know.

- **Connection refused, every time:** the token is missing or out of date.
  Copy it from `rig.ini` again.
- **The log says WsToken is not at least 32 hex characters:** the value in
  `rig.ini` was edited by hand into something too weak to trust. RadukCapture
  then refuses every connection rather than accept it. Delete the line and
  restart to have a new one generated.
- **Connecting from another machine:** see the next section.

### Reporting a problem to Claude (REPORT, `Ctrl+Shift+R`, 3.3.49)

When something goes wrong at the scope, press **REPORT** on the left rail (or `Ctrl+Shift+R`). Say what you did, what you saw and what you expected, and press **SEND**. The window closes straight away, so you can get back to the telescope.

Behind the scenes, the app:
1. **Saves a report** in `<data root>\reports\<date_time>\`:
   - your words;
   - what the app was doing: target, profile, exposure, focuser, mount, lock, recording;
   - the log's last 4000 lines, without the mount's command chatter (`[MOUNT-IO]`), so they cover more of the night;
   - `sequence.txt` (since 2026-12-06): every line of the session about the runs, focus, recording and the lock, and every warning or failure from anywhere;
   - `runs_quality.md`: one row per RUNS run (start, length, frames, drops, disk speed, gap before it, lock error, seeing, focus and sharpness against the baseline, and what the trim did before it), then what stands out: dropped frames, slow starts and why, the worst lock, and whether the trims moved focus back and forth;
   - tonight's `autorun_*.txt` ranking files from the capture folder;
   - your `rig.ini`;
   - screenshots of its windows, unless you untick that.
2. **Removes your site and anything secret before anything leaves the PC:** the site lines in the log and `rig.ini`, the Browser mode token, keys, passwords and Leoben's address.
3. **Sends it to Claude Code on this PC** (`tools\sky_handoff.py`). The report goes on its own branch, `report/<date_time>`, without the screenshots. Claude Code then looks into it, fixes the cause if the evidence is clear, and opens a draft pull request for you to review. It never merges.
4. **A notice says how it went:** sent; saved but not sent, and why; or kept on the PC if you're running with `Offline=1`.
5. **A report that did not go is sent again by itself** (since 2026-12-23). Your words are on disk the moment you press SEND, and the folder holds `send.pending` until a send lands, when it becomes `send.done`. The app tries again 1, 2, 5 and 10 minutes later, then every 15 minutes, also after a restart, never while recording. While any report waits, the **REPORT** button reads **UNSENT**; each retry says on screen whether it went and, if not, why and when it tries next. Each step is logged under `[REPORT] outbox`.

Sending needs Python, git and Claude Code on this PC, and the app built from a clone of the repository (it finds the tools there). Without them, the report is still saved, and the notice says where.

### Developing at the scope with Claude (3.3.49)
Two tools make a night outside a working session with Claude, on master for every night:

- **REPORT** (above) sends what went wrong, with the log and the app's state, without copying anything by hand. Each step is logged under `[REPORT]`: opened, shown at where, sent or not and why.
- **`try_branch.bat`** builds a fix Claude has just pushed, in a few minutes, without waiting for its CI and merge (about an hour each):
  - `try_branch.bat claude/<the branch>`: switch to the branch and build it.
  - `try_branch.bat`: pull the branch you are on again and rebuild, after Claude pushes a correction.
  - `try_branch.bat master`: back to master, up to date, and build.

  The build closes RadukCapture, so never run it mid-recording. If git refuses because of local changes, nothing is switched or lost; paste the message to Claude. A test build is never merged as it is. The fixes in it reach master through their own PRs, after CI.

### The weather window (`Shift+W`, 3.3.45)

The whole weather reading the app holds: cloud, temperature, humidity, wind and gusts, dew point and dew risk, sea-level pressure, 7Timer's seeing (1 is best of 8), and, from Leoben, the verdict and imaging score.
- **Units:** temperatures in the unit chosen in Settings (°F unless you pick °C), wind in mph with m/s, the same as Browser mode.
- **A missing value** shows as `--`, never a guess.
- **The last line** says where the reading came from (this PC, or Leoben) and how old it is.
- **With no reading,** the window says why: offline, not configured, or the last reading is stale.
- **↻ REFRESH** asks the app's own sources for a new reading. It's off when `WeatherSource` is `leoben` or `off`, or with `Offline=1`, because then the app fetches nothing.

The Status window keeps its one-line WX row, and Browser mode's weather card mirrors this window.

### Settings (PREFS on the rail)

**PREFS** on the left rail (the gear, above REPORT) opens **Settings**: choices that hold for the whole app. There are three: the temperature unit, the recording safety stop and the frame after a slew to a planet.

- **Fahrenheit (°F)** or **Celsius (°C)**. The one in use has a check mark. **Fahrenheit is the default.**
- Every temperature on screen follows it, one unit at a time: the status bar (CAM and FOC), the focus and temperature panel at the lower right (its words, the temperature range and each line's reading), the focus panel's TEMP, the `Shift+T` window (its header lines, the TEMP lane's range and the focus-against-temperature line), the weather window, STATUS's AIR row and Browser mode.
- It takes effect at once and is saved in `rig.ini` as `TempUnit` under `[Rig]` (`F` or `C`).
- Logs, `telemetry.db`, the focus history, sidecars and reports stay in Celsius, so changing it never changes what was recorded.
- Font, font size and font colour will live here later; they are not here yet.

**RECORDING SAFETY STOP** (phase 210.0): how full the recording's memory cache may get before the recording stops and writes everything in it to disk (see "What protects a recording").

- **− 5%** and **+ 5%** move it in steps of 5%, from **50%** to **100%**; the line between them says the value in use, "Stop at 95% full". **95% is the default.**
- It takes effect at once, on a recording already running too, and is saved in `rig.ini` as `CacheStopPct` under `[Rig]`. The log says `[SETTINGS] recording cache safety stop: 90%`.
- Lower it if you want more room left for the end of the run to drain; 100% stops only when the cache is completely full, and still drops nothing, because the stop is raised by the frame that fills the last place.
- A hand edit of `CacheStopPct` is held to 50 to 100, and a value that is not a number reads as 95, so the file cannot turn the safety stop off.

**FRAME AFTER A SLEW TO A PLANET** (phase 217.0): whether a GoTo to a planet opens the whole sensor or the planet profile's frame. Not yet tried under the sky.

- **Full** or **Profile ROI**. The one in use has a check mark. **Full is the default.**
- **Full**: a GoTo to Mercury, Venus, Mars, Jupiter, Saturn, Uranus or Neptune applies everything in the planet's profile (gain, exposure, gamma, white balance, USB, bit depth, limit, prefix, note) but opens the camera on the whole sensor, so a GoTo that lands a few arcminutes off still has the planet in view. It does the same on a second GoTo to the planet whose profile is already on. The profile's own frame is kept and comes back on the planet: when PLANET LOCK reaches LOCKED, the frame narrows to the profile's size centred on the planet, and the bar says "The profile's 480x360 frame, on the planet". If you press RECORD first, the run is recorded on the profile's frame centred on the planet when the planet is in view, and on the full frame when it is not (the bar says so). LOCATE and a chase keep their own frames while they run; the profile's frame comes after them. Changing the frame yourself (a dragged box, **640**, **FULL**, **LOAD**) is left as it is. **SAVE** while the slew's full frame is up keeps the profile's own frame, not the full one.
- **Profile ROI**: a GoTo sets the profile's frame straight away, as before.
- The Moon, the Sun, stars and deep-sky objects keep their profiles' frames either way, an ALIGN never changes it, and a GoTo during a recording never opens the full frame.
- It is saved in `rig.ini` as `SlewFrame` under `[Rig]` (`Full` or `ProfileROI`) and applies from the next GoTo. The log says `[SETTINGS] frame after a slew to a planet: Full` at start and on a change, and `[SLEWFRAME]` lines on each GoTo and narrowing.

### Databases (DB on the rail)

**DB** on the left rail (the hard drive, below TOOLS) opens **Databases**: every database the app keeps, its size, and its backups (phase 206.0, not yet tried on the rig).

**Drawn, not written** (2026-12-23). The window is a picture with the action buttons along the bottom:

- **Left, the sizes.** The databases that grow, as a big figure and a gauge against the warning, with a mark at 80% and at the warning itself (green, amber past 80%, red past the limit). Under it a bar for each database, scaled to the largest, its size beside it; the lighter end of a bar is its WAL log, and a database that needs no backup is drawn dim.
- **Right, the backup card.** A ring of the time since the last good backup: it fills over the auto interval (24 h), green while inside it, amber up to a week, red past a week or never. Beside it the last backup (when, how big, checked) and AUTO ON or OFF; under it where backups go, a run's stage and progress bar while one runs, and a failed try or the recording hold in amber.
- **Bottom, the actions.** REFRESH, BACK UP NOW (CANCEL while one runs), DESTINATION..., AUTO and WARN AT, as below; a button that cannot be used now is drawn dark.

- **The list.** `telemetry.db` (your telemetry, written all night: runs, focus, tracking, alignment), with its size including its WAL log, and where it is (`TelemetryDir` in `rig.ini`, else `telemetry` under the data folder). `object_knowledge.db` (the object reference behind the map and the assistant), which is in the repository, so it needs no backup. `telemetry_backup_1.db`, the automatic second copy the app makes at most once a day a minute after launch, on the data folder's drive.
- **The size warning.** The databases that grow (only `telemetry.db`) are warned at **25 GB** by default; the window says so at 80% of it, and past it the app shows a notice once per session. **WARN** steps the limit through 10, 25, 50, 100 and 250 GB. Nothing is ever deleted because of it: pruning old data is planned for later (tech debt in the roadmap).
- **DESTINATION...** picks where backups go: a folder on a drive you plug in, or a share on another PC (`\\ELMINSTER\Backups`). Backups go in a `RadukCaptureBackups` folder inside it.
- **BACK UP NOW** copies `telemetry.db` there while the app keeps writing it, in steps the window shows: a consistent copy with SQLite's own `VACUUM INTO` on the local drive, SQLite's integrity check on that copy, a plain copy to the destination, and the copy read back and compared. Only then is it named `telemetry_YYYYMMDD_HHMMSS.db`; until then it is a `.partial`, and on any failure or **CANCEL** nothing is left behind. The newest 5 are kept (`Keep` in `rig.ini`); older ones of that name are removed only after a new one is good, and nothing else in the folder is touched.
- **Never during a recording.** BACK UP NOW is off while recording, and a recording that starts mid-backup stops it, so the copy never competes with the SER writer for the disk.
- **AUTO** is **OFF** by default. Turned on, the app backs up at most every 24 hours (`AutoEveryHours`), only when nothing is recording and the destination answers. A drive that is not plugged in, or Elminster switched off, only makes it wait and try again 30 minutes later, with no notice; a backup that fails for another reason says so.
- Everything is kept in `rig.ini` under `[Databases]` (`Destination`, `AutoBackup`, `WarnGb`, `Keep`, `AutoEveryHours`, and the last backup and the last try), and logged as `[DATABASES]`.

### The sky self-test (TOOLS, 3.3.147)

**TOOLS → SKY SELF-TEST** (or `Shift+R`) tests the app under the sky: one feature, every feature in about an hour, or all night. It is the SKY RUN below, widened: the same checks before it starts, the same horizon and slew limits, the same hold on clouds and park on a stalled device or at dawn. Every slew goes through the GoTo panel's own guards.

- **The list** shows every test in the order the hour runs them: what failed on the sky on 2026-12-04 first (STOP under load, PLANET LOCK after ALIGN and the CENTROID view, EAF GO TO, autofocus, the seeing score, the meridian), then what is unsure (auto-exposure, click recentre and ROI, the AutoStakkert handoff, plate solve, RUNS). Beside each: its time cap and the features (phases) it settles. A test whose steps are not built yet says so and is never run as a failure; in 3.3.147 that is the meridian, the AutoStakkert handoff, plate solve and RUNS.
- **What each built test does and what passes it:**
  - **STOP under load** records for 45 s (or until the write buffer is 60% full), presses RECORD's own STOP, and watches: STOP back in under 0.5 s, the window never paused over 1 s, FLUSHING ended within 2 minutes, frames in the file. It needs no slew. It writes a real recording of up to 45 s, so delete it afterwards.
  - **PLANET LOCK after ALIGN, CENTROID view** locks the target (which centres it), presses ALIGN on it (MOUNT CONTROL's own one-point align), then from a third of the frame presses PLANET LOCK again: locked within 5 minutes and held for 2. While acquisition reads the whole sensor the preview must keep its scale (the CENTROID view). The two are judged apart, so a failure of one never marks the other failed.
  - **EAF GO TO** makes five GO TOs through the focuser's own move (+400, -400, +200, -200, and back), crossing the backlash: each must start within 3 s (else it was dropped), finish within a minute, and land within 2 steps. The focus ends where it began, also on a failure.
  - **Autofocus and throughput** is the planet group of the sky run (two sweeps, a 60 s recording, the exposure ladder).
  - **Seeing score** samples the score and the sharpness once a second for 2 minutes: a score every second, inside 1 to 10, moving, not stuck at 10, and following sharpness (rank correlation 0.3 or more). The score is defined from sharpness, so a failure here is the wiring, not the sky.
  - **Auto-exposure** starts AE from a quarter of the exposure, the same, and four times it: AE must settle inside its own band within 45 s each time. The camera's exposure, gain and AE are put back afterwards.
  - **Click recentre, ROI, lock in a small box** is the tracking group of the sky run.
- **The hour** on these caps runs the six failed-on-the-sky tests that are built (about 59 minutes of caps; on the emulator they took about 21 minutes), and lists tracking as not run. Use ONE for tracking, or NIGHT for everything.
- **Set up first (2026-12-06, not yet sky tested).** A run needs the horizon (`SkyHorizon`), the slew bounds (`SkySlewAltMax`, `SkySlewAz`), the park (`SkyParkAltAz`) and the site, and none has a default. While any is missing or unreadable the window lists, under **SET UP FIRST**, what to do for each, and ◀ and ▶ give way to two buttons. **LIMITS** fills only the empty ones of the three limit keys with a starting point: `SkyHorizon=0:15` (15 degrees all round), `SkySlewAltMax=85` and `SkySlewAz=0..360` (no azimuth limit); it never replaces a value you set. **PARK HERE** reads where the mount points now and saves it as `SkyParkAltAz` (refused if that is outside the slew bounds), so point the tube where it should rest with the hand control first. An edit you make in rig.ini while the app runs is read the next time you press a test button, with no restart. A refusal now also stays in this window with every reason, and the toast says how many things there are to fix.
- **◀ and ▶** pick a test; **ONE** runs it now and leaves the tube where it is at the end.
- **1 HOUR** runs every test that fits in 60 minutes, failed features first; what does not fit is listed as "not run" with how long it needed.
- **NIGHT** loops the tests until the dark window closes, the ones not yet passed tonight first, then parks. It ends early if a whole pass ran nothing to a result.
- **STOP** ends the run and parks. Esc or Space, the emergency stop, ends it without a park.
- **Each test has a cap.** Past it the test is "not reached", never failed: running out of time says nothing about the feature.
- **The live stack test (3.3.148, "Live stack and stack replay", about 4 minutes).** On a locked planet it turns on `STACK 10` with sharpening at MED for a minute, comparing the live frame's score with the stack's, saves the stack (`selftest_<time>_stack.png` and `.fits` in the capture folder), records 30 seconds, and replays that recording through the stacker (the same as TOOLS → Stack replay; the `.replay.csv` and a global stack picture land beside the recording). It **passes** when the stack filled, scored above the typical live frame, saved, and the replay ran. How the sharpened picture looks is yours to judge, so its checklist item is only ever "collected". The display goes back to NORMAL however the test ends. It runs in ONE and NIGHT; in 1 HOUR it is listed among the unsure tests and runs if it fits.

**What it records.** `field-results\<night>\results.json` (version 2: each test's features, cap and pass of the night) and `confirmations.json`, in REPORT's own format. A machine pass is a **pass**, never "complete": you mark a feature complete in REPORT. A failure or a stalled device is a **fail**. A test whose evidence is for your eye (COLLECTED) records nothing. After a night under the sky, the same files wait in `selftest-outbox\<stamp>\`, laid out as the pull request the app will open for you (a later stage). Until then, `python tools\report_confirm.py <that folder>` folds them in by hand. **An emulator run records no confirmations.**

**RIG CHECK: the gear itself, no sky needed (phase 200.0, not yet run on the gear).** The bench tests (`tests\run-tests.ps1`) run on simulated devices by design, so nothing on the scope moves while they run. RIG CHECK, in this same window, is the part that moves the real camera, EAF and mount, in daylight or indoors with the scope capped.

- **ARM** says you are at the scope and nothing is in the way. It lasts ten minutes and ends with every run; press it again (it reads **DISARM**) to take it back. **RIG CHECK** is off until you press ARM, and both wait while a sky run is going. A rig check also refuses while a recording, PLANET LOCK, autofocus, HOME, a slew or a sequence is running, and says which.
- **Camera** moves nothing: identity, the exposure at 1, 10 and 100 ms each set, read back and delivering frames, the gain halfway up its range the same way, the box at a third of the sensor and back, a 10 s recording read through the drop ledger (frames written, none missing unexplained), and the sensor temperature. Its exposure, gain, AE and box are put back.
- **EAF** makes five GO TOs around where it is (up to 200 steps out and in, across the backlash, and back), each through GO TO's own move with the travel guard and the trust check: each must start within 3 s, arrive within a minute and land within 2 steps. Then one move is replaced while moving (the newest wins), and a GO TO further than the travel guard (`FocuserMaxTravelSteps`) in one command must be refused with nothing moving. It goes back to its start step.
- **Mount** makes four short slow jogs through the mount panel's own jog (rate 6, about 0.13 degrees a second, 1.5 s each): azimuth both ways, then altitude both ways. Each must move, and the two directions of an axis must be opposite. Then a short jog that stops: the axis must hold still the second after. Then it turns back, one short jog per axis, to within 0.15 degrees of where it started. It never sends a jog that could take it more than 2 degrees from the start, none in azimuth while the cable wrap is over its limit, and stops at once and fails if the mount runs past 2 degrees, keeps moving after a stop, or stops answering. HOME and park are not part of it.
- **STOP, Esc or Space** halts every motion where it is, and nothing moves again; the results say "where it stopped". So does a jog from the mount panel, a GoTo, or the mount disconnecting. A failed check still puts its device back where that is safe (never a mount that ran away or kept moving).
- **Results** go to `field-results\<night>\rigcheck-<time>.json` with each check, its readings and where each device was left, plus how the bench's 232 suites sort (rig, sky, fault, emulator, logic). A rig check is never a sky confirmation and writes nothing to `selftest-outbox`. The log has a `[RIGCHECK]` line for each step. On the emulator build it is the dry run against the simulated devices.

Browser mode's `skyrun_start` takes `hour`, `night` or `one:<test>` as well as `all`.

### Pixel samples beside each recording (phase 196.2)

A few seconds after a SER recording ends, RadukCapture keeps a small sample of it beside `telemetry.db`, in `<TelemetryDir>\samples\<UTC night>\<recording>\`, so real frames are still there for testing stacking and focus after the SER is deleted. Nothing to switch on, and the recording itself is never changed.

- **A clip:** 300 frames in a row round the recording's sharpest second, cropped round the planet, as a small SER with the frames' own timestamps (`_clip300.ser`). Only the first recording of a target each night keeps one, and a later one only when it is sharper at the same exposure and gain; `keep.tsv` in the night's folder says which and why.
- **Stills:** the 5 sharpest and 5 softest frames, same crop, as 16-bit FITS (`_best1` to `_best5`, `_worst1` to `_worst5`).
- **A thumbnail:** a quick stack of the clip as PNG (`_stack.png`), and `_samples.txt`, which frames were taken and why.

Each file is listed in `telemetry.db` with its sha256. Samples are about 20 to 40 MB a target a night (inferred). Nothing here deletes anything. The emulator writes no samples. Not yet sky tested.

### Deleting SERs safely (TOOLS, DELETE SERS)

TOOLS > **DELETE SERS...** opens a window that frees disk space without losing what a recording held. It lists, for this PC only, the SERs whose data is kept, and deletes them only when you say so.

- **Cleared** means all of these: the SER's record is in `telemetry.db` and complete, it has a sha256 and has not changed since, every frame is scored, its best-frames clip is on disk, a stack is linked (or you tagged it `no_stack`), it was checked for golden moments, it is not a golden candidate waiting for your word, and if golden, its archive copy is on disk. These are the same checks as `tools\ser_record.py --safe-to-delete`, in the same words.
- **REFRESH** reads the list. Cleared SERs are shown by drive, with where a delete goes; held SERs are counted by reason. To clear more, run the steps the reasons name (`ser_record.py --scan`, `--find-golden`, `--keep-clips`, `--archive`).
- **DELETE...** shows a confirmation that names every SER it will delete and how many GB. Only **YES, DELETE** deletes; **CANCEL** goes back. They go to the Recycle Bin.
- A drive with no Recycle Bin (a USB stick, a network share) is never in that delete. Its SERs have their own button, **DELETE ... FOR GOOD...**, and their own confirmation, because there is no undo.
- Each SER is checked again just before it goes; one that changed or was tagged since the list was drawn is kept, and the result says why. Each delete is recorded in `telemetry.db` (`run.raw_deleted` and a `deleted` tag); the SER's record stays.
- Not in the emulator: it never deletes files there.

### Collimating the scope (TOOLS, COLLIMATE)

TOOLS > **COLLIMATE...** coaches the three collimation screws on the secondary, using a defocused star. The shadow of the secondary sits in the middle of the doughnut when the scope is collimated; the tool measures how far off it is and says which screws to turn and by how much.

- **Before you start:** point at a bright star high in the sky, centre it (PLANET LOCK holding it is best), and name the screws A, B and C clockwise from the top, seen from the front of the tube. Turning is clockwise as seen from the front.
- **START** takes the focuser out from the last autofocus (or from where it is) by rig.ini `CollimateDefocusSteps` (400), so the star becomes a ring. The ring is measured over several frames and drawn on the image: its outline, its centre, the shadow's centre, and the offset as an arrow five times its real length, with a circle at the goal. The arrow is green inside the goal, amber to 0.15 of the radius, red beyond.
- **Learning:** it asks for one eighth of a turn clockwise on screw A, then B, then C, with **NEXT** after each. Each turn shows the tool how that screw moves the shadow on this scope.
- **Coaching:** it then says the turns that bring the shadow to the middle, for example "screw B 1.5 eighths clockwise, screw C 1 eighth counterclockwise". Turn them and press **NEXT**; it measures again and corrects what it learned. It is done when the shadow is within 0.05 of the radius.
- **LEARN AGAIN** forgets the screws and learns them afresh, if the rounds are not closing in. **RECENTRE** brings the ring back to the middle of the frame. A ring that drifts off the middle is brought back by itself, with PLANET LOCK's calibrated move or a GoTo back to the profile's star; off axis the shadow is off centre even in a collimated scope.
- **STOP**, or the end, puts the focuser back where it was.
- Without a focuser it still works: defocus by hand into a ring, then START.
- In the emulator the screws are simulated: NEXT turns them as asked, a little more or less, the way a hand would.

### The rig model (TOOLS, RIG MODEL)

TOOLS > **RIG MODEL...** reads `telemetry.db` and shows what the whole history says about this scope, term by term, with how much each answer rests on. It is read-only (phase 205.0): nothing in the app acts on it yet. Feed-forward tracking and refocusing ahead of the drift are later stages.

- **Tracking by sky region:** the locked error (median and 90th percentile) in each 10 degree altitude band, east and west of the meridian, with the hours locked there and the mount's azimuth rate. A band more than twice as bad as the best, or past 6" at the 90th percentile, says **needs help**.
- **Error against azimuth rate:** how much error each 10 degrees per hour of azimuth rate adds, from every locked minute.
- **Focus per degree:** the focus model's own fit (focus steps per degree, within a night), from the sweeps in the database, in the unit chosen in Settings.
- **Temperature (EAF probe):** how fast the EAF's temperature probe falls per hour through the night, and how far the camera sensor runs above it. With a confident focus slope, fitted against the same probe, it also says how many steps focus walks per hour.
- **GoTo arrival:** the median miss of every GoTo, and how many alignment points are recorded.
- Each term says **confident** (two nights or more), **one night only** (it describes that night, not the scope) or **not enough data**. Only hardware sessions count: the emulator never teaches it.
- **REFRESH** reads the database again. Every REPORT also carries the same model as `rig_model.md`, in Celsius.

### The SKY RUN window (`Shift+R`, 3.3.45)

The unattended test night runs from the app's own window, not from Browser mode. Browser mode's card below mirrors it, for your phone or tablet.

- **The headline** says where the run is: not started, refused, waiting for the dark window, running, holding, parking, or done (and why it ended).
- **Now:** the step running, for example "autofocus from +700 (items 47, 58)".
- **Refused:** every reason it will not start, each one something to set or fix. Nothing moves.
- **PLAN:** each test group with its status and why, and under it each checklist item's own status, for example "items: 13 passed, 47 collected, 55 collected".
- **START** runs every group that applies. **STOP (parks)** ends the run and parks. Esc or Space, the emergency stop, ends it without a park.

The command palette lists it as "Sky run window".

**Sending a night to Claude Code: the bundle and the hand-off (3.3.45).** Any night can go to Claude Code: an unattended sky run, a normal night of imaging like a Saturn session, or a night with Browser mode's test suite run against the app. Run the command from the RadukCapture folder.

- **After a sky run,** the log's line starting `[SKYRUN] to hand off:` gives the exact command.
- **For a normal night,** the app writes a line starting `[NIGHT] to hand tonight to Claude:` when it closes. If you've started the app again since, use `raduk_log.prev.txt` as `--log`.

```bat
python tools\sky_handoff.py "<data root>\field-results\<night>" --night <night> --log "<raduk_log.txt>" --logs "<logs folder>" --captures "<capture folder>" --rig "<rig.ini>"
```

**After a Browser mode test night,** run Browser mode's tests against the running app first (`cd tests\web` then `npm test`). Then add `--dash tests\web\results\dash-results.json` to the command above.

What it does:
1. **Builds the bundle** in `field-results\<night>`:
   - `bundle.json`, saying which kind of night it was;
   - `summary.md`: a sky run's tests with each item's status; a normal night's recordings, Autorun rankings and validation log; a Browser mode night's test counts and each failure;
   - the night's log lines;
   - `recordings.txt` (paths only; no recordings are copied);
   - the night's `autorun_*.txt` rankings, including any written after midnight, and the validation log;
   - Playwright's report, for a Browser mode night.
2. **Commits it on its own branch** from `master`, in a separate worktree, so your checkout and its edits aren't touched. The branch is `field/<night>` for a sky run, `field/<night>-imaging` or `field/<night>-dash` for the others. Only a sky run marks the clear-night checklist. Running it again for the same night adds to the branch it pushed before.
3. **Pushes, and starts Claude Code headless.** Claude reads the evidence, writes `findings.md`, may propose UNVERIFIED changes and small fixes, and opens a **draft** pull request. It can't merge or push to `master`.

When it stops early:
- **An emulator sky run** is bundled, but not committed.
- **With `Offline=1`** the commit stays on this PC.
- **If Claude Code is missing or fails,** the bundle is still pushed, and it says the analysis is owed.

`--dry-run` builds the bundle and says what it would do; `--no-claude` pushes without the analysis.

### PARK and SKY RUN (3.3.39)

On the RADUKCAPTURE tab, under MOUNT JOG:

- **PARK** takes two taps (the first arms it for 4 seconds), so a phone in a pocket cannot move the scope. It shows parking, PARKED with tracking off, or why a park failed, and is greyed out until `SkyParkAltAz` is set.
- **SKY RUN** starts the unattended run. The app checks the rig first and lists every reason it will not go. Then it waits for the dark window (`SkyDarkSunAltDeg`), runs each test group that applies to what is in view, and parks at the end. The card shows the plan with each group's status, the step now running, and why the run ended. **STOP** ends the run and parks; ESC or the mount window's STOP ends it without a park. Results go to `field-results\<night>\results.json`, for `tools\sky_checklist_update.py`. Two groups are carried out so far: **tracking** (checklist 48 to 50) and, from 3.3.40, **any planet** (1, 13, 47, 55, 58). The others are listed as not built yet, never as failed.

**The planet group, step by step** (about 20 minutes): GoTo and PLANET LOCK; then two autofocus sweeps, one started 700 steps out and one 700 steps in, inside the focuser's travel guard (their difference is item 47's repeatability); then 60 seconds of recording at the profile's frame, which passes with no unexplained drops and the camera's own rate held (item 13); then the exposure ladder, 90 seconds at each of 2, 5, 10 and 15 ms with the gain found so the planet's highlight sits near 70% (item 55). Each item gets its own status: throughput passes or fails, while autofocus repeatability, the fine pass, the ladder and sharpness are COLLECTED, because what counts as good there is your eye's call. Your exposure, gain and AE setting are put back afterwards however the group ends, and a failed sweep sends the focuser back to where it started. Its recordings are never auto-stacked during the run.

### From another device on your home network

Leoben on Elminster, a tablet, a laptop -- anything on the same network
can use the dashboard, with nothing to type but the capture PC's name.

1. In `rig.ini` on the capture PC, under `[Rig]`, set `WsLan=1` (listen on
   the home network, not only this PC) and `WsLanOpen=1` (a device on the
   home network needs no token). Restart RadukCapture. The log confirms it:
   `WebSocket server on 0.0.0.0:8765 (home network ...) - private-network
   clients need no token`.
2. Let it through Windows Firewall, once, from an administrator PowerShell
   on the capture PC. The rule covers home networks (the **Private**
   profile) only:

   ```
   New-NetFirewallRule -DisplayName "RadukCapture dashboard (home network)" -Direction Inbound -Protocol TCP -LocalPort 8765 -Profile Private -Action Allow
   ```

   If Windows still blocks it, check the network itself is set to Private:
   `Get-NetConnectionProfile`.
3. Open the dashboard on the other device -- through Leoben (**Astro ->
   RadukCapture**), or the file itself -- and in the RadukCapture tab enter
   `ws://<capture PC's name or IP>:8765` once and press **CONNECT**.

From then on it **stays connected**: if RadukCapture is closed, or not
started yet, the dashboard waits and retries -- after 3 s, then 5, 10, 20
and every 30 -- and connects as soon as RadukCapture is up. Only
**STOP RETRYING** / **DISCONNECT** stops that. When Leoben serves the page,
the address is saved on Leoben, so every device that opens the dashboard
through it finds the rig without being told.

**What `WsLanOpen` costs, said plainly:** any web page open in any browser
on your network can then send the rig commands, including mount moves. That
was judged acceptable for a trusted home network. Two things stay closed
regardless: a browser on the capture PC itself still needs the token
(`[BRWSR]` supplies it), and an address from outside your network -- the
port forwarded by mistake -- still needs it too. Never forward port 8765.

It does not trouble a game on the same network: telemetry is a few hundred
bytes twice a second, and the preview picture about 11 KB a second, only
while a dashboard is open.

---

## Jupiter's Red Spot, moons and shadows (`J`, phases 137 and 144)

Which hour of a Jupiter night is worth the derotation window depends on what
faces you. `J` lists, for your site (Jupiter at least 15 degrees up, the Sun
below -6), the next two days of:
- the central meridians now (Systems I, II and III);
- the Red Spot's transits;
- each moon's transits, its shadow's transits, and its occultations and eclipses;
- IMCCE's mutual events.

Since phase 225 these are **one list in time order** in the log, and an item
that overlaps another says so: `Red Spot on the meridian 03:12 UTC ±5 min
(well placed 02:22 to 04:02; on the disc 00:43 to 05:41)  [with: Io shadow
transit]`. The assistant's next 8 hours are the same list.

**The Red Spot** transits when System II reaches its longitude, and that
longitude drifts: each degree moves the transit by about 1.65 minutes.

*Where the longitude comes from (phase 225).* JUPOS (jupos.org) publishes
every measurement of Jupiter's features as WinJUPOS measurement files, one per
measurer, in one archive of about 37 MB. When Jupiter is asked about (`J`, or
Jupiter as the target), at most once a week, the app looks at JUPOS's data
page for a newer archive, fetches it, and keeps every Red Spot measurement in
`data\grs\grs_measurements.csv` (date, System II longitude, centre or the two
ends' midpoint, source, measurer). The archive is kept beside it. JUPOS
states no terms for reuse, so this folder stays on this PC: it is never
committed or sent anywhere. Nothing about your site is sent; it is one plain
fetch of a public page and a public file, and with `Offline=1` none at all.

From that table the app fits a straight line through the last 240 days (one
median a UT day, then without the days more than 3 robust sigmas off). The
**±** beside each transit comes from testing that fit on the table's own past:
standing on every day it holds, predicting 30 to 180 days ahead, and comparing
with what was then measured. On the archive of 2026-08-14 (6,311
measurements, the newest on 2026-07-07): drift 1.6 degrees a month; 68% of
predictions within 1.2 degrees 30 days out, 1.7 at 90, 2.7 at 150 and 3.1 at
180 (2 to 5 minutes of transit time).

*Your own measurements.* Point `GrsOwnMeaFolder` in `rig.ini` at a folder of
your WinJUPOS `.mea` files; they are read by the same parser on each start and
join the table as source `own`.

*Without a table* (before the first fetch, or with a table too thin to fit),
the figure comes from rig.ini as before:
- `GrsLonSys2`: the longitude, degrees, System II;
- `GrsEpoch`: the date it was measured, `YYYY-MM-DD`;
- `GrsDriftDegPerMonth`: the drift.

The defaults are 91, 2026-06-01 and 1.75, and no ± is claimed for them.

*On screen.* The object panel's **RED SPOT** row gives the next transit the
site sees with its ±, and under it where the longitude comes from (`from
JUPOS, 6,311 measurements, newest 2026-07-07`). Since phase 215.0, each pass
has five moments: the spot **comes into view** at the limb 2h29m before the
transit, is **well placed** from 50 minutes before, crosses the **meridian**,
is **past its best** 50 minutes after, and **goes out of view** 2h29m after.
On Jupiter the main view's readout line always shows the next of these that
your site sees (Jupiter above 15° and the Sun 6° down), from the same
calculation: `GRS into view 0h40m ±5m`, `GRS well placed 1h10m`, `GRS CM
1h12m ±5m`, `GRS past best 0h38m`, `GRS out of view 2h17m`, and near the
meridian where it is now, `GRS CM +12m`. A transit in daylight, or with
Jupiter low, is skipped for the next moment the site sees, looking three
days ahead; only if none is seen in that time does it say `GRS none seen
3d`. The object panel shows the same moment under its transit row when it
is not the transit itself. When the newest
measurement is over 60 days old both say so: an amber note on the panel, `old
fix` and amber on the main view. JUPOS's archive is published every few
months, so between archives this is normal and the ± says how much it matters.

*Sources looked at, 2026-12-25.* The BAA's Jupiter Section pages
(britastro.org) refused the connection from here, and Sky & Telescope's
transit page answered 403 to an automated fetch, so neither is used. JUPOS's
archive is the one machine-readable source found.

**Moon events** are fetched from JPL Horizons, three days ahead, and cached.
Shadow transits are worked out from the moons', the Sun's and the Earth's
positions. Without a connection, the central meridians and the Red Spot still
work; the moon events come from the cache. See [Without an internet
connection](#without-an-internet-connection).

**Using it.**
- **`[RUNS]` on Jupiter** puts a due focus sweep off while the Red Spot is within 50 minutes of the meridian or a moon or shadow is on the disc (up to `AutorunPrimeDeferMin`, default 30). The run list notes what was on the disc for each run.
- **The assistant** knows the next 8 hours.
- **The records** say what was on the disc (see [What goes beside each Jupiter run](#what-goes-beside-each-jupiter-run-phases-142-to-144)).

---

## Mutual events of Jupiter's moons (`J`, phase 141.0)

Around each Jupiter equinox, about every six years, the four large moons
pass in front of one another and through one another's shadows. Light
curves of these events, timed to better than a tenth of a second, refine
the moons' orbits, and IMCCE (Paris Observatory) collects them from
observers worldwide in its PHEMU campaign. This season runs from May 2026
to August 2027, with Jupiter's equinox on 16 December 2026 and most
eclipses between October and January.

**`J`** lists the events in the next seven days that can be seen from your
site: Jupiter at least 15 degrees up and the Sun below civil twilight.
Each line gives the middle of the event in UTC, which moon dims which,
how long it lasts, how deep the drop is predicted to be, and the window to
record in. The full list goes to the log; the notification shows the
next one. Half an hour before an event's recording window opens, a
reminder goes up.

**The recording window** starts at least ten minutes before the predicted
start and ends ten minutes after the predicted end, and for an event
longer than ten minutes by its own length. IMCCE warns that long events
can come five to ten minutes off the prediction, and the reduction needs
the flat light before and after the dip.

**What the cautions mean.** They are IMCCE's own advice on which events
to prefer: a drop under 10% is hard to measure; an event within three
Jupiter radii of the planet's limb sits in its glare; a grazing or
penumbral-only event may not happen as predicted. Occultations, and
events involving Callisto, are preferred.

**Where the predictions come from.** IMCCE's own service, fetched when
the app is online and kept in `phemu_jupiter_2026_27.txt` in the data
folder, so the list works offline afterwards. They are refreshed when a
month old. Nothing about your site is sent; visibility is worked out on
this machine. The file is IMCCE's material, kept for your use: do not
publish or share it.

**Recording one: `Shift+J`** (phase 141.1). It asks twice, like anything
that starts a sequence. It arms the next event visible in the coming 18
hours and then:

1. checks the PC clock against a time server (`TimeServer` in rig.ini,
   `pool.ntp.org` by default), because IMCCE needs every frame dated to
   UTC within 0.1 s and the frames are stamped from the PC clock;
2. switches off auto-exposure, autofocus and ROI-following, so nothing
   changes the brightness or the framing during the event. **Set gain and
   exposure before you arm it** so no moon clips: they will not change;
3. starts recording when the window opens and stops when it closes;
4. checks the clock again, writes IMCCE's observation sheet beside the SER
   as `<event ID>.txt`, and puts your settings back.

The sheet is IMCCE's own form, filled in: the event, your site
(`PhemuSite` in rig.ini names it), the telescope, the filter, the exposure
and gain, and both clock checks. Lines marked `[FILL IN]` need you, and
`[CHECK]` flags anything to look at, such as a clock that could not be
confirmed to 0.05 s. `Shift+J` again cancels.

**The light curve** (phase 141.2): TOOLS on the rail → **Moon light curve
(mutual event)**. IMCCE wants the light curve as `<event ID>.dat` next to
the sheet. Choose the event's SER, then:

1. With the option `--list` (the default), RUN lists the moons it finds on the
   first frame, with an index each. Jupiter and anything cut by the frame's
   edge are left out. A moon marked CLIPPED was saturated: IMCCE cannot use
   it, so lower the gain or exposure next time.
2. With the options `--pair-idx A B --ref-idx R --sheet <event ID>.txt`, RUN
   measures the two moons of the event together and a third as the
   reference, and writes `<event ID>.dat`.

The pair is measured together on purpose: during an occultation the two
moons merge into one blob, and IMCCE's own example measures them that way.
`--sheet` reads the clock offsets Shift+J measured and corrects every date
to UTC, then notes the `.dat` on the sheet. Without it the dates stay PC
times and the tool says so. Frames with a clipped pixel in an aperture are
dropped and counted, and the points are binned between 0.2 and 2 seconds
to stay within IMCCE's 10,000 lines. The "deepest point" it prints is a
quick look, not a fit: IMCCE does the fitting.

Send the `.txt` and the `.dat` together, after filling in the `[FILL IN]`
lines (IMCCE's address is at the top of the sheet).

Frame times are stamped from the PC clock and are not corrected; the sheet
gives the offset to add. The delay between the camera's exposure and the
PC's timestamp has not been measured, and the sheet says so. If UDP port
123 is blocked, the clock check fails and the sheet says that too.

Frame the moons, not Jupiter: both moons of the event in the frame, a
third as a reference if it fits, and Jupiter outside if you can.

## Weather

RadukCapture fetches the site's weather itself (from 3.3.35): current
conditions from Open-Meteo, 7Timer's seeing forecast, and NWS alerts inside
the US. Leoben, the assistant on Elminster, can still supply it instead.
`WeatherSource=` in `rig.ini` chooses:

| `WeatherSource` | Where the weather comes from |
|---|---|
| `internal` | RadukCapture's own fetch. The default when no `LeobenUrl` is set. |
| `leoben` | Leoben only, as before 3.3.35. |
| `both` | RadukCapture's own fetch, with Leoben standing in when it has no fresh reading. Every 10 minutes the session log gets a `WXCMP` line with the two readings side by side. The default when a `LeobenUrl` is set, so nobody loses weather on upgrade. |
| `off` | No weather. |

The log says which is in use at start: `[WX] Weather source: both`.

**RadukCapture's own fetch**

- **It needs a site in `rig.ini`.** With no site, nothing is asked for: the
  app never requests the weather at latitude 0, longitude 0. The site is
  sent rounded to 0.01 degree, about a kilometre.
- **It goes through the offline switch.** With `Offline=1`, nothing is asked
  of the internet and the `WX` row says `offline`.
- **Timing.** Current conditions every 10 minutes (2 after a failure), 7Timer
  hourly, and NWS alerts every 10 minutes. The log notes each source only
  when its state changes, for example `[SKYWX] open-meteo: ok` or
  `[SKYWX] 7timer: offline`.
- **The last good reply is kept.** It is also saved in `weather_cache.txt`
  beside the other data, so after a restart without internet the app still
  has the last weather, with its age.
- **A missing value stays missing.** A reply with no cloud figure gives an
  unknown cloud, not a guess.
- **No score yet.** The row shows the readings and the source, but no
  GO / CAUTION / NO-GO; a verdict made for planets is the next stage
  (165.3). Open-Meteo's data is licensed CC BY 4.0: weather data by
  [Open-Meteo.com](https://open-meteo.com/).

**Leoben** (`WeatherSource=leoben` or `both`)

- On Elminster, Leoben has to accept requests from the network: in
  `leoben.config.json`, `server.expose_lan` set to `true`, and a
  `LEOBEN_API_TOKEN` in its `.env`. Leoben refuses to listen on the network
  without both.
- On the capture PC, in `rig.ini`: `LeobenUrl=http://elminster:5000` (or
  Elminster's address) and `LeobenToken=` the same token.
- When Elminster is asleep or busy, RadukCapture asks again every 2 minutes.

**What the weather is used for**, from whichever source:

- **The ADC.** Dispersion scales with air pressure and temperature, and the
  model has used a standard atmosphere for your elevation and a fixed 15 C.
  With a fresh reading it uses the real air. Weather services report
  sea-level pressure; RadukCapture converts it to the pressure at your
  elevation before using it -- the sea-level figure would overstate
  dispersion by several percent. The log says when live air is in use:
  `[WX] ADC now uses live air (internal): ... hPa at the site`.
- **The status window's `WX` row** -- see **The status window**.
- **The dew risk** in the warning when the target fades.
- **The hourly `SEEING` line** pairs 7Timer's seeing forecast with the
  seeing measured that hour.
- **The observation record** written beside each capture keeps the cloud,
  temperature, humidity, wind, dew point and pressure at the start of the
  run, and the source.
- **The assistant** is told the measured conditions and where they came
  from, or is told plainly that it does not know.

After 30 minutes without a fresh reading, the ADC goes back to the standard
atmosphere and the record leaves the weather out rather than write a stale
sky.

**In Browser mode.** The SKY CONDITIONS panel shows the app's
weather when the dashboard is connected, and says where it came from. Not
connected, the dashboard asks Open-Meteo itself, but only once a location is
set in it. When the app has `Offline=1`, the dashboard asks the internet for
nothing, not even its forecast tab or an address lookup, and says
`NO FORECAST OFFLINE`. A value the reading does not give shows `--`. The ↻
beside the source asks the app for a fresh reading.

---

## Flights overhead

Phase 204. RadukCapture fetches the live
aircraft near your site itself, straight from the capture PC and never
through Elminster, so that a plane crossing the field can be known for a
flight. Built so far: the data and its indicator (204.0), the aircraft on
the sky map (213.0), and each aircraft's path through your sky over the
next 30 seconds, with how close it passes the scope (204.1), a line on the
preview naming one in or near the camera's field (204.2), the recording's
record of every aircraft that came near (204.3), and a warning before one
crosses the field (204.4). Starting a recording by itself for a crossing,
in the plan as an option off by default, is not built
([`docs/Phase204-Plan-Flights-Overhead.md`](docs/Phase204-Plan-Flights-Overhead.md)).

**The indicator.** The status strip across the top of the main view has a
`FLIGHTS` field:

| Shows | Means |
|---|---|
| `FLIGHTS 6` in green | The feed is answering. 6 aircraft are in the air within the circle round the site. `FLIGHTS 0` in green is an empty sky, not a fault. |
| `FLIGHTS DOWN` in red | No good reply for over 30 seconds, or none yet. Hover for the reason; the log says it too, once each time it changes, for example `[FLIGHTS] Flights: down - adsb.fi: offline: the internet is not being asked.` |
| `FLIGHTS OFF` in grey | `FlightSource=off` in `rig.ini`. |

Down is fine: nothing else waits on it, and capture, focus and tracking
carry on as before.

**On the sky map, and the pass near the scope (204.1, not yet tried on the
rig).** Each aircraft above the horizon is a small plane on the map with
its flight and height and a fading trail. RadukCapture works out where it
will be for the next 30 seconds from its speed, track and climb, as seen
from your site. An aircraft that is within 3 degrees of where the scope
points, or whose path passes within 3 degrees of it in that time, is
ringed amber. Hover over it for its flight, type, height, distance,
altitude, how fast it is crossing the sky (degrees a second), and, when it
is coming, "passes 0.8 deg from the scope in 12 s". The height is the
aircraft's GPS height when it sends one. Otherwise it is its altimeter's
pressure altitude corrected with the day's sea-level pressure from the
weather, about 27 ft for every hPa away from standard, as a pilot's
altimeter reads when set to it. The prediction is only as good as the
feed: from the internet a fix can be 10 seconds old, about 0.6 deg out for
a plane 10 km away, so it can say "near the field" but not "in the field".
A local receiver's fresher fixes would do better. Clear-night item 188.

**On the preview (204.2, not yet tried on the rig).** When an aircraft is
in the camera's field, or will cross it or pass within one field of it in
the next 30 seconds, the information band beside the image names it:

| Shows | Means |
|---|---|
| `AAL1234 B738 31,000 ft, 12 km - in the field` in amber | Its predicted position is inside the frame now. |
| `AAL1234 B738 31,000 ft, 12 km - crosses in 8 s` in amber | Its path goes through the frame in 8 seconds. |
| `N123AB 4,500 ft, 3 km - passes 0.6 deg off in 14 s` | It comes within one field of the frame but misses it. |

The first of them is shown: one in the frame before one about to cross,
then the soonest. The field's size comes from `PlateScaleArcsecPx` and the
frame's size in pixels; where the scope points comes from the mount. The
line sits in the band, never over the image, so it never covers the
planet. It needs the feed, the site, the mount's position and a plate
scale; without any of them there is no line. The log notes
`[FLIGHTS] near the field: ...` when one first comes near. Clear-night item
189.

**In the recording (204.3, not yet tried on the rig).** While a run records,
RadukCapture looks once a second at where each aircraft will be over the
next moment, and keeps every one that comes within 2 degrees of where the
scope points: its closest approach, when, about which frame, and the
stretch it spent inside the field. At the stop:

- the observation record gets an `aircraft` line, closest first, for
  example `aircraft = AAL1234 B738 0.05 deg at 04:12:35Z, about frame 520,
  in the field 1.8 s (about frames 520 to 700), 31,000 ft, 12 km`;
- `telemetry.db` gets the run tag `aircraft` with the same words;
- if one crossed the field, the run is also tagged `golden_candidate`, so
  the SER waits for your word (`--golden` or `--not-golden` in
  `tools\ser_record.py`) before it can be listed as safe to delete. A plane
  only near the field does not hold the file.

The log has a `[FLIGHTS] this run:` line. The frame numbers are worked out
from the run's frame rate, so they are "about" a frame: look a little
either side for the streak. It needs the same things as the preview line,
and the same caution: from the internet feed, a crossing can be off by a
few seconds. Clear-night item 190.

**A warning before a crossing (204.4, not yet tried on the rig).** When an
aircraft's path goes through the camera's field in the next 30 seconds, the
notification bar under the preview says so in amber and counts down once a
second: `Aircraft: AAL1234 B738 at 31,000 ft crosses the field in 12 s`,
then `... in the field now`. With `AudioCues=1` two quick high notes sound
once, at the first warning, so you can look up from the screen. A plane
only passing near the field is never warned of, and the same aircraft is
not warned of again for a minute after its pass. `FlightWarn=0` in
`rig.ini` turns it off. From the internet feed the countdown can be a few
seconds early or late; a local receiver would tighten it. Clear-night item
191.

**Where the data comes from.** Not the FAA: aircraft broadcast their own
position (ADS-B), and volunteer receivers pool what they hear. Leoben
reads the same kind of pool (adsb.lol); RadukCapture asks
[adsb.fi](https://adsb.fi)'s open data directly, because adsb.lol now
limits a client without a key to 500 requests a day, which a 5-second poll
would use up in 42 minutes. adsb.fi asks for credit and allows personal,
non-commercial use only. If a receiver is ever added on the home network
(an RTL-SDR stick with readsb or tar1090), `FlightSource=receiver` reads it
instead, with no internet at all.

- **It needs a site in `rig.ini`.** The site is sent rounded to 0.01
  degree, about a kilometre, and the circle is trimmed back to the exact
  site when the reply comes in.
- **It goes through the offline switch.** With `Offline=1` nothing is asked
  of the internet and the field is red.
- **Timing.** Every 5 seconds while the feed answers, every 15 while it does
  not. adsb.fi allows one request a second.
- **What is kept.** Each aircraft's identity (flight, registration, type),
  position, altitude, speed, track and climb rate. A position older than a
  minute is dropped as the wrong place.

| `rig.ini` | Default | Means |
|---|---|---|
| `FlightSource` | `internet` | `internet` (adsb.fi), `receiver` or `off` |
| `FlightReceiverUrl` | empty | `http://host:port/path` of a local receiver's `aircraft.json`, for `FlightSource=receiver`, for example `http://raspberrypi:8080/data/aircraft.json` |
| `FlightRadiusKm` | `40` | The circle round the site that is kept, 1 to 400 km |
| `FlightWarn` | `1` | Warn before an aircraft crosses the camera's field (phase 204.4); `0` for no warning |

## Hardware Reference

| Device | Model | Connection |
|--------|-------|------------|
| Telescope | Celestron 8SE SCT | — |
| Camera | ZWO ASI678MC | USB3 |
| Focuser | ZWO EAF | USB |
| Mount | NexStar (8SE single-arm) | USB-serial, port auto-detected |
| Dew heater | Celestron Smart DewHeater Controller 2x: the dew ring on heater 1, a camera strap on heater 2 | USB-C (AUX over USB serial, 115200), found by USB id |
| Alignment | StarSense AutoAlign | — |

**Plate scale:** 0.203 arcsec/pixel (206.265 × 2.0µm ÷ 2032mm)
**Sensor:** Sony IMX678, 3840×2160, **2.0µm** pixel pitch
**Field of view:** 12.99' × 7.31' at full frame
**EAF safe test position:** 50000 (physical position currently 150000)
**HCG threshold:** gain 182 (above this = high-conversion-gain mode)
**Site:** auto-detected at startup (see *Observing site* below); stored in rig.ini
**ADC model:** Edlen 1966, pressure from site elevation, T=288K

**Tracking limits, measured each night (phase 228.0).** While the guider holds a lock, it measures what the 8SE's own drive does and logs it with `[LIMITS]`:

- *Altitude stick-slip*: the altitude axis sticks, then lets go. Each let-go of 4 arcsec or more within 1.5 s, after the tube stood still, logs `[LIMITS] altitude stick-slip N: let go ..."` with its size in arcsec.
- *Creep*: the steady rate the guider has to add on top of the sky model, on each axis, sampled once a minute, in arcsec per minute.
- *Azimuth lag*: how long the azimuth motor took to start answering at calibration, in seconds.

When guiding stops, a summary gives the count, the rate per locked hour, the median and worst let-go, the creep median and worst on each axis, and the worst lag. The startup log, and every summary, says where the dew heater controller was mounted that night. Set `HeaterControllerOn=tube` or `HeaterControllerOn=tripod` under `[Rig]` in rig.ini. The weight on the front of the tube may change the altitude figures, and the lines exist so nights can be compared. They measure only and change nothing in how the mount is driven.

---

## What is remembered between sessions

The app reopens where you left it. `rig.ini` keeps the live camera state and
capture format — gain, exposure, gamma, white balance, USB bandwidth,
resolution and bit depth — written whenever the format changes and on a
clean exit, and restored at launch.

Before v1.2.3 startup wrote fixed values over whatever the rig had been
doing (gain 100, 8 ms, full frame, 8-bit), so a night of tuning survived
only if it had been saved into a profile first, and the capture format did
not survive at all.

A first run still comes up at full frame, 8-bit. Values that cannot be used
are ignored individually rather than discarding the whole session, so one
bad number does not reset everything.

**This is not the same as a profile.** The session is simply where you left
off; a profile is a named set of settings for a target that you choose to
load. See [Profiles](#profiles).

Also remembered: night vision, and whether AI advice is on.

---

## Profiles

A profile is everything the rig should be for one target: gain, exposure,
gamma, white balance, USB bandwidth, resolution, bit depth, focus position,
focus step sizes, tracking mode, file prefix and capture limit.

Profile files name their pixel format in words (`pixel_format=raw8`) under
`format_version=2` (phase 149.0b). A profile saved by an older version, with
the camera maker's number in `img_type`, still loads, and is rewritten in the
new form the next time it is saved.

### Loading one

**Automatically.** Picking an object on the sky map, in the GoTo panel or in
the object info panel loads the matching profile before the slew starts, so
the camera is ready when the mount arrives. Matching is by name: `Jupiter`
finds the Jupiter profile, anything starting `M` and a digit finds `DSO`,
`Moon` finds `Moon`. No match leaves the current settings alone and says so
in the log.

**By hand.** Pick it under **Target** in the CAPTURE section and press
`LOAD`.

Either way it applies the camera settings, drives the focuser to the
profile's focus position, sets the tracking mode, sets the resolution and
bit depth, and fills in the prefix and capture limit — and the panel updates
to match, so what you see is what the camera is doing.

### Resolution: who wins

Three things can set resolution, and the last one to act wins:

| Action | Effect |
|--------|--------|
| Startup | Full sensor, 8-bit — always, whatever the active profile says |
| Loading a profile | The profile's resolution and bit depth |
| A toolbar button | What you pressed, overriding either of the above |

So the app always opens at the widest field, a target selection narrows it
to what that target wants, and `FULL` is always one press away. Loading a
profile does **not** move the ROI on the sensor — a profile says how wide to
read, not where to point; the mount and the tracker decide that.

### Saving one

`SAVE` records the **live** rig, not the stored profile: the camera's actual
gain, exposure, gamma, white balance, USB bandwidth, resolution and bit
depth, the focuser's actual position, and the prefix and limit as they stand
in the boxes. So a night of tuning is kept by pressing `SAVE`, and anything
you change in CAPTURE is part of the profile from then on.

**Worth knowing about your saved profiles.** Because `SAVE` records the live
resolution, and because the emulator used to force 1280x960 regardless of
what was asked, five of the eight profiles on disk — Jupiter, Saturn, Mars,
Venus and Moon — hold 1280x960 rather than the 640x480 (or 1920x1080 for
Moon) their defaults intend. That did nothing before, because loading a
profile ignored resolution. It does something now. If you want Jupiter back
at 640x480 for the frame rate, load it, press `640`, press `SAVE`.

### Focus steps

`+` / `-` move the focuser out / in by the profile's **fine** step and `]` / `[`
out / in by its **coarse** step (10 and 100 by default). `F` and `Shift+F` step
outward only. A key pressed while the focuser is still moving adds to where it was
going (3.3.61). Typing in a text box never moves the focuser. Change them in the profile
editor for a target that wants finer control.

### The EAF on Bluetooth, and its battery (phase 222.0)

An EAF with Bluetooth and a battery keeps working when its USB cable comes
out, and the app keeps using it:

- **The cable comes out.** As before, the app notices within about 2 s
  that the focuser stopped answering and looks for it on USB. When it isn't
  there, it looks over Bluetooth by the EAF's Bluetooth name, which it read
  over USB and keeps in `data\eaf_bluetooth.ini`. The scan and connection
  take a few seconds and run in the background, so the app doesn't freeze.
  The bar says **Focuser on Bluetooth at** the position and the battery.
  Moves, autofocus and GO TO work as on USB.
- **The cable goes back in.** Every 5 s the app looks for the same EAF on
  USB (by serial). Once it has seen it twice running, it switches back,
  never while the focuser is moving or autofocus is running, and the bar
  says **Focuser back on USB**.
- **Nothing moves during either switch.** The EAF keeps its own step count.
  The app checks that number against the saved one on every switch, as on
  any reconnect. If they disagree, absolute moves are refused until you
  answer, as after an unplug.
- **If Bluetooth can't be found** (out of range, switched off, or this EAF
  has none), the log says why. The app tries again after 10 s, 20 s and
  40 s, then once a minute, while still looking on USB every 3 s.

The first time, the EAF has to open on USB once, so the app can learn its
Bluetooth name. If an EAF has never been seen on USB, the app connects to
it over Bluetooth only when it is the only EAF in range. If the app starts
with the cable out and a name already saved, it looks for the EAF over
Bluetooth straight away.

**The battery.** The battery charge is shown as the EAF reports it: on the
FOCUS tab after the focuser's state ("AT REST · battery 78%", or "on
Bluetooth, battery 22%"), and on the status bar as **EAF BAT 78%** (**EAF BT**
while on Bluetooth), amber at 25% and red at 10%. A notice says **plug the EAF
in soon** at 25% and **plug the EAF's cable in now** at 10%, each once; a
charge back above 30% (or 15%) lets it say so again. The charge is read once a
minute, because each read over Bluetooth is a round trip. Every battery figure
the EAF gives (voltage, currents, temperature, health, cycles) goes to the
log as `[FOCUS] battery ...`, in the SDK's own units, which ZWO's header
doesn't name. With no reading there is no figure: nothing is estimated.

Turn it off with `rig.ini` `[Rig] EafBluetooth=0` (USB only, as before).

---

## Advice from the AI (`W`)

Separate from the chat panel, which answers when you ask. This one watches
and occasionally remarks — at most once every three minutes, never while
recording, and only when something has actually changed. **Off by default**;
`W` turns it on and it is remembered.

**The software decides what is worth saying, not the model.** It checks for
specific conditions — target below 30 degrees, frames dropping, mount not
tracking, sensor cropped small — and the model is only asked to put one of
them into a sentence. That restriction exists because the first version let
the model judge, and it confidently advised *"lowering gain for improved
dispersion visibility"*, which is nonsense. Advice that sounds like
expertise and is wrong is worse than no advice, so the model is no longer
allowed to invent a reason it was not handed.

It never operates anything. It produces a sentence in the notification bar
and nothing else — it has no connection to the camera, mount or focuser at
all.

If nothing is wrong, it says nothing and costs nothing: with no condition
found, the model is not called.

Needs Ollama running locally. If it is not, turning advice on says so.

---

## Display stretch

Two sliders in the IMAGE section, **Black** and **White**, that decide which
part of the brightness range fills the screen:

    shown = (value - black) × 255 / (white - black)

Raise **Black** until the background goes properly black. Lower **White**
until the target's detail fills the range. Anything below black shows as
black, anything above white as white.

**This changes only what you see.** Nothing recorded is affected, which is
the point — it is how a faint target becomes visible without touching gain
or exposure, both of which would change the data. `L` switches it off and on
so you can compare, which is the only reliable way to tell whether a stretch
is helping or just making the noise bigger.

Use the **histogram** below it to choose the points. The three rows are the
real red, green and blue channels, so a single channel about to clip is
visible on its own — before v1.2.3 all three rows drew the same luminance
figure, which looked like a colour histogram but could not show that.

**The automatic stretch** (`Shift+L`, phase 140.3, on by default). Short
planetary exposures look dark even when they are right. The automatic stretch
sets the two points from the target itself, twice a second:
- **black** just above the sky;
- **white** so the target's brightest part shows at about 90% of the screen.

It never darkens a bright target and never amplifies more than 8 times.
Touching either slider, or turning the stretch off with `L`, hands control
back to you. Whenever any stretch is on, the view carries an amber tag:
`DISPLAY STRETCHED (AUTO)`, or `DISPLAY STRETCHED` for your own. The
histogram, the analyser, auto-exposure and the recording still see the raw
data.

The status line reads `Stretch: 20-180` when it is doing something,
`Stretch: on, 0-255 (no effect)` when the window is open wide enough to
change nothing, and `Stretch: off (L)` when disabled. The sliders cannot be
crossed over; the window is held at least 4 levels wide.

---

## Dark and flat frames

Two corrections, both applied to **what you see** and not to what gets
recorded.

A **dark** records what the sensor reports with no light reaching it: thermal
signal, and hot pixels that sit at the same bright spot every frame. Subtract
it and the clutter goes, which matters most while focusing — a field of hot
pixels looks like detail.

A **flat** records how unevenly the optics deliver light: vignetting, and the
shadows of dust on the sensor window. Divide by it and the field evens out.

### Making them

Press **DARK** in the IMAGE section, **cover the telescope completely**, and
leave it. It averages 32 frames and saves the result. Press **FLAT** pointing
at something evenly lit — a white screen, or twilight sky through the scope
— again 32 frames. **CLEAR** deletes both.

It averages rather than taking one frame on purpose: a single dark carries
its own random noise into every frame you subtract it from, which can leave
you worse off than before.

Masters are saved next to your captures, so they are still there next launch.

### When a master stops being valid

A dark is only correct for the gain, exposure and temperature it was taken
at, because that is what determines the thermal signal. The status line says
which state it is in:

| Status | Meaning |
|--------|---------|
| `Cal: none` | Nothing built. |
| `Cal: dark ON` | Being applied, and nothing looks wrong. |
| `Cal: dark ON(taken at a different gain)` | **Still being applied**, but it will be imperfect. Rebuild it. |
| `Cal: dark off(wrong resolution)` | Loaded and **not** applied — you changed resolution since. Rebuild it. |

Resolution and bit depth are hard requirements: a master of the wrong shape
cannot be subtracted at all, so it is refused rather than misapplied. Gain
and exposure are warnings, because an imperfect dark usually still beats
none.

### What they do not touch

The recorded SER keeps the raw sensor data, and so does the sharpness
reading. That is deliberate: your stacker does this better with the whole
frame set, raw data stays useful if a master turns out to be wrong, and the
sharpness scale was calibrated against raw frames.

So for a real session, these are a **focusing and framing aid**. Take darks
and flats with your stacker for the final image.

---

## Filters

A filter is a piece of glass in front of the sensor that only lets certain
colours through. This rig normally has a **UV/IR cut** filter fitted — it
blocks the invisible light either side of what the eye can see, which the
camera is otherwise sensitive to and which arrives out of focus with
everything else.

The app **cannot detect** which filter is fitted. Nothing in the camera
reports it. So you tell it once, in **SETUP → Filter fitted to the camera**,
and it remembers in `rig.ini`. You only need to touch it when you physically
change filters, which on this rig means taking the camera off the scope.

### Why it matters

Atmospheric dispersion is the sky splitting a planet into a faint red and
blue fringe, worse the lower the target sits. How much depends entirely on
**which wavelengths reach the sensor** — so the same night, at the same
altitude, gives wildly different answers depending on the filter:

| Filter | 50° alt | 40° alt | 30° alt | Verdict at 40° |
|--------|---------|---------|---------|----------------|
| UV/IR cut (400–700nm) | 1.13″ | 1.61″ | 2.33″ | recommended |
| None (380–1000nm) | 1.59″ | 2.25″ | 3.28″ | **REQUIRED** |
| IR pass 685 (685–1000nm) | 0.29″ | 0.41″ | 0.60″ | not needed |
| Methane 889 (880–900nm) | 0.01″ | 0.02″ | 0.03″ | not needed |

A narrow band disperses almost nothing — that is part of why IR imaging
punches through poor seeing. A wide-open sensor with no filter disperses
most of all.

So a wrong setting is wrong in both directions that cost you something.
Told "UV/IR cut" when the camera is actually bare, the app under-warns at
40° — it says *recommended* where the truth crosses into *required*. Told
"UV/IR cut" when you are actually shooting IR-pass, it overstates by 4×,
and you would fit a corrector for a problem four times smaller than
reported.

### Where it shows up

- **FOCUSER section** — `Filter: name (low–high nm)`, directly under the ADC
  readout, so the assumption sits beside the figure it drives
- **SETUP** — the picker. An unrecognised band (because you hand-edited
  `rig.ini` with your own edges) leaves the box blank and is left alone
- **Readiness check** — a `Filter` row, listed as CHECK. It never makes the
  dialog appear on its own; it is there to be read on a night the list
  already opened for some other reason
- **AI assistant** — knows the fitted filter and that it is configured rather
  than detected

### Presets

| Name | Band | Use |
|------|------|-----|
| `UV/IR cut` | 400–700nm | Normal colour planetary. The default. |
| `None` | 380–1000nm | Bare sensor. Widest dispersion; an ADC matters most here. |
| `IR pass 685` | 685–1000nm | Cuts through poor seeing; mono-ish detail on Jupiter and Mars. |
| `Methane 889` | 880–900nm | Narrowband Jupiter/Saturn cloud structure. Very dim — long exposures. |

The upper edges are the practical limit of filter **and** sensor together.
The IMX678 still responds past 1000nm, but weakly enough that it moves the
dispersion extremes very little.

---

## Cord wrap

An alt-az fork turns in azimuth with the camera, focuser, power and serial
cables all hanging off the moving part. Enough rotation one way strains the
connectors and can pull the camera out mid-capture.

What matters is **cumulative travel, not azimuth**. 350° and 10° are next to
each other on a compass but 340° apart in travel if the mount went the long
way round, and a cable only cares how many turns have piled up.

- The readout appears next to Az once travel passes 30°, so a fresh session
  is not cluttered with `+0`.
- It is **signed**: 180° out and 180° back reads 0, because the cable is
  slack again.
- GoTo slews are excluded. A jump of more than 90° between readings is not
  continuous rotation, and counting it would make the total meaningless.
- It works **before alignment**, since it only needs the change between
  readings, not where the mount thinks it is pointing.
- Past the limit (`WrapLimitDeg` in rig.ini, default 360°) it warns once.

**Press CABLES OK whenever you free or re-dress the cables.** Nothing else
resets the count — the app cannot see a cable, so it has to be told.

### Before a slew

A GoTo is checked before it runs. If the result would pass your limit you get
the three numbers that matter and which way to jog to unwind:

```
  Travelled since CABLES OK:  +340°
  This slew adds:              +80°
  Would leave you at:         +420°   (limit 360°)
```

The mount chooses its own path for a GoTo — the protocol carries coordinates,
not a direction — so the forecast assumes the **shortest** turn. If even the
short way breaks the limit, the long way certainly does, so the warning is
never a false alarm, and a slew that happens to *unwind* stays silent.

Unwinding is left to you rather than driven automatically: shedding a turn
means rotating up to 360°, a long motion that can snag something by itself.
Jog in the direction given and watch the wrap figure beside Az fall.

Only slews you start are checked. The sky survey fires dozens unattended and
would otherwise raise a dialog on each.

---

## Keep-out sector

An optional arc of azimuth marking something you cannot point at — a wall, a
tree, the house. A GoTo whose target lands inside it asks first.

Direction is part of the definition and cannot be guessed: **300° to 60°** is
the 120° sector crossing north, while **60° to 300°** is the 240° sector the
other way round. The convention is **clockwise from start to end**. Equal
values mean no sector, which is the default.

Set it in the **SETUP** view, where it is drawn as a wedge so you can see
which sector you have actually described, or directly as `KeepOutStartDeg`
and `KeepOutEndDeg` in rig.ini.

---

## Before you start (readiness check)

Once the camera and mount are up, RadukCapture checks whether the rig can
actually image and writes one line to the log either way:

```
[READY] 7 ok, 0 warn, 1 fail, 0 unknown, 3 to check by hand
[READY]   Alignment  FAIL  mount reports NOT aligned - hand control,
          Align > Quick Align (needs no stars)
```

**A dialog appears only if something failed or warned.** A list that appeared
every launch would be dismissed unread within a week, so a ready rig gets
silence.

The check waits up to **two seconds** for the camera's first frame before it
runs. Without that it raced the capture thread it was checking, reported
`Camera FAIL — open but no frames have arrived` on a camera that was about to
work, and then blocked the launch with a modal dialog about it. A re-check you
ask for yourself does not wait, because by then no frames means no frames.

What it verifies for itself: camera streaming, dropped frames, focuser
present, mount connected, **mount aligned**, **tracking actually driving**,
observing site known, disk space, profile loaded. The two in bold are the
ones that will stop a night dead.

Three things it cannot see and must ask you: dust cap off, tube cooled to
ambient, cables dressed. These are reminders and **never** cause the dialog to
appear on their own. Ticking all three also resets the cord-wrap count, since
that is what confirming the cables means.

A fourth row, **Filter**, is stated rather than asked — it names the filter
the app believes is fitted and the band it uses for the ADC figure. It changes
only when the camera comes off the scope, so being asked about it nightly
would be noise; it is there to be read on a night the list already opened.
See [Filters](#filters).

While the dialog is open the rows **refresh every two seconds**. Walk to the
mount, run Quick Align, and watch the row turn green without restarting
anything. **Explain this** opens the Help section for the first failing row,
and **Continue** is always available — this is advice, not a gate.

**Re-check now** asks the hand control afresh whether it is aligned and
waits for its answer. While it waits, the line under the list **pulses
green**, breathing as autofocus's red edge glow does, and the button reads
**Checking...**. It ends in one plain line, also written to the log:

```
[READY] Alignment re-checked: ALIGNED (the hand control answered in 0.4 s).
[READY] Alignment re-checked: NOT aligned (the hand control answered in 0.5 s). Run Align > Quick Align ...
[READY] Alignment re-check: the hand control did not answer in 5 s (busy in a menu, or its cable). ...
```

The answer is the hand control's own, read fresh: the Alignment row above
waits for three "not aligned" answers in a row before it believes a loss, so
the two can differ for a second or two. Before phase 199.4 the button only
repainted what the app already held, with nothing to show it had run, so a
press looked like nothing happened.

While this dialog is open the app keeps telling the mount it is alive. Its
own loop holds the screen, and before 199.4 the mount's 8-second watchdog
was fed only from the main loop, so leaving this dialog open stopped the
mount and locked moves until STOP. That matters on the owner's rig, where
the hand control takes its time and site from the app: start the app, then
run Quick Align with this dialog open if you like, and press **Re-check now**
when it finishes.

**READY** in the TELESCOPE section reopens it whenever you want — unlike the
automatic appearance, that always shows the list whatever it says, because
you asked for it.

Set `ShowReadinessCheck=0` in rig.ini to suppress the automatic appearance.
The READY button still works.

---

## Stacking a finished capture

RadukCapture does not produce the final image. It records the video and
shows a quick-look stack so you can judge sharpness at the telescope;
**AutoStakkert** does the real work afterwards, and better than anything
here would.

`K` hands the last finished recording to AutoStakkert. Setting
`AutoStackOnStop=1` in `rig.ini` does it automatically whenever a capture
ends normally - you press stop, or it reaches its frame or time limit. An
emergency stop never triggers it.

**This used to say it did not work. It does — re-measured 2026-10-18.**
For a while this section carried a "known problem, unresolved" warning:
AutoStakkert started, parsed every option, and never began processing.
That was measured again on one 158 MB recording, three ways, with no
reinstall and no reboot in between — on its own from PowerShell, through
this app's own handoff, and through the handoff again with AutoStakkert
already open. All three stacked, in about 51 seconds each.

What originally caused it is unexplained and no longer reproducible.
`AutoStackOnStop` is still off by default, but for its own reason now:
stacking is minutes of CPU on the machine running the capture, and that
should be something you choose rather than something that happens to you
mid-session.

You can always run the command yourself:

```
AutoStakkert.exe "<file>.ser" /apgrid /process /hide /exit
                 /outputdirectory "<folder>"
```

### QUICK STACK, inside RadukCapture (3.3.168, phase 183.2a)

A first stack without leaving the app: every frame of a finished SER is
ranked, the best N% are lined up to a fraction of a pixel on the best frame
and averaged in 16 bits. A planet is lined up by its disc first and then by
correlation; the Moon or the Sun filling the frame by correlation alone.
It is AutoStakkert's global alignment without its many alignment points, so
AutoStakkert still does better on a large or distorted target. For now it
runs from the PLAY window's QUICK STACK button (183.2b, see PLAY under
CAPTURE) or from the command line:

```
RadukCapture.exe --tool quick_stack "<file>.ser" --percent 25
```

It writes `<file>_quickstack25.fits` (16-bit, three colour planes,
unsharpened, ready for wavelets elsewhere), `<file>_quickstack25.csv` (every
frame's score, position, shift and whether it was used) and a `.ppm`
preview, beside the recording. Bench tests line frames up to about 0.03 px.
Pixels near the edge are averaged over the frames that reach them. Not yet
run on a real recording.

### QUICK STACK against AutoStakkert (phase 183.3)

Is QUICK STACK good enough, or does it lose visibly to AutoStakkert? The
harness answers that on your own recordings. It stacks the same SER both
ways, at the same share of frames, and scores the two results on two
things:

- **Detail power:** how much fine detail each stack holds, measured over the
  scale where seeing-limited detail lives, with each stack's own noise taken
  out first so a noisier stack is not rewarded. A figure of 0.80 means QUICK
  STACK holds 80% of AutoStakkert's detail.
- **Edge width:** how blurred the sharp steps are (the planet's limb, ring
  edges, crater shadows), read at the same places in both stacks. Soft
  shading such as belts is left out. A figure under 1 means QUICK STACK's
  edges are wider.

Before scoring, AutoStakkert's image is brought onto QUICK STACK's grid
(half the recording's width for a colour camera), lined up to a fraction of
a pixel, and matched in brightness, so a dimmer or shifted image is not
counted against either. Two recordings that do not line up are refused
rather than scored.

One recording:

```
RadukCapture.exe --tool stack_compare "<file>.ser"
```

It looks for AutoStakkert's result in `<file>_AS\AS_Pnn\` (the folder
AutoStakkert's headless run writes; it picks the percentage nearest 25 and
skips sharpened copies) and runs AutoStakkert where there is none, using
`AutoStakkertPath` in `rig.ini` or the usual install folders. `--as
"<image>"` names a result you stacked yourself; `--percent P` sets the share;
`--no-autostakkert` never starts AutoStakkert. It reads AutoStakkert's TIFF
(uncompressed or Deflate, not LZW), PNG and FITS.

The fixed test set (five recordings from the night of 2026-11-23/24, listed
in the stacking plan) in one go:

```
RadukCapture.exe --tool stack_harness "<captures folder>"
```

It finds each recording under the folders given, writes
`<file>_harness.txt` (every figure) and `<file>_harness.ppm` (the two stacks
side by side) beside each one, and `stack-harness-<date>.csv` in the first
folder. `--only Jupiter` runs just the recordings whose name contains that
text. A recording AutoStakkert has already stacked is not stacked again.

The clips the app keeps beside each recording (pixel samples, phase 196.2)
work the same way, so the harness still has real frames after the SERs are
deleted:

```
RadukCapture.exe --tool stack_harness --samples "<TelemetryDir>\samples"
```

It runs every `_clip300.ser` under that folder, reads each one's target from
the `_samples.txt` beside it, and ends with a line of its own for the clips;
Gate G1 stays the fixed set's. Give a captures folder as well to run both.

The last line, **Gate G1**, is a proposal, not a decision: QUICK STACK
"loses" on a recording when its detail power is under 0.80 of
AutoStakkert's or its edges are more than 10% wider, and G1 reads "loses"
when it loses on most of at least three recordings. Those thresholds are
guesses until the real results have been looked at (clear-night item 109);
the call is yours. Bench tests only so far: on synthetic stacks it ranks a
sharper, a blurrier and a noisier AutoStakkert correctly. Not yet run on a
real recording or with AutoStakkert itself.


If it ever does misbehave, AutoStakkert's own log at `debug_data\log.txt`
tells you which kind of failure you have, and the two look identical from
outside:

- **Switches logged, but no `Processing started`** — AutoStakkert received
  the instructions and did not begin. That is the failure this section used
  to describe.
- **No `command line ...` lines at all** — the switches never arrived. This
  is almost always a shell problem rather than an AutoStakkert one: run from
  **Git Bash or another MSYS shell**, `/apgrid` is rewritten into a path
  (`C:/Program Files/Git/apgrid`) before AutoStakkert sees it. Use PowerShell
  or `cmd`.

A working run prints `Processing started` about half a second after
`started...`.

### The `_quality.txt` file

Every recording gets one, listing a sharpness score per frame.

**AutoStakkert does not read it.** It measures quality itself, and does so
separately around each alignment point, so a single score per frame could
not drive its choices anyway. The file is for you: it records how the
seeing ran across a capture, and it is what tells you the next morning
which runs were worth keeping.

Before v1.2.2 it held whichever score the analyser happened to have last,
repeated across long runs of frames, and could not rank anything. It is now
measured per frame.

---

## Moving recordings to the archive drive

Most PCs have one fast drive and one or more big, slower ones. Capture
has to go to the fast one: on 2026-11-22 a 280 MB/s run written straight to
StarMachine's slower S: filled the write buffer and dropped frames. A night
of runs is more than the fast drive holds, so RadukCapture can move finished
recordings to the slow drive by itself (phase 183.7).

Set `ArchiveFolder` in `rig.ini` to a folder on the big drive, for example
`ArchiveFolder=S:\RadukArchive`. That is all. Once a minute, while nothing
is recording and the write buffer has drained, every recording older than
`ArchiveAfterMinutes` (default 30, so `K`, `Shift+K` and PLAY still find the
last run where they expect it) is:

1. copied to the same place under the archive folder, as a `.part` file;
2. read back from both drives and compared: same size, same 64-bit hash, and
   for a SER the same frame count and timestamps;
3. renamed into place, and only then deleted from the capture folder.

Starting a recording pauses the mover within a fraction of a second; an
interrupted copy picks up from its `.part` file next time. Recordings and
pictures move (SER, FITS, AVI, PNG, TIFF, JPEG), with any file named after
one of them (its `_quality.txt`, `.replay.csv`). Logs the app keeps adding to
stay, and so does the moon map's own `MoonMap_` folder. A file already in the
archive under the same name but with different contents is reported and left
alone, never overwritten. If the archive folder is on the same drive as the
capture folder the mover stays off and says so.

**What to keep** is yours to choose, with `ArchiveKeep`:

- `ArchiveKeep=all` (the default): every raw frame is kept.
- `ArchiveKeep=best 25` (any number from 1 to 90): each SER is ranked with
  the quick-look stacker's sharpness score, and the archive gets
  `<name>_best25.ser`, the best 25% of frames in recording order with their
  own timestamps, and `<name>_best25_stack.fits`, a 16-bit stack of them,
  unsharpened. The full recording is then deleted. A SER that cannot be
  ranked is kept whole: under 50 frames, under 80% of frames with a planet
  found, or no clear disc in the best frame (a cloud-out). Lunar surface
  runs are usually in that group.

Every action is a line in `RadukCapture-mover-ledger.csv` in the archive
folder (what moved, where, the hash, frames in and kept) and an `[ARCHIVE]`
line in the log. To try it by hand first, `RadukCapture.exe --tool tier_move
<capture folder> <archive folder> --dry-run` says what one pass would do and
touches nothing; without `--dry-run` it does it. `--keep "best 25"` and
`--min-age 0` work there too. It refuses two folders on the same drive.

The read-back may come from Windows' file cache rather than the drive
itself, so it proves what Windows accepted, not that the drive kept it.

## Emulator test switches

The emulator build simulates camera, focuser and mount so the app can be
developed and tested with the telescope packed away. These environment
variables adjust what it simulates. They have no effect on the real
hardware build and are listed here so a test result can be reproduced.

| Variable | Default | Effect |
|----------|---------|--------|
| `RADUK_EMU_JITTER_AS` | 0.5 | Seeing wander amplitude, arcsec |
| `RADUK_EMU_DRIFT_AS` | 0.3 | Mount tracking error, arcsec/sec |
| `RADUK_EMU_ROTATION_DEG` | 0 | Camera angle, to prove the tracker measures its axis transform rather than assuming it |
| `RADUK_EMU_UNALIGNED` | off | Mount reports itself unaligned, reproducing the whole tracking-blocked path |
| `RADUK_EMU_TRUE_FOCUS` | 168000 | Focuser position at which the image is perfectly sharp |
| `RADUK_EMU_BLUR_PX_STEP` | 0.0083 | Blur added per step away from focus |
| `RADUK_EMU_FREEZE_SURFACE` | off | Stops planet rotation, turbulence and moons, so only focus varies |
| `RADUK_EMU_NOISE` | 0 | Per-pixel sensor noise, DN |
| `RADUK_EMU_SEEING_AS` | 0 | Per-frame atmospheric blur, arcsec. Without it every simulated frame is equally sharp, so the seeing score, the capture gate and the stacker's frame selection have nothing to choose between |
| `RADUK_EMU_PEAK_DN` | 0 | Exposes the simulated disc to this peak level. 0 keeps the plain gain/exposure behaviour; ~200 gives a realistically exposed frame with headroom, which is what anything measuring a noise floor needs |
| `RADUK_EMU_TARGET` | *active profile* | Which planet to render. Normally the emulator renders whatever profile is selected and follows every later switch; this pins one for bench work |
| `RADUK_EMU_REMOVE_AFTER_S` | off | Simulates the camera being unplugged after N seconds |
| `RADUK_EMU_EAF_BLE` | off | `1`: the emulated EAF has Bluetooth and a battery. Unplugged by `eaf-drop`, it keeps power and its number, answers over Bluetooth after 3.5 s, and goes back to USB when the drop ends (phase 222.0) |
| `RADUK_EMU_EAF_BATTERY` | 80 with Bluetooth | The emulated EAF's battery, percent (phase 222.0) |
| `RADUK_EMU_DEW` | present | `absent`: no Smart DewHeater stand-in, to see the DEW tab looking for one. Otherwise a stand-in 2x with a dew ring on heater 1 and a camera strap on heater 2, each with its thermistor |

The emulated camera reports the real 3840x2160 sensor but will only **stream
up to 1280x960**. Larger requests are clamped and logged, the way a real
camera reports a mode it cannot deliver — and because every caller reads the
granted size back, the app follows along correctly. So `FULL` and `1920` both
land on 1280x960 in the emulator while `1280` and `640` are exact. Above that
cap the software render plus a 64-slot ring stops delivering frames inside the
capture timeout altogether, which is a dead emulator rather than a slow one.

### Why the focuser starts at 166500

The simulated EAF opens at **166500**, 1500 steps short of the 168000 default
true focus. Both numbers matter, and they are not arbitrary:

- The real rig focuses near **168187**, so the emulator starts in the same
  part of the range. It used to start at 50000, which was nowhere near
  anything real.
- Autofocus searches **±3000 steps** from wherever it starts. From 50000 it
  swept 47000–53000 — about 115,000 steps away from focus — so it could
  never bracket focus from a fresh launch, failed every time, and looked
  broken when it was behaving correctly.
- The 1500-step offset means the emulator opens slightly **soft**. Starting
  exactly at focus would make an autofocus run a no-op that proves nothing.

The focus, noise and seeing switches exist because the simulated planet was
previously rendered perfectly sharp at every focuser position and perfectly
clean in every frame. Nothing that depends on focus or on averaging frames
could be tested at all — an autofocus sweep was fitting a curve to
noise, and a stack of identical clean frames can only ever equal one
frame. Setting `RADUK_EMU_TRUE_FOCUS` gives a focus test a known
correct answer, which is what turns it into a real check.

---

## Numbers that have not met the sky (phase 155.2)

Some of the app's numbers were tuned on the emulator, worked out on paper, or
taken from a datasheet, and have never been checked against a real night.
Examples are the sharpness ceiling, the derived plate scale, the
auto-exposure target band, the 80% seeing bar and the autofocus fade bands.
Each one is marked in the source with a comment, `UNVERIFIED(item N)`, where
N is the item of the clear-night checklist that would confirm or replace it.

The full list, with each value and what would verify it, is
`docs/UNVERIFIED.md`. `tools/unverified_report.py` writes it from those
tags. The build checks that every tag names a real checklist item and that
the list is up to date, so a new untested number cannot slip in unmarked.
When a clear-night item has been run, the value is confirmed or changed and
its tag removed.

---

## Without an internet connection

**Nothing here needs the internet.** Capture, focus, guiding, plate solving
(ASTAP's local catalogues), the planets, Sun and Moon (computed here), the sky
map, the assistant (Ollama on this PC) and the dashboard (this PC or your home
network) all work in airplane mode. A few extras fetch data when they can, and
keep it:

| Extra | From | With no connection |
|---|---|---|
| Jupiter's moon events | JPL Horizons | the cache, three days ahead |
| Near-Earth objects on the map | JPL | none shown |
| Horizons targets (`FOLLOW`) | JPL Horizons | not available |
| Satellite elements | CelesTrak | the cache; positions grow less exact as it ages |
| Mutual events | IMCCE | the cached season, which is complete once fetched |
| The clock check before a mutual event | `TimeServer` (NTP) | the record says the clock was not confirmed |

**Going offline on purpose (phase 151.0).** Put `Offline=1` in rig.ini and the
app never tries the internet: each extra above keeps what it has and says
"offline (rig.ini Offline=1)" instead of reporting a failure. Without the
setting, the app notices by itself: the first time an internet name will not
resolve, it stops trying every internet fetch for ten
minutes, then tries once more, so a dark-site night does not stall on repeated
lookups and a connection that comes back is used again. A server's own trouble
(refusing, busy or broken) is not taken for a lost connection.

Machines on your own network are never treated as internet: Leoben, the
dashboard, Ollama, and a time server given as a LAN name (`elminster`,
`nas.local`) or a private address (`192.168.x.x`, `10.x.x.x`) are always tried.
So a GPS time server on the LAN still confirms the clock at a dark site.

The log says what happened, once per server per spell:
`[NET] skipped celestrak.org: offline (rig.ini Offline=1)`, or
`[NET] ssd.jpl.nasa.gov could not be found (WinHTTP 12007): no network ...`.

**How old each cache is (phase 223.0).** Every screen that shows fetched data
says how old it is, in the same words: "5.2 h old", "3 days old", or "not
fetched yet". Offline, a cache past its usual refresh adds "offline, so not
refreshed", so an old figure is never mistaken for a fresh one, and it is
never called an error.

| Where | What it says |
|---|---|
| Sky map, above the counts | `Fetched:` the satellite elements, NEOs, launches, the Roadster's table and the aircraft, each with its age. Amber when any is stale or missing |
| GOTO > PASSES, under the list | the satellite elements' age |
| Object panel, Jupiter | `FETCHED`: the moon events' age. When the cache no longer reaches now, `MOONS` says how old it is |
| J (Jupiter and mutual events) | each notice ends with the age of the list it came from |
| Weather window | how old the reading is, fresh or kept |

The sky map's line also goes to the log when the map opens and every 30
minutes (`[SKYMAP] Fetched: ...`).

Still to come in phase 151: one action that fetches everything for a trip
before you lose the connection.

---

## Troubleshooting

### No signal / black preview
- Check USB connection to ASI678MC
- Check that camera is not in use by another application (close FireCapture if open)
- Restart RadukCapture

### Mount not responding
The serial port is **auto-detected** at startup: RadukCapture probes every COM
port Windows reports as present and keeps the one that answers the NexStar echo
command. The port a USB-serial cable gets is assigned by Windows and changes
when the cable is plugged into a different USB socket, so it is never assumed.

The startup log line names what happened:
- `Mount:  OK (COM4 responded)` — hand control found on that port
- `Mount:  OK (COM4 owned by CPWI)` — port exists but CPWI holds it
- `Mount:  NOT FOUND (probed: COM3, COM4)` — nothing answered on any present port

If it is NOT FOUND:
- Check the hand control is powered on and the cable is seated at both ends
- Check the USB-serial adapter appears under Device Manager > Ports (COM & LPT)
  with no warning icon — a port listed there but not working needs its driver
- If CPWI is running, disconnect the mount in CPWI first, then RadukCapture
  will take the port
- Use `RELEASE` in the TELESCOPE section to hand the port back to CPWI

To pin a specific port and skip the scan, add it to `rig.ini` next to the
executable:

```ini
[Rig]
MountPort=COM4
```

A pinned port is tried first; if it does not answer, the scan continues anyway,
so a stale entry falls back to auto-detect instead of breaking the connection.

### Small moves seem to do nothing

- **Check the rate is what you think it is.** The rate buttons live only
  in the floating `MOUNT CTRL` panel, and they set the arrow keys too.
  Before v1.2.1 the two did not talk to each other, and the arrow keys
  stayed at 9× whatever the panel showed.
- **Watch the motion plot** at the bottom of `MOUNT CTRL` while pressing.
  A moving trail means the command is reaching the mount and the move is
  simply too small to see in the preview. A flat trail means it is not.
- At `FINE` a quarter-second press is a few arcseconds. That is intended
  — it is for centring a planet, not finding one. Use `9×` to travel.
- If the plot reads `MOUNT` rather than `CAMERA` it is only updating
  twice a second, so a brief nudge shows as one step rather than a smooth
  line. That is the readout being coarse, not the mount being stuck.

### Nothing is being recorded, or almost nothing

Check the **GATE** threshold first. The gate only records frames whose
seeing score beats it, and **the meaning of that number changed in v1.2.2**
- the score is now relative to the best recent frame rather than an
absolute scale. A threshold set before then will not behave as you remember.

Re-pick it against the live readout: watch the seeing number for a minute,
note how low it dips, and set the gate a little above that. Set too high it
records nothing at all, which looks exactly like a broken capture.

### Frames dropping (LOST > 0)
- Reduce USB bandwidth slider in CAMERA section
- Close other USB-intensive applications
- The write buffer is 512 slots — sustained drops mean disk write speed is insufficient

### Mount will not track (TRK stays OFF)
An alt-az mount computes its altitude and azimuth rates from **latitude and
local time**. Without them the calculation is underdetermined and the mount
declines to track, however often it is asked.

RadukCapture sends both on connect. Check the startup console:

```
[NexStarMount] Site  -> ... : accepted
[NexStarMount] Clock -> ... : accepted
```

If those are accepted and `TRK` still reads `OFF`, the mount is **not
aligned**. Tracking is gated behind the hand control's own alignment, and
nothing in this application can substitute for it:

> **Hand control -> Align -> Quick Align.** It needs **no stars** - level the
> tube, point north, confirm. GoTo accuracy will be mediocre; tracking will
> work, which is what matters if you find targets by hand.

RadukCapture notices an unaligned mount at startup and offers help with the
hard part of that instruction. "Point the tube north" is an abstraction in a
dark garden, so it asks one question - *standing where you normally sit, the
scope is to my ...?* - and answers in terms of what is actually around you:

> North is behind you. Point the tube back towards yourself - north is on your
> side of the mount, so the tube should face your desk.

The tube ending up aimed at you is correct and counter-intuitive, which is
why it says so plainly. The answer is saved to rig.ini
(`ObserverBearingDeg`), so you are asked once per rig, not once per session.
Dismiss it permanently with **Don't show again**, or set
`ShowAlignHelper=0`.

Afterwards the console should read `Mount reports ALIGNED - leaving its site
and clock untouched`: the app will not re-push a site to an aligned mount,
because changing time or location can invalidate a Celestron's model.

Note that `TRK` reflects a readback of the mount's actual state. A command the
mount merely acknowledges is not reported as success.

`TRK: UNKNOWN` is a third state, and means the mode could not be read at all
after several tries — a link problem, not a tracking problem. It used to be
reported as `OFF`, which sent at least one session chasing the wrong fault.

### Acquisition refuses to start
`[CENTROID]` runs the whole sequence: find the planet, calibrate, centre, lock.
If it cannot start it says why, in the notification bar and the log. The usual
cause is tracking:

- *"mount is not tracking"* - see above. With the mount undriven the planet
  drifts 15"/s, which is 74 px/s at this plate scale; the centring dwell window
  is 10 px, so it is crossed in 0.14 s and can never be satisfied.
- *"planet too faint to detect (frame peak 3%, needs above 8%)"* - it is in
  frame but under the detection threshold. Raise exposure or gain.
- *"no planet detected in frame"* - nothing bright enough is there at all.
  Go and find it first.

Those two used to read identically, which mattered because they need opposite
responses.

**On a small ROI the sequence widens the frame first.** A profile's ROI (the
Star profile's 640x480, say) is too small to find a target after a GoTo's
pointing error, and too small for calibration's moves of a few hundred pixels:
the target sat at the edge and calibration refused it. So when `[CENTROID]` or
PLANET LOCK starts the sequence on a frame smaller than the sensor, it switches
to the whole sensor, finds, calibrates and centres there, and goes back to the
profile's frame, centred on the target, once it is locked. It also goes back
when the sequence ends any other way (RESET, a failure), and right before any
recording starts, so a wide frame is never recorded. Changing the frame by hand
while it is wide leaves your frame as it is. The log says each switch
(`[ACQUIRE]`), and Browser mode's ROI row reads `WIDE` while it lasts. rig.ini
`AcquireWide=0` turns it off; `AcquireWideMaxW`/`AcquireWideMaxH` cap the wide
frame (0, the default, is the whole sensor).

**The frame never changes during an autofocus sweep.** A sweep compares
sharpness from one frame to the next, so if the lock arrives mid-sweep, the
return to the profile's frame waits until the sweep ends; a sequence started
during a sweep waits to widen the same way. `[RUNS]` pressed while acquisition
is still running waits for it to end (locked, or ended any other way) before
its first sweep or run, and the log says so once (`[AUTORUN] waiting for
acquisition`). If acquisition never ends, the sequence stops after 10 minutes
with *"acquisition did not finish"*.

`[ROI]` is stage 3 of that sequence, not a manual crop tool. To set an ROI by
hand, **drag a box on the preview** instead. The box becomes the ROI two
seconds after you let go, centred on the brightest thing inside it rather than
on the box itself (since 2026-12-12), so a box drawn roughly around a planet
still puts the planet in the middle; a box with nothing bright in it keeps its
own centre. The log says which (`[ROI] box centred on the target`). Because
the analyser and AUTO FOCUS measure the whole frame, the box is also what they
measure. With `[FOLLOW]` on, the box then moves with the planet.

### Observing site wrong or missing
The site is resolved at startup in this order, and the first that answers wins:

1. `SiteLatDeg` / `SiteLonDeg` in rig.ini, if present
2. **Windows Location** - typically accurate to ~100 m, which is far better
   than the 5.6 km needed to land a target in the frame
3. A USB GPS receiver on any serial port (NMEA, passive listen)
4. The site the mount itself already holds
5. A dialog asking for it

If none answers, **no site is sent to the mount**. An unknown site is left
unknown rather than defaulted to 0,0 - which is a real place in the Gulf of
Guinea and would break tracking, the sky map and the ADC model while looking
perfectly configured.

Windows Location needs *Settings > Privacy > Location*, including **"Let
desktop apps access your location"**. If it is refused the log says so and
names the setting.

To pin the site by hand, set both coordinates and `SiteSource=manual` in
rig.ini; an entry marked manual is never replaced by an automatic estimate.

### Autofocus fails / doesn't converge
- **Check the log for `[SHARP] CEILING`.** After a few minutes of imaging the
  app judges its own sharpness scale and says so if it is wrong — a ceiling
  set too low clips the focus curve flat, and autofocus then has no peak to
  find. This is the single most likely reason a sweep returns something far
  from focus. It names the constant to change.
- Ensure EAF is connected (position shows a number, not dashes)
- **Centre the target first.** Sharpness is measured on a 256×256 crop that
  follows the detected planet; with nothing detected it falls back to frame
  centre and reads background noise.
- **Read what it reports.** Since v1.2.0 it tells you which way it failed:
  `focus not bracketed` means true focus is outside the ±3000-step sweep,
  so focus roughly by hand and re-run; `Focus got worse … reverted to
  start` means the fit landed somewhere worse and the focuser has been put
  back, usually for want of contrast.
- A `sharp=0.0%` result was a bug in versions before v1.2.0, not a
  diagnosis — the confirming measurement collected nothing. If you see it
  now, the target really is too faint.
- Check EAF is not at travel limits (safe zone: 10000–490000)
- **It took a nearly focused planet out of focus, to a donut** (3.3.44 fixes the part that let it stay there). Since 3.3.44, autofocus never keeps a result that measures a tenth or more worse than where it began without first going back and comparing the two under the same sky. If the start's half-flux diameter is a tenth better, the focuser returns to the start and says `HFD says the start is sharper` in the log. Before, it only checked when the score had **halved**. On a planet as big as Saturn, that doesn't happen until the image is already turning into a donut, the ring an SCT's secondary mirror makes of a defocused planet. If you see `Focus got worse … reverted to start`, or `the curve was the fade` (3.3.48: a passing cloud or haze while it swept), focus by hand or try again when the sky is steady. The `[AF]` lines show what the sweep saw: send them in, or send the night to Claude.

A move that makes no progress for 5 s is reported as stalled. Long moves are
fine - the sweep's first hop is 3000 steps and is allowed to take as long as
it needs.

### GoTo misses target
- Run `POINT SOLVE → SYNC` to correct mount model at current position
- Ensure StarSense alignment was performed before session
- After each locked target is plate solved, the log says how far off the mount
  was and what the pointing map would have left. Once the map has proved
  itself (the log says "Set PointingMapApply=..."), set that in the rig file and
  GoTos are corrected from it. It stays off until you do.

### The picture looks wrong — grey, red, too bright, monochrome

Before changing any camera setting, check whether a **display mode** is on.
These change only what you see; the recording is unaffected, and nothing in
the camera is broken.

| What you see | Likely mode | Turn it off with |
|--------------|-------------|------------------|
| Greyscale / monochrome | RAW debayer | `[COLOR]` button |
| Everything red | Night vision | `N` |
| Grey, but one colour's detail | Single channel (R/G/B) | `H` until it reads `CH: ALL` |
| Unnaturally bright or smeared | Display FX / stack | `B` until it reads `FX: NORMAL` |
| Briefly very bright and noisy | Framing shot — restores itself after 5s | wait |
| Circles or brackets drawn on it | Reticle | `R` until it turns off |

The AI assistant is given this same list of what is currently on, so asking
it "why does my image look like this" works.

If none of those are on, the cause is exposure, focus, or the sky — not the
display.

### The view has gone narrow / I cropped and cannot get back
Press **`FULL`** on the top bar. `[ROI]` and dragging a box on the preview
both narrow the sensor read-out, and before v1.2.3 nothing widened it again,
so restarting the app was the only way back. It no longer is.

If `FULL` gives you less than 3840x2160, the camera clamped the request and
the app is showing you what it actually got — in the emulator that is always
the case, by design.

### I cannot change the data rate / file size
Two controls, both on the top bar: the resolution buttons and `8b`/`16b`.
A SER file is uncompressed, so the rate is simply width x height x depth x
frame rate — there is no separate bitrate to set. The **USB Bandwidth**
slider in the CAMERA section is a different thing: it limits how hard the
camera pushes the bus, and is what to lower when `LOST` starts climbing.

**A planet in 16-bit** (since 2026-12-12). With a planet profile and 16-bit
chosen, the button reads `16b!`, and the bar says so when it starts and at
each recording start: 8-bit can reach up to about twice the frame rate when
USB is the limit, and halves the file size. The app does not change it for
you. Not yet sky tested (clear-night item 91).

Both the resolution and bit-depth buttons close the current recording, since
a SER file cannot change format part-way through. Set the format first.

### ADC reading seems wrong
- **Plate-solve once and read the log.** The ADC figure scales with the plate
  scale, and `PlateScaleArcsecPx` in `rig.ini` is calculated rather than
  measured. Every successful solve, from any of the solve buttons, logs
  `Plate scale: solved X"/px vs rig.ini Y"/px` with the focal length that
  implies, and flags anything more than 5% out. Put the solved figure in
  `PlateScaleMeasuredArcsecPx` and the ADC figure corrects with it. Use the full sensor at bin 1 for this.
- **Check the filter first.** The `Filter:` line directly under the ADC
  readout says which band the figure was computed over. If that does not match
  the glass actually on the camera, the number is wrong by as much as 4× —
  this is the most likely cause. Fix it in SETUP; see [Filters](#filters).
- ADC uses cached mount altitude — verify mount is tracking and RA/Dec updating in TELESCOPE section
- Ensure mount is polar-aligned (single-arm mount errors compound at low altitude)

### Focal length

The focal length sets the image scale, REFINE's focus zone and the focus
calibration's f-ratio, and is written in every run's record, the FITS header
and the AstroBin export. Since 2026-12-14 it is set once for each imaging
train and then left alone, so nothing moves under you mid-session.

- **The train** is the telescope, the adapter and other optics
  (`TrainOptics`), the camera and its pixel size, the reducer or Barlow
  (`FocalReducer`) and whether an ADC is fitted. Change any of them and the
  focal length is set again for the new train.
- **Until it is set**, the nominal figure is used: `FocalLengthMm` x
  `FocalReducer`, 2032 mm for the 8SE.
- **How it is set.** At start-up, if nothing is set for this train, the app
  finds the newest earlier night's Jupiter recordings made with it (up to
  three, spread through the night), measures the planet's width on the
  sharpest frames of each SER, and compares it with Jupiter's size that
  night from the ephemeris. The measured figure is used only when it rules
  the nominal one out (more than two of its uncertainties away). Otherwise
  nominal is kept, and the line in SETUP says what was measured and why it
  was not used. The log's `[FOCAL]` lines give each recording's figure.
- **Where to see it.** SETUP shows the focal length in use, its uncertainty,
  where it came from and how far it is from nominal; it says CHECK IT when
  that is more than 3%. Every run's observation record carries
  `focal_length_mm` and `focal_source`.
- **To fix it**, type your own figure in SETUP (it wins over everything), or
  press **Measure again**.

Not yet sky tested (clear-night item 107). The Dec 12 recordings measured
2,086 ± 62 mm, which does not rule out 2,032 mm, so nominal is kept.

---

## Every control, in one line

Hover over a control and its line from here appears as a tooltip; press
**F1** while it shows and this Help opens at the section named after
"More:". The tooltips are compiled from this list (phase 181), so what you
read here is exactly what the app says. `rig.ini` `[Rig] Tooltips=0`
turns them off. Windows are added one at a time: MOUNT CONTROL, the rail,
the toolbar and the control panel, then GoTo, TOOLS, REPORT, Help, the
assistant and the dialogs, then the sky map and the status bar, which
are drawn rather than made of controls.

### MOUNT CONTROL

- `mount.radec` **RA / Dec**: where the mount says it points, read every half second. Dashes mean no mount is connected. More: Mount Controller (Floating Panel)
- `mount.trk` **TRK**: who is tracking. ALT/AZ is the hand control, APP (lock) is PLANET LOCK driving the axes, OFF is nothing, and ? means not confirmed yet. More: Mount Controller (Floating Panel)
- `mount.point` **ALT / AZ**: where the scope points from north and level, counted by the motors since Quick Align, with the azimuth turns since home. (HC) means the hand control's own reading stands in, until the first slew or when the mount gives no motor counts. More: Mount Controller (Floating Panel)
- `mount.drift` **Drift**: HC is how far the hand control's position has moved from the motor counts (a sync, or a lost alignment); sky is how far the pointing has moved on the sky since the first PLANET LOCK after home, which the motors cannot see (a slipping clutch, a knock). Amber past its warning line. More: Mount Controller (Floating Panel)
- `mount.model` **Model**: the pointing model. Every ALIGN, plate solve and centred PLANET LOCK adds a point (where the target really is against where the hand control says it points), so ALIGN on Saturn, then on Uranus, corrects GoTos across the sky with no bright star in view. Shows the points, the terms fitted (2 is zero points only; 4 and 6 need points spread across the sky) and the fit's rms in arcminutes. Amber `old, unchecked`: points from an earlier night, not applied until the next ALIGN agrees with them. `off`: rig.ini AltAzModel=0, so ALIGN syncs the hand control and each sync replaces the last. Every point is kept in telemetry.db (align_point). Ctrl+Shift+X twice clears the model. More: Mount Controller (Floating Panel)
- `mount.sky` **The lamp**: how good the sky is where the scope points, from the target's altitude and the air it looks through. It reads PRIME, GOOD, MARGINAL, POOR or TOO LOW. More: Mount Controller (Floating Panel)
- `mount.sky_advice` **The advice line**: how long until the target's best window, or how much of it is left. More: Mount Controller (Floating Panel)
- `mount.rate9` **9x**: the fastest slew rate, for big moves. Also sets the speed of the arrow keys. More: Mount Controller (Floating Panel)
- `mount.rate_fast` **FAST**: a quick slew rate, for crossing the frame. Also sets the arrow keys' speed. More: Mount Controller (Floating Panel)
- `mount.rate_med` **MED**: a middle slew rate, for centring. Also sets the arrow keys' speed. More: Mount Controller (Floating Panel)
- `mount.rate_fine` **FINE**: the slowest rate, a few arcseconds a press, for final centring. Also sets the arrow keys' speed. More: Mount Controller (Floating Panel)
- `mount.jog` **N / S / E / W**: hold to slew that way at the chosen rate; let go to stop. The arrow keys do the same. More: Mount Controller (Floating Panel)
- `mount.stop` **STOP**: halts all movement at once, and ends a LOCATE search. The Space key does the same. More: Mount Controller (Floating Panel)
- `mount.align` **ALIGN**: with an object centred, syncs the mount to it and switches tracking on. Pick the object from the list; planets come first, Uranus and Neptune included. More: Mount Controller (Floating Panel)
- `mount.locate` **LOCATE**: finds the target when it is not in the frame, then starts PLANET LOCK on it. After the planet has left the frame under PLANET LOCK it chases it: it works out from the last frames where it went and searches there first. Otherwise it searches in rings round where the last GoTo's target really is, going back to the start after every look. A planet found off the middle is centred first. Press again to stop: it goes back to the start. More: LOCATE and CHASE (208.0)
- `mount.park` **PARK**: slews to the park position set in rig.ini as SkyParkAltAz and turns tracking off. With no position set it refuses and says so. More: Mount Controller (Floating Panel)
- `mount.home` **HOME**: turns the mount back to where Quick Align left it, unwinding the cables the way it came. Press again to stop. More: Mount Controller (Floating Panel)
- `mount.set_home` **SET HOME**: makes where the mount points now its home, for when the tube is level and pointing north but HOME stopped elsewhere. More: Mount Controller (Floating Panel)
- `mount.motion` **Motion plot**: where the scope actually moved over the last ten seconds, and how fast. CAMERA uses the planet in the image; MOUNT means the planet is out of the frame. More: Motion plot (v1.2.1)

### RAIL AND TOOLBAR

- `tb.map` **MAP**: shows or hides the sky map. Key M. More: Toolbar (top strip)
- `tb.goto` **GOTO**: opens the GoTo panel, to pick a target and slew to it. Key G. More: GoTo Panel (`G` key)
- `tb.moon` **MOON**: opens the Moon map, by quadrant and section, with what you have covered on past nights. More: Toolbar (top strip)
- `tb.runs` **RUNS**: a sequence of runs: focus, record and a gap, repeated, each stopping at the derotation window. Press again to stop. More: Toolbar (top strip)
- `tb.stack` **STACK**: stacks the last finished recording in AutoStakkert. Key K. More: Stacking a finished capture
- `tb.stats` **STATS**: every session at once, on one page in the browser. More: Toolbar (top strip)
- `tb.dash` **BRWSR**: opens Browser mode (once called Dash; BROWSER is too wide for the rail), already signed in. More: Browser mode (remote monitoring)
- `tb.ai` **AI**: shows or hides the AI assistant. More: Advice from the AI (`W`)
- `tb.hw` **HW**: connects or disconnects all the hardware without restarting the app. More: Connecting hardware without restarting
- `tb.tools` **TOOLS**: runs the analysis and conversion tools inside the app, such as FITS to SER and the SER drop audit. More: Toolbar (top strip)
- `tb.db` **DB**: opens Databases, drawn: a size gauge against the warning, a bar per database, a backup card with the time since the last backup, backups to a drive or a share, auto backup (off by default) and the size warning. More: Databases (DB on the rail)
- `tb.prefs` **PREFS**: opens Settings, where you choose Fahrenheit or Celsius for every temperature in the app, the recording safety stop, and the frame after a slew to a planet. More: Settings (PREFS on the rail)
- `tb.report` **REPORT**: describe a problem or mark what worked tonight; it is saved to GitHub for Claude to read later. Ctrl+Shift+R. More: Reporting a problem to Claude (REPORT, `Ctrl+Shift+R`, 3.3.49)
- `tb.help` **HELP**: shows or hides this Help. Key ?. F1 over a tooltip opens it at that control's section. More: Toolbar (top strip)
- `tb.exit` **EXIT**: closes the app safely; asks first if a recording is running. More: Toolbar (top strip)
- `tb.color` **COLOR**: switches the preview between colour and the raw greyscale sensor data, which is handy for judging focus. More: Toolbar (top strip)
- `tb.reticle` **RETICLE**: shows or hides the crosshair on the preview; lit, it names the shape. Key R. More: Reticle (`R` key, or the `[+]` toolbar button)
- `tb.clip` **CLIP**: flashes saturated pixels red on the preview. Key C. More: Clipping Warning (`C` key)
- `tb.ghost` **GHOST**: the ghost display effect, a short stack of recent frames on the preview. More: Toolbar (top strip)
- `tb.res_full` **FULL**: the whole sensor, 3840x2160: the widest field, and the way back from any crop. Closes a running recording. More: Getting the field back (capture format)
- `tb.res_1920` **1920**: a 1920x1080 frame. Closes a running recording. More: Getting the field back (capture format)
- `tb.res_1280` **1280**: a 1280x960 frame, what ROI crops to. Closes a running recording. More: Getting the field back (capture format)
- `tb.res_640` **640**: a 640x480 frame, for high frame rates. Closes a running recording. More: Getting the field back (capture format)
- `tb.res_480` **480**: a 480x360 centre crop, the tightest, still roomy enough for Jupiter. Closes a running recording. More: Getting the field back (capture format)
- `tb.bit8` **8b**: 8-bit capture, half the data. The normal choice for planets. More: Getting the field back (capture format)
- `tb.bit16` **16b**: 16-bit capture, more headroom, twice the data rate. Reads 16b! on a planet. More: Getting the field back (capture format)
- `tb.frame` **FRAME**: a framing shot, a boosted few-second preview to find a faint target. Shift+S. More: Framing shot (`Shift+S`, or the `[FRAME]` button)
- `tb.centroid` **CENTROID**: acquire the planet: find it, calibrate, centre and lock. Press again to cancel. More: Toolbar (top strip)
- `tb.lock` **LOCK**: forces the calibration step by hand. More: Toolbar (top strip)
- `tb.roi` **ROI**: crops the sensor around a locked planet, for a faster frame. More: Toolbar (top strip)
- `tb.follow` **FOLLOW**: moves the crop on the sensor to hold the target, with PLANET LOCK off or locked. Press again for AUTO (the window takes over high in the sky), WIN (the mount gets no corrections), then off. More: Toolbar (top strip)
- `tb.derot` **DEROT**: what happens at the derotation window, the time before rotation blurs detail: WARN warns, STOP ends the recording. More: Toolbar (top strip)

### CONTROL PANEL

- `panel.tab_camera` **CAMERA tab**: the image display, camera settings and capture format. More: Control Panel Sections
- `panel.tab_focus` **FOCUS tab**: the focuser, autofocus and the dispersion readout. More: Control Panel Sections
- `panel.tab_mount` **MOUNT tab**: the mount's position, PLANET LOCK, GoTo and the rig checks. More: Control Panel Sections
- `panel.tab_output` **OUTPUT tab**: the target profile, file names, limits and RECORD. More: Control Panel Sections
- `panel.tab_dew` **DEW tab**: the Smart DewHeater Controller 2x: the dew ring against the dew point, each heater's mode and power, the 12 V output. More: DEW HEATER
- `panel.cal_dark` **DARK**: builds a dark master from frames taken with the scope capped. More: Dark and flat frames
- `panel.cal_flat` **FLAT**: builds a flat master from frames of an even light source. More: Dark and flat frames
- `panel.cal_clear` **CLEAR**: stops applying the dark and flat masters. More: Dark and flat frames
- `panel.black` **Black**: the display's black point. Display only; recordings are untouched. More: Display stretch
- `panel.white` **White**: the display's white point. Display only; recordings are untouched. More: Display stretch
- `panel.zoom` **ZOOM**: fit the preview to the window, or show it at full size. More: IMAGE
- `panel.fullscreen` **FULLSCR**: the preview full screen. More: IMAGE
- `panel.rgb_align` **RGB ALIGN**: moves blue and red back onto green by the dispersion worked out from the altitude. Display only. Key V. More: IMAGE
- `panel.rgb_manual` **Manual**: fine-tunes RGB ALIGN by up to 20 px either way; the middle is no offset. More: IMAGE
- `panel.fx` **FX**: cycles the display effects. Key B. More: Display FX (`B` key)
- `panel.night` **NIGHT**: night vision, everything in red to keep your eyes dark-adapted. Key N. More: Night vision (`N`)
- `panel.channel` **CH**: shows one colour channel as greyscale: all, red, green or blue. Display only. Key H. More: IMAGE
- `panel.gain` **Gain**: the camera's gain. Above 182 it switches to high-conversion-gain mode. Type a value in the box and press Enter. More: CAMERA
- `panel.exposure` **Exposure**: the exposure time. Short exposures freeze the seeing; type a value in the box and press Enter. More: CAMERA
- `panel.gamma` **Gamma**: the camera's gamma, 50 is neutral. Shows n/a if the camera has none. More: CAMERA
- `panel.usb` **USB**: how hard the camera pushes the USB bus, 40 to 100%. Lower it if frames drop. More: CAMERA
- `panel.dew` **Dew heater**: the dew point, the air and each ring on one strip (green keeps the glass dry), each heater's mode, watts and power, the supply, and the one thing to do. More: DEW HEATER
- `panel.dew_off` **OFF**: this heater to zero (sent as MANUAL 0: AUTO at its lowest still heats). More: DEW HEATER
- `panel.dew_manual` **MANUAL**: this heater at the POWER slider's fixed power. More: DEW HEATER
- `panel.dew_auto` **AUTO**: the controller holds the ring above the dew point by itself, at the AUTO LEVEL. Use it with a ring and its thermistor. More: DEW HEATER
- `panel.dew_power` **POWER**: this heater's fixed power, sent when you let go; puts it in MANUAL. More: DEW HEATER
- `panel.dew_auto_level` **AUTO LEVEL**: how hard AUTO works, 1 gentle to 10 strongest, sent when you let go; puts it in AUTO. More: DEW HEATER
- `panel.dew_12v` **12 V OUTPUT**: switches the controller's 12 V jack on or off. More: DEW HEATER
- `panel.usb_telemetry` **USB telemetry**: every USB device drawn on its controller, its speed and the hubs it is behind, the camera's stream against its link, and one line of advice that names only a fix this PC can carry out. Flags are stand-ins: software cannot measure noise. More: USB TELEMETRY
- `panel.wb_red` **WB R**: white balance, the red channel. More: CAMERA
- `panel.wb_blue` **WB B**: white balance, the blue channel. More: CAMERA
- `panel.ae` **AE**: auto-exposure. OFF is manual, ADV suggests settings, AUTO sets gain and exposure from the planet's highlights. More: CAMERA
- `panel.focus_step` **Step row**: moves the focuser by the steps shown. Minus is in, plus is out; every move ends travelling out. More: FOCUSER
- `panel.focus_stop` **STOP**: stops the focuser. More: FOCUSER
- `panel.focus_target` **MOVE TO**: a focuser position to go to. Press GO TO to send it. More: FOCUSER
- `panel.focus_goto` **GO TO**: moves the focuser to the position typed beside it. More: FOCUSER
- `panel.autofocus` **AUTO FOCUS**: the built-in autofocus. In REFINE mode (the default) a press fine-tunes focus at your own exposure and gain (one zone each side, at most a zone's correction). In sweep mode, on a planet, the Moon or a star it sets the target's standard exposure first; otherwise it turns AE to AUTO and waits for it to settle. Then it focuses. Press again to stop. Shift+click: focus from far out, for a planet the focuser is a long way from (it walks on the disc's size, then refines). More: Autofocus Routine
- `panel.mount_ctrl` **MOUNT CTRL**: opens the floating MOUNT CONTROL window. More: TELESCOPE
- `panel.cables` **CABLES OK**: press after dressing the cables; the cord-wrap count starts again from here. More: Cord wrap
- `panel.rig_setup` **SETUP**: the rig setup view: where you stand, the keep-out sector, the wrap limit and the filter. More: TELESCOPE
- `panel.ready` **READY**: opens the readiness check again. More: Before you start (readiness check)
- `panel.planet_lock` **PLANET LOCK**: the app drives the mount's axes itself to hold the planet centred. More: TELESCOPE
- `panel.goto_target` **TGT**: a target name, such as Jupiter, or coordinates, for GOTO. More: TELESCOPE
- `panel.goto` **GOTO**: slews to the target typed beside it. More: TELESCOPE
- `panel.solve_sync` **POINT SOLVE, SYNC**: takes one long frame on the full sensor, puts your settings back, plate-solves it with ASTAP, syncs the mount and adds a point to the pointing model. More: TELESCOPE
- `panel.profile` **Target**: the profile for the target. Picking an object on the sky map or in GoTo loads its profile. More: Profiles
- `panel.profile_load` **LOAD**: loads the chosen profile into the boxes. More: Profiles
- `panel.profile_save` **SAVE**: saves the current settings into the chosen profile. More: Profiles
- `panel.profile_edit` **EDIT**: opens the profile editor. More: Profiles
- `panel.prefix` **Prefix**: the start of each recording's file name. More: CAPTURE
- `panel.browse` **...**: choose the folder recordings are saved in. More: CAPTURE
- `panel.frame_type` **Type**: Light, Dark, Flat or Bias; it goes into the file name. More: CAPTURE
- `panel.format` **Format**: SER, which AutoStakkert stacks, FITS, or AVI (8-bit only). More: CAPTURE
- `panel.output_dir` **Output folder**: where recordings are saved. More: CAPTURE
- `panel.play` **PLAY**: opens a SER recording in the PLAY window, with a quality trace, to look through it before stacking. More: CAPTURE
- `panel.runs_count` **RUNS**: how many runs RUN records. Each run is as long as the Frames or Sec limit above. More: CAPTURE
- `panel.runs_go` **RUN**: records the runs, one after another, on what is in the frame now with the focus and exposure it has. No GoTo or lock needed. Press again to stop. More: CAPTURE
- `panel.to_ser` **TO SER**: converts FITS recordings to SER. Press again to stop. More: CAPTURE
- `panel.tiff_mode` **Data**: what TAKE TIFF writes, RAW (the frame as sent) or RGB (debayered). More: STILL IMAGE (TIFF)
- `panel.take_tiff` **TAKE TIFF**: saves the next frame as a TIFF picture. Greyed out while a video records. More: STILL IMAGE (TIFF)
- `panel.storage` **STORAGE**: the capture drive's free space as a bar with the CAPTURE plan laid on it (green fits, amber leaves under 100 GB, red does not fit), the recording time left at the current stream, the memory buffer against its safety stop, and the other drives. More: STORAGE
- `panel.limit_frames` **Frames**: stop the recording after a number of frames, set in the box. More: CAPTURE
- `panel.limit_time` **Sec**: stop the recording after a number of seconds, set in the box. More: CAPTURE
- `panel.gate_threshold` **MIN SEEING**: the seeing score a frame needs to be recorded, when GATE is on. More: CAPTURE
- `panel.gate` **GATE**: records only frames whose seeing score reaches MIN SEEING. More: CAPTURE
- `panel.record` **RECORD**: starts a recording; press again to stop. P pauses and resumes. More: Recording Workflow

### GOTO

- `goto.tabs` **Tabs**: GoTo for a single target, Tonight for a night plan of planets and stars, Passes for satellites, Transits for satellites crossing the Moon, Sun and planets. More: GoTo Panel (`G` key)
- `goto.search` **Search**: type part of a name to narrow the object list. More: GoTo Panel (`G` key)
- `goto.objects` **Object list**: Messier objects and planets, highest first; greyed ones are below the horizon. Pick one, then GOTO SELECTED. More: GoTo Panel (`G` key)
- `goto.goto` **GOTO SELECTED**: slews to the object picked in the list. More: GoTo Panel (`G` key)
- `goto.moon_map` **MOON MAP**: opens the Moon map. Key Y. More: GoTo Panel (`G` key)
- `goto.runs_rule` **RUNS rule**: how a GOTO + RUNS session ends: after N runs, after a number of minutes, at a clock time, or when the sky window falls to the level chosen beside it. A run in progress always finishes. More: GoTo Panel (`G` key)
- `goto.runs_value` **RUNS value**: the number of runs, the minutes, or the end time as HH:MM (tomorrow if already past), for the rule beside it. Not used by "until window". More: GoTo Panel (`G` key)
- `goto.runs_window` **Stop window**: for "until window": the session ends when the target's sky window (the MOUNT CONTROL lamp) falls to MARGINAL, POOR or TOO LOW. More: GoTo Panel (`G` key)
- `goto.runs_seeing` **Or poor seeing**: also end the session when the measured seeing stays poor for a while, whatever the rule. More: GoTo Panel (`G` key)
- `goto.goto_runs` **GOTO + RUNS**: slews to the selected object, loads its profile, runs PLANET LOCK's full acquisition, then a RUNS sequence bounded by the rule on the row above. More: GoTo Panel (`G` key)
- `goto.coords` **RA / Dec**: coordinates to slew to with GOTO COORDS. More: GoTo Panel (`G` key)
- `goto.goto_coords` **GOTO COORDS**: slews to the RA and Dec typed above. More: GoTo Panel (`G` key)
- `goto.solve` **SOLVE FRAME**: plate-solves the current frame with ASTAP to find where the scope really points. More: GoTo Panel (`G` key)
- `goto.sync` **SYNC MOUNT**: tells the mount where the last solve says it points. With the pointing model on, the solve is added as a model point instead. More: GoTo Panel (`G` key)
- `goto.pushto` **PUSH-TO**: repeats a plate solve and says which way to push the scope to reach the target. More: GoTo Panel (`G` key)
- `goto.stop` **STOP SLEW**: stops any slew at once. More: GoTo Panel (`G` key)
- `goto.tonight` **Tonight list**: objects by imaging time left tonight. Tick planets and stars for PLAN TONIGHT. More: GoTo Panel (`G` key)
- `goto.night_plan` **PLAN TONIGHT**: gives each ticked target one visit while it is high (GOOD or PRIME), with time to slew, lock and focus. More: GoTo Panel (`G` key)
- `goto.night_run` **RUN TONIGHT**: runs the plan: GoTo, PLANET LOCK, then RUNS for each visit in turn. Press again to stop. More: GoTo Panel (`G` key)
- `goto.night_pause` **PAUSE**: stops the plan's clock only; the runs and the mount carry on. CONTINUE plans again from now. More: GoTo Panel (`G` key)
- `goto.night_length` **Visit length**: how long each visit's runs go on, in minutes (90) or hours (2h), or ALL for each target's whole GOOD and PRIME window. No cap. PLAN TONIGHT uses it and keeps it. More: GoTo Panel (`G` key)
- `goto.plan` **The plan**: when each target slews, when its runs start and end, and why any target was left out. Pick a visit to change it with SET or REMOVE. More: GoTo Panel (`G` key)
- `goto.plan_edit` **Runs for**: for the visit picked in the plan: minutes from its first run (90, 2h), an end time (23:30), or ALL to run until the next visit. More: GoTo Panel (`G` key)
- `goto.plan_set` **SET**: the picked visit's runs go on that long, inside its window or not. Refused only if it would run into the next visit's slew or a ticked pass. More: GoTo Panel (`G` key)
- `goto.plan_remove` **REMOVE**: takes the picked visit out of the plan, which frees its time for the visit before it. More: GoTo Panel (`G` key)
- `goto.jpl_target` **JPL target**: an asteroid number with a semicolon (99942;), a comet or a spacecraft ID, for FOLLOW. More: GoTo Panel (`G` key)
- `goto.follow` **FOLLOW**: fetches positions from JPL Horizons and flies the target as it would a satellite pass. More: GoTo Panel (`G` key)
- `goto.motion` **TRACK WHAT IS IN FRAME**: follows whatever is in the frame from the image alone, for things with no prediction. Not yet tried on a real mount. More: GoTo Panel (`G` key)
- `goto.passes` **Passes list**: satellite passes over the next 24 hours from your site. Tick the ones to fly. More: GoTo Panel (`G` key)
- `goto.pass_update` **UPDATE ELEMENTS**: fetches fresh satellite orbits from CelesTrak. More: GoTo Panel (`G` key)
- `goto.pass_track` **TRACK SELECTED PASS**: slews to where the pass begins, waits, then follows the satellite and records. More: GoTo Panel (`G` key)
- `goto.pass_plan` **PLAN THE NIGHT**: ticks the best set of passes from now that the mount can reach in time. More: GoTo Panel (`G` key)
- `goto.pass_run` **RUN THE PLAN**: flies the ticked passes in turn; a missed pass is skipped. More: GoTo Panel (`G` key)
- `goto.transits` **Transits list**: satellites crossing the Moon, Sun and planets from your site, with the drive to the centre of each band. More: GoTo Panel (`G` key)
- `goto.transit_find` **FIND TRANSITS**: searches the cached elements again for the next few days. More: GoTo Panel (`G` key)
- `goto.transit_arm` **ARM SELECTED TRANSIT**: a minute before, points at the body; locks exposure, then saves the retro clip after. Again disarms. More: GoTo Panel (`G` key)
- `goto.transit_map` **OPEN THE LINE ON A MAP**: opens the centre of the selected transit's band on OpenStreetMap. More: GoTo Panel (`G` key)

### TOOLS

- `tools.tool` **Tool**: which tool to run: FITS to SER, the SER drop audit, the Moon light curve and others. More: Toolbar (top strip)
- `tools.file` **File**: the file the tool works on. More: Toolbar (top strip)
- `tools.browse` **Browse**: choose the file. More: Toolbar (top strip)
- `tools.options` **Options**: extra settings for the tool, as shown in the hint above. More: Toolbar (top strip)
- `tools.run` **RUN**: runs the tool inside the app; its output appears below. More: Toolbar (top strip)
- `tools.output` **Output**: what the tool printed. More: Toolbar (top strip)
- `tools.collimate` **COLLIMATE...**: coaches the three collimation screws with a defocused star: it defocuses, measures the shadow in the doughnut, learns each screw from an eighth of a turn, then says which to turn until the shadow is within 0.05 of the radius. More: Collimating the scope (TOOLS, COLLIMATE)
- `tools.rigmodel` **RIG MODEL...**: what telemetry.db says about this scope: tracking error by altitude and side of the meridian, error against azimuth rate, focus per degree, the focuser probe's temperature trend and GoTo misses, each with how many nights it rests on. Read-only: nothing acts on it yet. More: The rig model (TOOLS, RIG MODEL)
- `tools.deletesers` **DELETE SERS...**: lists the SERs on this PC whose data is kept (record, hash, scores, best-frames clip, stack, golden check) and deletes them to the Recycle Bin, only after you confirm. More: Deleting SERs safely (TOOLS, DELETE SERS)
- `tools.selftest` **SKY SELF-TEST**: tests one feature, every feature in about an hour, or all night under the sky, and records what passed and failed. If the horizon, slew bounds or park are not set, it says what to do, and LIMITS and PARK HERE set them. More: The sky self-test (TOOLS, 3.3.147)

### SETTINGS

- `settings.fahrenheit` **Fahrenheit (°F)**: shows every temperature in the app in Fahrenheit (the default). More: Settings (PREFS on the rail)
- `settings.celsius` **Celsius (°C)**: shows every temperature in the app in Celsius. Recorded data stays in Celsius either way. More: Settings (PREFS on the rail)
- `settings.cachestop_down` **− 5%**: lowers the recording safety stop by 5% (not below 50%): a recording stops and writes out its memory cache when the cache is this full. More: Settings (PREFS on the rail)
- `settings.cachestop_up` **+ 5%**: raises the recording safety stop by 5% (up to 100%, the whole cache). 95% is the default. More: Settings (PREFS on the rail)
- `settings.slew_full` **Full**: a GoTo to a planet opens the whole sensor, so a GoTo that misses still has the planet in view; the profile's frame comes back on the planet once PLANET LOCK locks. The default. More: Settings (PREFS on the rail)
- `settings.slew_profile_roi` **Profile ROI**: a GoTo to a planet sets the planet profile's frame straight away, as before phase 217. More: Settings (PREFS on the rail)

### REPORT

- `report.text` **What happened**: say what you did, what you saw, and what you expected. More: Reporting a problem to Claude (REPORT, `Ctrl+Shift+R`, 3.3.49)
- `report.shots` **Screenshots**: adds pictures of the app's windows to the report. More: Reporting a problem to Claude (REPORT, `Ctrl+Shift+R`, 3.3.49)
- `report.checklist` **Checklist**: features not yet proven under the sky. Click a row to mark it: works in part, works in full, broken. More: Reporting a problem to Claude (REPORT, `Ctrl+Shift+R`, 3.3.49)
- `report.send` **SEND**: saves the report and pushes it to GitHub, to read later. More: Reporting a problem to Claude (REPORT, `Ctrl+Shift+R`, 3.3.49)
- `report.cancel` **CANCEL**: closes without sending. More: Reporting a problem to Claude (REPORT, `Ctrl+Shift+R`, 3.3.49)

### HELP AND THE ASSISTANT

- `help.filter` **Filter**: type a word to show only the Help's sections that contain it. More: Every control, in one line
- `help.clear` **Clear**: shows the whole Help again. More: Every control, in one line
- `ai.history` **Conversation**: what you asked and what the assistant answered. More: Advice from the AI (`W`)
- `ai.input` **Ask**: type a question about the session, the sky or the app, then press Enter. More: Advice from the AI (`W`)
- `ai.send` **Send**: sends the question. More: Advice from the AI (`W`)
- `ai.clear` **Clear**: starts a new conversation. More: Advice from the AI (`W`)

### DIALOGS

- `ready.list` **Checks**: what the app checked about the rig, each with its result. More: Before you start (readiness check)
- `ready.tick` **Tick**: something only you can confirm, such as the dust cap off or the cables dressed. Tick it once done. More: Before you start (readiness check)
- `ready.adc` **ADC fitted**: tick if an ADC is in the imaging train. It turns on the ADC arrow, the FOCUSER readout and the alignment window, and is remembered. More: Before you start (readiness check)
- `ready.explain` **Explain this**: opens the Help at the first failing check. More: Before you start (readiness check)
- `ready.recheck` **Re-check now**: asks the hand control afresh whether it is aligned, pulsing green until it answers. More: Before you start (readiness check)
- `ready.continue` **Continue**: closes the check and carries on. More: Before you start (readiness check)
- `rig.observer` **Observer bearing**: the direction from the mount to where you stand, in degrees true. The align helper uses it. More: Keep-out sector
- `rig.keepout` **Keep-out sector**: a range of azimuth the scope must not point into, clockwise from start to end. Equal values mean none. More: Keep-out sector
- `rig.wrap` **Wrap limit**: how far the azimuth may turn in total before the cord-wrap warning. More: Cord wrap
- `rig.filter` **Filter**: the filter on the camera. The dispersion figures assume it. More: Filters
- `rig.focal` **Your own focal length**: a focal length in mm that wins over the measured and the nominal one. Blank lets the app set it. More: Focal length
- `rig.optics` **Adapter and other optics**: what sits between the telescope and the camera besides a reducer, Barlow or ADC. Changing it sets the focal length again. More: Focal length
- `rig.remeasure` **Measure again**: sets the focal length again from the newest Jupiter session with this train, after Save. More: Focal length
- `rig.save` **Save**: writes these settings to rig.ini. More: TELESCOPE
- `rig.cancel` **Cancel**: closes without saving. More: TELESCOPE
- `site.lat` **Latitude**: your site's latitude in degrees, north positive. More: Observing site wrong or missing
- `site.lon` **Longitude**: your site's longitude in degrees, east positive. More: Observing site wrong or missing
- `site.elev` **Elevation**: metres above sea level. It sets the air pressure used for dispersion. More: Observing site wrong or missing
- `site.save` **Save to rig.ini**: keeps this site. A site entered by hand is never overwritten by an automatic one. More: Observing site wrong or missing
- `site.skip` **Skip**: carries on without saving a site. More: Observing site wrong or missing
- `align.direction` **Direction**: where the scope is, seen from where you normally sit. The steps below are then given in your own left and right. More: 3. Teach the mount where it is pointing
- `align.done` **Got it**: closes the helper. More: 3. Teach the mount where it is pointing
- `align.never` **Don't show again**: stops the helper appearing. rig.ini ShowAlignHelper=1 brings it back. More: 3. Teach the mount where it is pointing
- `objinfo.text` **Object details**: what the object is, where it is now, and when it is best placed. More: GoTo Panel (`G` key)
- `objinfo.goto` **GoTo Object**: loads the object's profile and slews to it. More: GoTo Panel (`G` key)
- `objinfo.close` **Close**: closes this panel. More: GoTo Panel (`G` key)

### SKY MAP

- `sky.map` **The sky map**: the sky from your site now. Scroll to zoom: on the object you last picked, or else on the mouse. Drag to pan, right-click empty sky to reset the view. Click an object to GoTo it, right-click it for its details. More: Putting the Sky Map on its own screen (v1.2.4)
- `sky.planet` **A planet**: click for a GoTo, after a confirmation; right-click for its details. More: Putting the Sky Map on its own screen (v1.2.4)
- `sky.moon` **The Moon**: click for a GoTo, after a confirmation; right-click for its details. Key Y opens the Moon map. More: Putting the Sky Map on its own screen (v1.2.4)
- `sky.sun` **The Sun**: shown so you know where it is. Never point the telescope at it without a proper solar filter. More: Read this first — safety
- `sky.star` **A star**: a bright star, useful for ALIGN and for plate-solving. Click for a GoTo; right-click for its details. More: Putting the Sky Map on its own screen (v1.2.4)
- `sky.deep_sky` **A deep-sky object**: a Messier or NGC object. Click for a GoTo; right-click for its details. More: Putting the Sky Map on its own screen (v1.2.4)
- `sky.satellite` **A satellite**, sunlit. Click to follow its next pass. More: GoTo Panel (`G` key)
- `sky.jpl` **A JPL target**, such as an asteroid or a comet. Click to follow it. More: GoTo Panel (`G` key)
- `sky.mount` **Where the telescope points**: the green crosshair, corrected by the pointing model, and the camera's field around it. More: GoTo Panel (`G` key)
- `sky.model_point` **A pointing-model point**: a small amber cross where an ALIGN, solve or lock taught the model. Shown with Ctrl+M. Only points left more than twice the rms off after the fit are labelled; hover over one for its error, source and age. More: GoTo Panel (`G` key)

### STATUS BAR

- `status.mode` **LIVE / EMU**: LIVE is the real hardware; EMU is the emulator. More: Emulator test switches
- `status.solar` **SOLAR SESSION**: the Sun guard is off, because a solar session was started at the GoTo panel with a full-aperture filter fitted. It ends at sunset, or now with Ctrl+Shift+S. More: GoTo Panel (`G` key)
- `status.fps` **FPS**: frames a second arriving from the camera. More: STATUS
- `status.drops` **DROPS**: frames lost because the disk or the buffer could not keep up. It should stay at 0 while recording. More: Frames dropping (LOST > 0)
- `status.format` **Format**: the frame size and bit depth being captured. More: Getting the field back (capture format)
- `status.mount` **Mount**: where the mount says it points, and whether it is tracking. More: TELESCOPE
- `status.flights` **FLIGHTS**: live aircraft near the site, asked for directly from this PC (adsb.fi, or a local receiver). Green with the number in the air while the feed answers; red, **DOWN**, when it does not, and the log says why. **OFF** when `FlightSource=off`. Nothing else waits on it. More: Flights overhead
- `status.focuser` **EAF**: the focuser's position in steps, and MOVING while it moves. More: FOCUSER
- `status.eafbattery` **EAF BAT / EAF BT**: the EAF's battery charge, as the EAF reports it; BT while it runs on Bluetooth with its cable out. Amber at 25%, red at 10%: plug it in. More: FOCUSER
- `status.temps` **CAM / FOC**: the camera sensor's temperature, and the focuser's. More: STATUS
- `status.clock` **Clock**: the time now, from the PC's clock, which is the one the app trusts. More: STATUS
- `status.profile` **Profile**: the target profile in use. More: Profiles

### MOON MAP

- `moon.view` **The Moon map**: tonight's Moon, lit by tonight's Sun, with the project's sections over it. Scroll to zoom, drag to pan, Home shows the whole Moon. More: Toolbar (top strip)
- `moon.section` **A section**: green is captured, yellow is focused on and not yet captured, an amber outline is wanted and in sunlight now. Click to pick it for GOTO, MARK or CLEAR. More: Toolbar (top strip)
- `moon.goto` **GOTO**: slews to the picked section; the next RECORD is filed under it. More: Toolbar (top strip)
- `moon.mark` **MARK**: counts the picked section as captured, for one you recorded some other way. More: Toolbar (top strip)
- `moon.clear` **CLEAR**: forgets the picked section's capture, for a poor recording. More: Toolbar (top strip)
- `moon.start` **START**: captures every wanted section in sunlight in turn: slew, lock, focus when due, record. Press again to stop. Ctrl+Shift+Y. More: Toolbar (top strip)
- `moon.new` **NEW PROJECT**: starts a new map named for the date; the current one goes to the archive. More: Toolbar (top strip)
- `moon.archive` **Archive arrows**: look through earlier maps. An archived map can only be looked at. More: Toolbar (top strip)
- `moon.back` **BACK**: returns from the archive to the map you are working on. More: Toolbar (top strip)
- `moon.rebuild` **REBUILD**: puts a map back together from where each Moon recording in the capture folder was pointed, as a new map in the archive. More: Toolbar (top strip)
- `moon.new_confirm` **START NEW MAP**: archives the current map and starts a new one. More: Toolbar (top strip)
- `moon.new_cancel` **KEEP GOING**: keeps the current map. More: Toolbar (top strip)

### PREVIEW

- `preview.histogram` **Histogram**: how bright the frame's pixels are, one row per colour, on a log scale, with the share that is clipped. More: Reading the histogram (v1.2.7)
- `preview.temps` **Focus and temperature**: the last autofocus, the change since it, and the focus, temperature, humidity and cloud lines, each in its own colour with its reading. More: Focus and temperature, lower right (174.10)

## What is not built yet

Listed so nobody goes looking for it, and so the assistant does not promise
it. These are planned, not missing by accident.

**This list is derived from the `PLANNED` rows in
[`docs/PHASE-STATUS.md`](docs/PHASE-STATUS.md), and nothing else belongs in
it.** It is written down because the rule was broken: this section spent
some weeks denying four features that the rest of this same file documents
in full — click-to-recentre, the multi-monitor workspace, sensor analysis
and the ADC alignment window. The assistant reads this file, so it was
repeating those denials to whoever asked.

**Calibration frames are a preview aid only.** Dark and flat correction
exist and are applied to what you see, but the recorded SER stays raw — see
[Dark and flat frames](#dark-and-flat-frames). For the final image, take
darks and flats in your stacker.

**Output formats.** No AVI and no TIFF yet. Recordings are SER or a FITS cube,
and snapshots are PNG. Planned: uncompressed AVI recording (phase 147); TIFF
as a 16-bit snapshot, as a recording of one file per frame, and as a SER to
TIFF conversion (phase 148).

**Deep sky, and other cameras.** Planned, not built. The app is a planetary
imager today, tuned to the ASI678MC. Phase 149 will make it read every figure
from the camera itself, for whatever ZWO camera comes next: cooling, long
single exposures, a second camera for guiding, and the ZWO filter wheel. Phase
150 is the outline for deep-sky imaging: sequences of subs in FITS,
calibration frames, focus and guiding on stars, and dithering. With the alt-az
8SE, deep-sky subs stay short.

**Focus aids beyond autofocus.** No multi-star FWHM score and no Bahtinov
mask assistant. **Single-star HFD and FWHM do exist**, on the sharpness
readout.

**Polar alignment assistant.** Nothing guides a polar align. The align
helper covers mount orientation and the keep-out sector, which is a
different job.

**Alignment and framing helpers.** All of these exist, so do not deny them.
`Ctrl`+click the preview and the mount puts that spot in the middle — see
[Centring by clicking](#centring-by-clicking). The GoTo panel's `PUSH-TO`
button repeats a plate solve and says which way to push the scope. `Shift+G`
returns to a past capture's framing — see [Going back to a previous
capture](#going-back-to-a-previous-capture-shiftg-v21). So do the reticle
(four shapes, movable, sizeable, rotatable) and the framing shot — see the
**Reticle** and **Framing shot** sections.

**Display extras.** Nothing outstanding here worth listing. The
multi-monitor workspace exists and remembers where every window goes — see
[The multi-monitor workspace](#the-multi-monitor-workspace-v124); so do
night vision across the whole interface, the single-channel R/G/B view and
the display stretch — see [Display stretch](#display-stretch).

**Analysis extras.** No stellar photometry, no multi-session statistics
dashboard, and no image annotation overlay on the preview. **Sensor analysis
and the smart histogram do exist** — the Gr/Gb split, per-channel headroom in
stops, and which channel is limiting the exposure. **So does solar and lunar
framing**: the GoTo panel reports how a target fits the frame after a slew,
and `Ctrl+Shift+M` runs a mosaic across it. **Lunar features** are in the
GoTo search too: type `Copernicus` and slew to `Moon - Copernicus`. There are
99, and the log says whether each one is lit, past the limb, or how long until
sunrise there. The Moon and its features are pointed at from your site, so set
the site first: without it a lunar slew can be a degree off.

**The Moon map.** MOON on the left rail (under GOTO), MOON MAP on the GoTo panel beside GOTO SELECTED, or `Y` opens it; each closes it again. A Moon map is a project: the whole Moon, cut
into four quadrants (NE, NW, SW, SE, with Mare Crisium's side as east) and
each quadrant into sections, filled in over as many nights as it takes. When
every section is captured the project turns green and says READY FOR MOSAIC,
and the files to stitch are listed for you. Stitching is another program's
job.

- **One project at a time, until it is done.** Opening the map always opens
  the project you are working on, where the last night left it. The line
  under its name says which night of it tonight is, how many sections are
  captured and how many are ready now. Only **NEW PROJECT** (top right)
  changes the project.
- **NEW PROJECT** starts a project, named for the date. When the current map
  holds captures it asks first: START NEW MAP, or KEEP GOING (or Esc). The
  old map is kept in the archive. The sections are sized for the Moon
  profile's frame so that one fits at any camera angle: on the full sensor
  at 0.203"/px that is 5 x 5 a quadrant, 88 on the disc.
- **The picture:** under the grid is tonight's Moon, painted from NASA's
  LRO map (`data\moon_wac_4k.png`) and lit by tonight's Sun, so the
  terminator is where it is in the eyepiece. A place libration turns away
  from you tonight is dimmed.
- **The colours:** green is captured, and shows your own picture of the
  section once the app has made it from the recording (a few seconds after
  the run; kept as `moonmaps\<project>\tiles\<section>.png`). A recording
  with no lit surface in it (cloud, empty sky) makes no picture, and the
  cell stays plain green. An amber outline is wanted and wholly in sunlight now. Unlit or past the limb
  tonight: another night will reach it.
- **Yellow and green rings: where you focused and what you recorded.**
  While the Moon is in frame and the focuser moves (by hand or AUTO FOCUS),
  the map marks that part of the Moon yellow: a ring the size of the
  frame's short side, the newest one filled, and a section under it turns
  yellow. Record there and the ring turns green, and every section the
  frame held whole is captured. Green always wins over yellow. Where the
  ring is drawn is where the mount says it pointed; nothing reads the
  picture, so a pointing error moves it (clear-night item 103).
- **Where each recording was, in its companion file.** Every Moon
  recording's `_observation.txt` (and `telemetry.db`) carries `moon_*`
  lines: the time, the selenographic centre (`moon_centre_lat_deg`,
  `moon_centre_lon_deg`), a 24-point ring of what the frame covered
  (`moon_polygon`), the frame size and plate scale, libration, where the
  Sun was and how much of the Moon was lit, and the section.
  `moon_pointing_source = mount` says the place is the mount's, not
  measured from the picture.
- **REBUILD** (top of the map, or `moonmap rebuild <folder>` from Browser mode)
  reads every `_observation.txt` under the capture folder and saves a new
  map named `Rebuilt <date>` in the archive, coloured from those files
  alone. Use it to get a map back, or to make one from recordings you made
  before a project existed.
- **Zoom:** the mouse wheel zooms about the pointer, up to 8 times, a drag
  pans, and Home (or 0) shows the whole Moon again.
- **A section's name** counts from the disc's centre: `NE-A1` touches the
  centre, the letter is the row away from the equator, the number the column
  away from the central meridian.
- **The names on the Moon:** every section big enough on screen shows its
  largest named feature (maximise the window to see them on a fine grid),
  and picking a section lists its five largest in the log. They come from
  the IAU's gazetteer, all 9087 adopted names, kept in
  `data\moon_gazetteer.csv`; without that file the map falls back to the
  GoTo panel's 70.
- **START** (or `Ctrl+Shift+Y`) captures every section that is wanted and in
  sunlight, one after another: it slews, waits for the tube to settle, locks
  on the surface with PLANET LOCK, focuses when a sweep is due, records one
  run to the Moon profile's limit, and marks the section green. The same
  button stops it, and so do RECORD and the emergency stop. A run cut short
  or one that came back empty does not count.
- **By hand:** click a section, press **GOTO**, and the next RECORD is filed
  under that section and counted. **MARK** counts a section you captured
  some other way; **CLEAR** forgets a section whose recording was poor.
- **The files** go to `MoonMap_<project>` in the output folder, named
  `Moon_<section>_...`. When the project is complete,
  `<project>_mosaic.txt` in the `moonmaps` folder, beside `captures`, lists
  the newest recording of
  every section with the Sun's height, the colongitude and the libration it
  was taken under.
- **The archive:** the arrows beside NEW PROJECT show earlier maps. An
  archived map is only looked at: START, GOTO, MARK and CLEAR are refused
  on it, and **BACK** (or closing the map) returns to the one you are
  working on. A project made every month or two is how you see the Moon
  change in your own pictures.
- **Browser mode** has the same map and buttons under MOON MAP; its NEW PROJECT asks
  before it sets a map with captures aside.
- **rig.ini:** `MoonMapSectionsPerSide` (0 sizes it for the frame),
  `MoonMapLock`, `MoonMapRefocusEvery` (sections between focus sweeps, 10)
  and `MoonMapSettleSec` (8).

Sections taken on different nights are lit differently. A stitcher can blend
that, but for a seamless mosaic capture as much as you can in one night near
full Moon. And a section is where the mount pointed, not where a picture was
recognised: with a poorly aligned mount the map can be shifted on the Moon.
Check one section against an atlas before a long run.

**Satellite passes.** The Passes tab in the GoTo panel lists the next 24 hours
of passes from your site. UPDATE ELEMENTS fetches fresh orbits from CelesTrak.
TRACK SELECTED PASS slews to where the window opens, waits, follows the
satellite at up to 3 degrees a second, and records while it is on target.
Escape, any jog, or the stop button ends it at once. Tracking stops at 80
degrees, because the azimuth axis cannot follow near the zenith. Keep the PC
clock and the elements fresh. If the satellite is not on the sensor, `Ctrl+[`
and `Ctrl+]` slide the prediction 0.1 s earlier or later along its track. Once
it is, and if you took a guide calibration that night, the image steers the
pass and the status reads `image lock`.

**A night of satellites.** Tick the passes you want, or press PLAN THE NIGHT to
tick the best set from now on: it leaves out any it cannot slew to in time, and
prefers more targets, then higher and sunlit ones. RUN THE PLAN then flies them
in turn. A missed pass is skipped. A fault in the mount, or Escape, ends the
whole plan. Every target uses the same camera settings.

**Satellite transits (phase 190.1).** The Transits tab, next to Passes, lists
the times a satellite crosses the Moon, the Sun, Venus, Mars, Jupiter or Saturn
as seen from your site, and the near misses, over the next 3 days (rig.ini
`TransitDays`, up to 7). It searches the satellites in `TransitSatellites`, by
NORAD catalog number (ISS, Tianhe and Hubble by default: `25544,48274,20580`),
in the elements the Passes tab keeps; UPDATE ELEMENTS there first, because a
transit's timing is only as good as the elements, and the list says which
satellites it could not find. Each row gives the local time, the satellite,
what it does, how long it is on the disc (or how far it misses), and the drive:
how far, and which way, to the centre of the band where it crosses, with the
band's half-width. OPEN THE LINE ON A MAP opens that spot on OpenStreetMap.
ARM SELECTED TRANSIT (with none selected, the next one) arms a countdown: a
minute before, the mount goes to the body; 15 seconds before, auto-exposure is
locked; and from the slew on, retro-record keeps at least the last 20 seconds
(more if `RetroSeconds` asks for more). Five seconds after the crossing it
saves them, as Ctrl+Shift+K would, and puts auto-exposure back. ARM again
disarms. Set the exposure short before you arm: a transit lasts about a second.
The slew is made the way a GoTo from Browser mode is, so anything that would ask you
something (the Sun guard, the keep-out sector, cord wrap) refuses instead, and
the target must clear the altitude floor. A Sun transit can be armed only
inside a solar session, and a planet or the Moon only if it is more than 20
degrees from a risen Sun; both are checked again at the slew. Check times and
the band against transit-finder.com before you drive anywhere. Not yet tried on
the sky.

**A night of planets and stars.** On the Tonight tab, tick the planets and
stars you want and press PLAN TONIGHT. Each gets one visit while it is in GOOD
(45 to 60 degrees) or PRIME (60 degrees and up), worked out from its position
over the night, not from the mount. PRIME is preferred and GOOD is the
fallback. Before each visit comes time to slew, settle, lock and focus. The
slew is worked out from where the tube will be: the target before it, or for
the first visit where the mount points now. It is the bigger of the azimuth
and altitude moves at `SatSlewDegPerSec`, so a visit next to the last one gets
about 5.5 minutes and one across the sky about 6.5. After a pass, or with no
mount, it allows the longest slew. Then the imaging: 20 minutes, or what the
length box beside PLAN TONIGHT says (minutes, hours such as 2h, or ALL for the
target's whole GOOD and PRIME window; there is no cap). Visits never overlap, and passes ticked on the Passes tab are kept
clear, with 2 minutes either side. The plan below the buttons says, for each
target, when it slews, when its runs start and end, which window, how many
minutes of each, and its peak height. A target left out says why: it never
reaches 45 degrees, the Sun rules leave it no time, it is not a planet or a
star, or other visits take its window. When a window is too short, a visit is
shortened to as little as 5 minutes and says so.

**Editing the plan (3.3.149).** Before RUN TONIGHT, pick a visit in the plan
and type how long its runs should go on in the box below it: minutes from its
first run (90), hours (2h), an end time (23:30, the next one after its runs
start), or ALL to run right up to the next visit's slew (or to the plan's end
for the last one). SET makes it so, inside its window or not: the minutes
below GOOD are counted and the plan says so ("set by hand to 90 min: PRIME 40
min, GOOD 30 min, 20 min below GOOD"). The only refusals are an end that runs
into the next visit's slew or a ticked pass, or runs shorter than
`NightPlanMinVisitMin`. To give a visit more room, REMOVE the one after it.
Each length set is kept for its target, so PLAN TONIGHT, and CONTINUE after a
PAUSE, plan that target for that long again (inside its window); while paused,
SET only keeps the length for CONTINUE. CLEAR forgets them. Editing is refused
while the plan runs: PAUSE it, or STOP it. RUNS during a visit now go on for
the whole visit, however long, rather than stopping after `AutorunRuns` runs;
`NightPlanRunsFill=0` puts the old count back. Browser mode has the same: a length box
beside PLAN, and a box with SET and a remove button on each planned visit.

RUN TONIGHT takes the visits in time order: GoTo, which loads the target's own
profile; PLANET LOCK's full acquisition; then the RUNS sequence, for as long as
the visit lasts. It moves on when the runs are done or the visit's time is up, and stops the runs if they
are still going. A visit starts early only when the one before finished early
and the target is already as high as its plan puts it. No lock in 5 minutes,
or a slew the cord refuses, skips that target and the plan goes on. STOP
TONIGHT, the emergency stop, or RECORD or RUNS pressed during a visit stops the
whole plan. A slew that never finishes stops it too. Every step and skip goes
to the session log with its reason.

PAUSE stops the plan's clock and nothing else: the runs, the lock and the
mount are left as they are, so you can stay on a target as long as you like,
or do something else. You can tick and untick targets while paused. CONTINUE
then keeps what is done (the target you paused on counts, if its runs had
started), and plans every ticked target not yet visited again from now, by
the same rules: the windows from the sky as it is then, and time to slew
from where the tube is then, lock and focus before each visit. The list keeps what is done above the new
plan.

The plan runs from now to astronomical dawn, or `NightPlanHours` from now if
that is sooner. Daylight is allowed by default, for bright planets and stars;
set `NightPlanSunMaxDeg` to -12, say, for dark sky only. Whatever that is set
to, a target is never visited while the Sun is up and within 30 degrees of it
(`NightPlanSunAvoidDeg`, 10 at the least). Other rig.ini keys:
`NightPlanVisitMin` (0 is ALL), `NightPlanMinVisitMin`, `NightPlanSettleSec`,
`NightPlanLockSec`, `NightPlanFocusSec`, `NightPlanPassMarginSec`, `NightPlanRunsFill`. Browser mode has the
same controls under NIGHT PLAN. Not yet tried on the sky: it is checked on the
bench and on two stars in the emulator.

**Anything JPL predicts.** Type a target into the box under the plan buttons:
an asteroid number with a semicolon (`99942;`), a comet (`C/2023 A3`) or a
spacecraft ID, and press FOLLOW. The app fetches 12 hours of positions from JPL
Horizons and flies the first stretch in the tracking band as it would a
satellite pass. Only the target's name and the time are sent, never your site.

**Anything in the frame.** For a rocket, or anything with no prediction, bring
it into the frame and press TRACK WHAT IS IN FRAME. The app follows it from the
image alone, using tonight's guide calibration, and records once it is held. If
it is lost for more than two seconds the mount stops.
This has
not been tried on a real mount, so read item 39 of the clear-night checklist
first.

**ADC alignment tool — built, and dark.** This is the one entry that is
neither "exists" nor "missing". The alignment window is built and tested
(`Shift+A`), and it stays dark until *ADC fitted* is ticked on the READY
screen — because there is no corrector in the train to align. The ADC
*advisor*, which tells you how much dispersion there is and whether a
corrector is worth fitting, works regardless (see [Filters](#filters)).

**Stacking.** Deliberately not built. The quick-look stacker is a preview so
you know that night whether a capture was soft; AutoStakkert does the real
work, and nothing here would beat it.

---

## rig.ini reference

Sits next to the executable, is never committed, and is the only place your
real site is stored. Most of it is written for you.

You can edit it while the app runs (since 2026-12-06). A setting whose line
no longer reads as it did when the app started is yours: the app's saves
leave it alone, the log says so once (`[RIG] AutorunSeeingPct=0 was edited
while the app ran: kept`), and it takes effect at the next start. Before,
the next save put the app's value back. What the app detects for itself
(the camera, the COM port, the plate scale, the site source) is still
written as found.

| Key | Meaning |
|-----|---------|
| `SiteLatDeg` / `SiteLonDeg` | Observing site. Auto-detected if absent. |
| `SiteElevationM` | Metres above sea level; sets the ADC pressure model. |
| `SiteSource` | `manual`, `windows`, `gps` or `mount`. A `manual` site is never overwritten by an automatic one. |
| `MountPort` | Pin a COM port. Empty means auto-detect. |
| `PlateScaleArcsecPx` | The image scale in use, written for you to read; no longer read back as a setting (phase 149.0). It is derived from the camera's pixel size and `FocalLengthMm` x `FocalReducer`, unless `PlateScaleMeasuredArcsecPx` is set. An older rig.ini whose figure differs from the derived one by more than 1% has that figure kept as the measured one. |
| `PlateScaleMeasuredArcsecPx` | The scale measured on the sky (clear-night item 3). Overrides the derived one when set; 0 = not measured. |
| `FocalLengthMm` / `FocalReducer` | The telescope's focal length (default 2032) and what sits in front of the camera: 1 for none, 0.63 for a reducer, 2 for a 2x Barlow. The nominal figure; the one in use is set once per train, see [Focal length](#focal-length). |
| `TrainOptics` | The adapter and anything else between telescope and camera besides a reducer, Barlow or ADC (default `Celestron T-adapter`). Part of the train. |
| `FocalLengthOverrideMm` | Your own focal length in mm (SETUP); wins over everything. 0 = none. |
| `FocalLengthSet*` | `Train`, `Adopted`, `MeasuredMm`, `SigmaMm`, `When`, `From`: the focal length set for a train and where it came from. Written by the app; see [Focal length](#focal-length). |
| `TelescopeName` | The telescope as files, records and the audience screen name it. Default `Celestron 8SE`. |
| `CameraName` / `CameraWidth` / `CameraHeight` / `CameraPixelUm` / `CameraColor` | The last camera that connected, as it described itself. Written for you when a camera connects; they let start-up and the emulator know the sensor before one does. |
| `GuideRateArcsecPerSec` | Assumed guide rate. Calibration measures the real one and warns if they disagree. |
| `AcquireWide` | `1` (default): an auto-acquire started on a frame smaller than the sensor finds, calibrates and locks on a wide frame, then returns to the profile's frame centred on the target (see *Acquisition refuses to start*). `0` acquires on the frame as it is. |
| `AcquireWideMaxW` / `AcquireWideMaxH` | The wide frame's largest size in pixels. `0` (default): the whole sensor. A smaller figure gives a faster frame on a slow USB link. |
| `WrapLimitDeg` | Cumulative azimuth travel before the cord-wrap warning. |
| `KeepOutStartDeg` / `KeepOutEndDeg` | Obstruction sector, clockwise from start to end. Equal values = none. |
| `ObserverBearingDeg` | Mount to observer, degrees true. Used by the align helper. |
| `ShowAlignHelper` | `0` suppresses the align helper. |
| `ShowReadinessCheck` | `0` suppresses the readiness dialog (the log line remains). |
| `FilterName` | Filter fitted to the camera. One of the presets, or your own label. |
| `NameConvention` | Phase 192.1: `WinJUPOS`, `PVOL` or `off` (default). On, a finished Light gets that convention's name from the run's midpoint and a `_winjupos.txt` sidecar, in place of `WinJuposNames`' stamp. PVOL names are made for Jupiter only. |
| `PackageRename` | `1` (default) renames the file to the convention's name; `0` keeps the plain name and writes the convention's name into the sidecar. |
| `ObserverCode` | Your observer code, the name's observer field (letters, digits and dots are kept). Empty: left out. |
| `ArchiveFolder` | Phase 183.7: a folder on your big, slower drive. Finished recordings move there from the capture folder, verified before the original is deleted (see *Moving recordings to the archive drive*). Empty (default): off. |
| `ArchiveKeep` | `all` (default) keeps every raw frame; `best N` (1 to 90) keeps the best N% of each SER plus a 16-bit stack and deletes the full recording. |
| `ArchiveAfterMinutes` | How old a recording must be before it moves. Default 30. |
| `QuickStackPercent` | Phase 183.2b: the share of frames PLAY's QUICK STACK keeps, 1 to 100. Default 25. |
| `FactWording` | Phase 214.0: `1` (default) lets the local AI choose and word the object panel's next fact, checked against its source; `0` shows the knowledge base's words only. |
| `FactModel` | Phase 214.0: the Ollama model that words them. Default `llama3.2:3b`, the assistant's. |
| `FactThreads` | Phase 214.0: the CPU threads the model may use for them, 1 to 16. Default 2. |
| `FactRotateMinutes` | Phase 214.0: `0` (default) changes the object panel's fact with the screen rotation (every 15 minutes if `ScreenRotateMinutes=0`); a number changes it on its own timer. |
| `NightVision` | `1` restores night vision at launch. |
| `AdvisoryEnabled` | `1` turns on occasional AI advice (`W`). |
| `AdvisoryIntervalS` | Seconds between advice checks; 30-3600, default 180. |
| `LastRoiWidth` / `LastRoiHeight` / `LastBitDepth` | Capture format to restore at launch. See **What is remembered between sessions**. |
| `LastGain` / `LastExposureMs` / `LastGamma` / `LastWbRed` / `LastWbBlue` / `LastUsb` | Camera state to restore. Each is ignored individually if out of range. |
| `Tooltips` | `0` turns off the tooltips (phase 181). Default `1`. |
| `WsToken` | Browser mode's access token. Generated on first launch; see **Browser mode**. Delete the line to have a new one made. Never paste it anywhere public. |
| `WsLan` | `1` = the dashboard server listens on the home network too, not only this PC. Off by default. See **From another device on your home network**. |
| `WsLanOpen` | `1` = a device on the home network (a private address) needs no token. Only with `WsLan=1`. This PC and outside addresses still need it. |
| `LeobenUrl` | Where Leoben is, as `http://name:port` -- for example `http://elminster:5000`. Empty = no weather from Leoben. See **Weather**. |
| `TimeServer` | The time server the PC clock is checked against before and after a mutual event recording (UDP 123, or the port after a colon: `192.168.1.5:1123`, `[::1]:1123`). Default `pool.ntp.org`. A LAN name or private address is tried even when offline. |
| `Offline` | Phase 151.0. `1`: never try the internet (JPL, CelesTrak, IMCCE, an internet time server); each keeps its cache and says it is offline. `0` (default): try, and stop for ten minutes after a lookup fails. LAN machines are never affected. |
| `PhemuSite` | The site and telescope name on IMCCE's observation sheet, no spaces, different for each telescope. Default `RadukCapture_8SE`. |
| `FlightSource` | Phase 204.0. Where live aircraft come from: `internet` (adsb.fi, the default, through `Offline`), `receiver` (a local ADS-B receiver at `FlightReceiverUrl`) or `off`. Never Leoben. See **Flights overhead**. |
| `FlightReceiverUrl` | `http://host:port/path` of a local ADS-B receiver's `aircraft.json`, for `FlightSource=receiver`. |
| `FlightRadiusKm` | The circle round the site whose aircraft are kept, 1 to 400 km. Default `40`. |
| `FlightWarn` | Phase 204.4. `1` (default): a countdown on the notification bar before an aircraft crosses the camera's field, and a cue with `AudioCues=1`. `0`: no warning. See **Flights overhead**. |
| `LeobenToken` | Leoben's API token (its `LEOBEN_API_TOKEN`). Never logged. |
| `WeatherSource` | Where the weather comes from: `internal` (RadukCapture fetches it), `leoben`, `both` (internal, Leoben standing in, and a `WXCMP` comparison in the session log) or `off`. Unset: `both` with a `LeobenUrl`, otherwise `internal`. See **Weather**. |
| `SkyHorizon` | For the unattended sky run (phase 156): the lowest altitude it may use, by azimuth, as `az:alt` pairs, for example `0:15,90:25,180:20,270:15` for trees to the east. Interpolated between points; one point is a flat horizon. No default: the run refuses to start until it is set. |
| `SkySlewAltMax` | The highest altitude the sky run may slew to, for example `85`. No default. |
| `SkySlewAz` | The azimuth range the sky run may use, as `min..max`, for example `0..360` for no limit (set on purpose) or `300..60` for a range that wraps through north. No default. |
| `SkyStars` | The sky run's star-field group uses these stars, in your order of preference, for example `Vega,Arcturus,Capella`: the first inside the limits with a field around it. Empty: that group is not available. |
| `SkyDarkSunAltDeg` | The sky run works while the Sun is below this altitude, waits for it before starting, and parks when the Sun rises past it. Default `-10`. |
| `SkyParkAltAz` | Where PARK, Browser mode's park and the sky run send the tube, as `az:alt` in degrees (azimuth from north through east), for example `180:20`. It must sit inside the slew bounds. No default: unset, PARK refuses and the sky run will not start. |
| `CaptureFormat` | `ser` or `fits`, as the toolbar's selector leaves it. |
| `FocuserBacklashSteps` | The focuser's backlash in steps. `-1` (the default) uses the EAF's own figure, else 200. Set it once several autofocus runs' `Backlash measured` lines agree. |
| `FocuserOneSidedMoves` | `1` (default): every focuser move ends travelling one way by at least the backlash. `0` off. |
| `EafBluetooth` | Phase 222.0: `1` (default): when the EAF's USB cable is out, carry on over its Bluetooth and go back to USB when the cable is in. `0`: USB only. |
| `SeeingMode` | How seeing in arcseconds is measured (phase 188): `planet` (default) from the target's own image motion, nothing on the telescope, rough on a disc; `dimm` from a printed mask with two holes that splits a star, so the mount's shake cancels. |
| `DimmHoleMm` / `DimmSeparationMm` | The DIMM mask's hole diameter and the spacing of the two holes' centres, in mm (for example 50 and 140 on a 203 mm aperture). `0` until set; DIMM mode says so. |
| `RetroSeconds` | Retro-record (phase 186): how many seconds of every frame to keep in RAM, so `Ctrl+Shift+K` can save what already happened. `0` (default) is off; up to 3600. |
| `RetroRamPercent` | The most of the RAM free that retro-record may take, in percent (default 25, at most 75). When the seconds asked for do not fit, fewer are kept and the notification bar says so. |
| `CentralObstruction` | The central obstruction as a fraction of the aperture's diameter: `0.34` (default, the 8SE). CALIBRATE FOCUS uses it to turn the growth of a defocused image into focal-plane travel per step. `0` for a refractor. |
| `CameraZenithAngleDeg` | For RGB ALIGN: where the zenith lies in the camera's frame, in degrees clockwise from the frame's top. Default `180` (toward the bottom). To measure it, jog up in altitude and watch which way the target moves; the zenith is the opposite way. If the colours still look doubled with RGB ALIGN on, this is the setting to change. |
| `FocuserOvershootSteps` | How far a one-sided focuser move goes past its target before coming back, in steps. It has only to be larger than the knob's real slack: too large costs a second or two a move, too small leaves the mirror inside the slack. `-1` (the default): three times the backlash figure, at least 1500. Unlike `FocuserBacklashSteps`, it does not have to be measured to be safe. |
| `FocuserMaxTravelSteps` | The furthest one focuser command may travel, in steps: `12000` (default), about two turns of the 8SE's knob. A longer move is refused and says why; the panel's GO TO asks for a second press and then makes it; autofocus stays within this of where it started. A move is also refused when the focuser's position cannot be read. `0` turns the guard off. |
| `FocuserFinalDirection` | `out` (default, rising step numbers) or `in`: which way every move ends. Set it so the last travel pushes the primary toward the corrector. See [Autofocus Routine](#autofocus-routine). |
| `AutofocusFineStage` | `1` (default): autofocus's fine pass on edge contrast after the coarse sweep, and on its own on the Moon. `0` off. |
| `AutofocusChannel` | What the fine pass scores: `luminance` (default, all four sites of each Bayer cell) or `green` (the two green sites). Low in the sky, atmospheric dispersion draws red and blue apart and no focuser position sharpens all three; green alone avoids that. Not yet compared on the sky. A mono camera always uses luminance. |
| `GrsLonSys2` / `GrsEpoch` / `GrsDriftDegPerMonth` | The Red Spot's System II longitude, the date it was measured, and its drift a month: the fallback until the measurement table (JUPOS, phase 225) gives a fit. See [Jupiter's Red Spot](#jupiters-red-spot-moons-and-shadows-j-phases-137-and-144). |
| `GrsOwnMeaFolder` | A folder of your own WinJUPOS `.mea` measurement files, read into the Red Spot table as source `own` (phase 225). Empty: none. |
| `AutorunPrimeDeferMin` | On Jupiter, how long `[RUNS]` puts a due focus sweep off for the Red Spot or a moon. Default 30; `0` never. |
| `RunsFocusMaxDrift` | How far, in focuser steps, a `[RUNS]` refocus may end from the baseline set when RUNS was pressed before the focuser is sent back to the baseline. Default 2000. |
| `GoToRunsShown` | 1 shows GOTO + RUNS on the GoTo tab. Default 0 (hidden) since 2026-12-06: it needs alignment, and RUN on the OUTPUT tab does not. |
| `PanelSnap` | `1` (default): panels snap together and to the screen edges. `0` off; Shift does it for one drag. |
| `DashboardAppWindow` | `1` (default): the dashboard opens as an app window. `0` uses your default browser. |
| `FilterLowNm` / `FilterHighNm` | Band edges in nanometres; these are what the ADC model actually uses. Edit them for a filter that is not a preset — the SETUP picker will then show blank rather than overwrite them. Both are reset to the UV/IR cut default if either falls outside 300–1200nm, or the band is narrower than 10nm, because a nonsense band would push the Edlen model outside its domain and return an authoritative-looking meaningless figure. |

---

## Going back to a previous capture (`Shift+G`, v2.1)

Every recording now leaves a third file beside the `.ser` and the
`_quality.txt`: **`<name>_observation.txt`**, the observation record. It
says what the capture was — target, profile, start and end time in UTC,
frames, format and ROI, exposure, gain, focuser position and
temperature, where the mount was pointing (RA/Dec and alt/az), where
the target sat in the frame, the altitude and airmass across the run,
and the site. It is plain text, one `key = value` per line. A value
the app could not read at the time is **left out**, never written as
0, so a missing line means "not known".

**`Shift+G`** opens a file picker on the capture folder. Pick any of
the three files of a capture. The app reads the record, then:

- If the record names a target the catalogue knows — a planet, the
  Moon, a Messier object, a bright star — it slews to where that target
  is **tonight**. A planet has moved since the night it was recorded,
  so the old coordinates would miss it.
- Otherwise (manual coordinates, or no target) it slews to the
  **recorded mount position**.

Before anything moves it checks, and refuses with the reason on the
notification bar if any fail:

| Check | Why |
|---|---|
| Mount connected and aligned (or plate-synced) | The same condition that enables the GoTo buttons. |
| Site set | Without it the horizon cannot be checked, so recall does not guess. |
| At least 15° up now | The Tonight list's own floor. |
| At least 20° from the Sun | A recall is a slew picked from a file. It will not go near the Sun, even for a solar capture. Recall a solar session by hand from the GoTo panel. |

Then it asks, **defaulting to No**, and shows where it is going. The
slew is the GoTo panel's own, so the keep-out sector and the cable-wrap
warning still apply, the matching profile is loaded, and acquisition
starts after the slew as it does for any GoTo.

**`Ctrl+Shift+G`** is for a capture framed off-centre on purpose — a
planet set to one side to take its moons in. Acquisition centres the
target after the slew; this nudges it back to where the record says it
sat, using the same guide pulses as `Ctrl`+click recentre, with the
same refusals: it needs a guide calibration, refuses while the tracker
is centring (stop it first), refuses a frame size different from the
recording's, and refuses a move longer than a 10 s pulse.

A capture recorded before v2.1 has no record, and recall says so.

---

## Phase History

**The title bar reads the exact build**, such as `3.3.151`. From 3.3.174 no
file holds that number: `src/Version.h` holds 3.3 and the build counts the
last part from git, one per merge to master. A build that is not master says
so after the number (`+2.ab12cd3`). The newest rows below may still be
waiting in [`docs/phase-history/`](docs/phase-history/), one file per pull
request, until they are folded into this table with their numbers. (This line said v3.1 until 3.3.151,
long after the number had moved on.) v2.0 and v3.0 match their tags, and v2.1 to v2.4 have no tag of
their own. Rows marked `pre-2.1` shipped before v2.1 under no number of their
own, and rows marked `3.0+` shipped after 3.0.0 without changing the number.
**From 3.1.0 the number moves with every pull request** (the owner's rule,
2026-11-12): until 3.3.173 each one bumped the last part by hand and added its
row here with that version; from 3.3.174 the merge itself moves it (numbers
that open pull requests had claimed and no merge used are skipped). A release
milestone moves the middle part. 3.1.0 is the catch-up for everything
merged after 3.0.0 that had not been given a number. This
table says what shipped, not what has been proven;
[`docs/PHASE-STATUS.md`](docs/PHASE-STATUS.md) says that. Elsewhere in this file, labels from v1.2.4 to v1.2.7 date
when a behaviour changed. They were never declared in `src/Version.h`,
which stayed at 1.2.3 from 2026-10-13 until it was set to 2.0.0 on
2026-10-25, but they are kept because they still put the changes in
order.

| Version | Phase | Feature |
|---------|-------|---------|
| v0.9 | 1–4 | Camera, EAF, NexStar — all devices communicating |
| v0.9 | 5 | Centroid tracking (3-stage: Search → Center → Lock) |
| v0.9 | 6 | GoTo panel (110 Messier + 7 planets, VSOP87, ASTAP) |
| v1.0 | UI | Full Win32 control panel + Direct2D preview |
| v1.0.1 | — | Floating mount controller |
| v1.0.2 | 15 | ADC Assistant (Edlen model, dispersion overlay) |
| v1.0.3 | 11 | Lucky imaging frame tagger (_quality.txt) |
| v1.0.4 | — | GetAltAz render-loop fix (moved to background thread) |
| v1.0.5 | 12 | Auto-Exposure Assistant (I-controller, HCG floor) |
| v1.0.6 | 21 | Clipping Warning Overlay (pixel flash + HUD) |
| v1.0.7 | 22 | Snapshot PNG (WIC encoder, S key) |
| v1.0.7 | 25a | Quality Bar Graph (200-frame rolling history) |
| v1.0.8 | 41 | Pause Capture (P key, amber button, SER stays open) |
| v1.0.9 | 44 | Frame Type Labels + App Icon (.rc embedded) |
| v1.0.10 | 23 | RGB Align Display Mode (V key, auto+manual) |
| v1.0.11 | 24 | Pixel Value Readout (X key, hover tooltip, click to lock) |
| v1.0.11 | — | Notes linked to profile (save/load with PROFILE section) |
| v1.0.12 | 25 | Image Boost/Frame Stack FX (B key, 6 modes, auto-reset on record) |
| v1.0.13 | 26 | Night Vision Mode (N key, red tint via Rec.709 luminance) |
| v1.0.14 | 38 | Single-Channel Display Mode (H key, R/G/B/All cycle, grayscale) |
| v1.0.15 | 49 | Help System (? key, floating window, live search filter) |
| v1.1.0 | — | Build version + compile timestamp in title bar |
| v1.1.1 | — | Hold last frame in preview (stop NO SIGNAL flashing) |
| v1.1.2 | — | Version in preview banner, dark title bar |
| v1.1.3 | — | Initial public release (MIT licence, README) |
| v1.1.4 | 60 | Hotkeys routed from the message pump — work whatever has focus |
| v1.1.4 | 60 | Arrow-key jog: auto-repeat suppressed, stop on app deactivation |
| v1.1.4 | 61 | Mouse reaches the preview — drag-box ROI and pixel readout |
| v1.1.4 | 61 | Sharpness crop follows the planet instead of the frame centre |
| v1.1.4 | 61 | Autofocus waits on progress, not a flat 10 s budget |
| v1.1.4 | 61 | ROI and LOCK state why they refuse instead of doing nothing |
| v1.1.4 | — | Mount serial port auto-detected (NexStar echo probe) |
| v1.1.4 | — | Profile SAVE captures live camera and focuser settings |
| v1.1.5 | 62 | Site and clock sent to the mount — makes alt/az tracking possible |
| v1.1.5 | 62 | ALIGN performs a one-point align and enables tracking |
| v1.1.5 | 63 | Sky map rebuilt as a true zenith-centred polar projection |
| v1.1.5 | 64 | Tracking verified by readback, not by command acknowledgement |
| v1.1.5 | 65 | One-button acquisition: find, calibrate, centre, lock |
| v1.1.5 | 65 | Calibration halved; guide rate measured instead of assumed |
| v1.1.5 | 66 | Observing site auto-detected (Windows Location, GPS, mount) |
| v1.1.5 | 66 | ADC pressure derived from site elevation |
| v1.1.6 | 69 | Acquisition says whether the planet is too faint or absent |
| v1.1.6 | 69 | Tracking reads UNKNOWN when unreadable, no longer OFF |
| v1.1.6 | 67 | Azimuth surfaced — it was read every poll and discarded |
| v1.1.6 | 67 | Cord-wrap tracking as cumulative travel, with CABLES OK reset |
| v1.1.6 | 67 | Quick Align helper — "point north" in terms of your landmarks |
| v1.1.7 | 67 | Pre-slew cord-wrap forecast and warning |
| v1.1.7 | 67 | Keep-out sector — warn before slewing into a wall or tree |
| v1.1.7 | 67 | Rig setup view — check the stored bearings against reality |
| v1.1.7 | 68 | Readiness check: verified at startup, shown only on a failure |
| v1.1.7 | 68 | Live-refreshing rows and "Explain this" into the Help file |
| v1.1.7 | 70 | Acquisition stage and its blocker shown continuously |
| v1.1.8 | 71 | Esc stops the mount unconditionally, including in fullscreen |
| v1.1.8 | 71 | Space (emergency stop) and A (autofocus) actually bound |
| v1.1.8 | 71 | Exposure slider: one unit system, ceiling 10 ms -> 60 ms |
| v1.1.8 | 71 | PLANET LOCK indicator restored when acquisition ends |
| v1.1.9 | 72 | READY button — reopen the readiness check without relaunching |
| v1.2.0 | 73 | Autofocus: real per-position averaging, honest reporting, reverts a bad fit |
| v1.2.0 | 73 | Sharpness metric fixed — was measuring colour, not focus |
| v1.2.0 | 73 | Emulator models defocus and sensor noise, so focus work can be tested |
| v1.2.0 | 74 | Quick-look stacker — aligned, quality-gated preview stack with a score |
| v1.2.1 | 75 | Jog rate now reaches the arrow keys; both rate selectors stay in step |
| v1.2.1 | 75 | Motion plot on the Mount Controller — camera or mount source, labelled |
| v1.2.2 | 76 | Per-frame quality scores; one shared sharpness definition; a ceiling that survives sensor noise |
| v1.2.2 | 77 | AutoStakkert handoff — `K` and AutoStackOnStop. CLI and in-app launch both measured working 2026-10-18 |
| v1.2.2 | 78 | Emulator jog rates follow the real NexStar curve |
| v1.2.2 | 79 | Capture gate fixed; emulator can vary frame quality |
| v1.2.3 | 80 | Both configurations build from one script — the hardware build had silently been broken for four phases |
| v1.2.3 | 80 | Emulator exposure control (`RADUK_EMU_PEAK_DN`); the noise-floor theory tested and disproved |
| v1.2.3 | 80 | Review pass: eight confirmed defects fixed |
| v1.2.3 | 80 | Control panel opens with every section collapsed |
| v1.2.3 | 80 | Focuser GoTo field can be typed into again — a periodic refresh was overwriting it mid-keystroke |
| v1.2.3 | 81 | Emulator renders the selected target, and the focuser starts where the real rig actually focuses |
| v1.2.3 | 81 | Autofocus pass 2: sample vectors cleared before arming, not after, closing a race |
| v1.2.3 | 82 | ADC dispersion computed across the fitted filter's band instead of a hardcoded 450–700nm |
| v1.2.3 | 83 | Filter stated in the focuser panel, the readiness list and the assistant's context; picker in SETUP |
| v1.2.3 | 84 | Resolution and bit-depth buttons on the toolbar — a crop is recoverable, and 16-bit is reachable |
| v1.2.3 | 84 | One shared capture-format path replaces three divergent copies; ROI placed by centre, not origin |
| v1.2.3 | 84 | Startup readiness check no longer races the first frame and false-fails the camera |
| v1.2.3 | 84 | Emulator honours requested ROI up to 1280x960; its FrameSize() no longer ignores its arguments |
| v1.2.3 | 85 | Loading a profile applies its resolution, bit depth and capture limit, and the panel updates to match |
| v1.2.3 | 85 | CAPTURE and PROFILE merged into one section — they held the same values and disagreed |
| v1.2.3 | 85 | Profile focus step sizes reach the `+`/`-` and `[`/`]` keys for the first time |
| v1.2.3 | 86 | The assistant is told the capture format, whether it is a crop, and the real target and profile names |
| v1.2.3 | 26 | Night vision remembered between sessions (the mode itself already shipped) |
| v1.2.3 | 45 | Multi-reticle: crosshair / circle / rings / box, cycled by one control |
| v1.2.3 | 39 | Framing shot — `Shift+S` boosts gain and exposure for 5s, then restores |
| v1.2.3 | 87 | The assistant is told which display modes are altering the image, so "why does it look wrong" starts in the right place |
| v1.2.3 | 88 | Startup restores the last camera state and capture format instead of overwriting them |
| v1.2.3 | 12b | Occasional AI advice (`W`) — conditions detected in code, the model only phrases them |
| v1.2.3 | 27 | Master dark: 32-frame average, subtracted from the preview |
| v1.2.3 | 28 | Master flat: normalised per Bayer position so vignetting is corrected without shifting colour |
| v1.2.3 | 37 | Display stretch (`L`), and the histogram shows the real R/G/B channels for the first time |
| v1.2.3 | 45 | Reticle moves, sizes and rotates (Ctrl+drag, Ctrl+wheel, Shift+wheel) |
| v1.2.3 | 26 | Night vision reddens the whole interface, not just the preview |
| pre-2.1 | 89 | Share view for a second screen (`Shift+V`) |
| pre-2.1 | 90 | A second sky map (`Shift+M`) |
| pre-2.1 | 91 | The emulator gets a field of view, up to the full sensor |
| pre-2.1 | 92 | Object panel, on the knowledge database |
| pre-2.1 | 46 | `[HW]` connects or disconnects all hardware; `MountProxy` |
| pre-2.1 | 47 | `Ctrl`+click recentres on the guide calibration |
| v2.1 | 48 | Observation record beside every capture; `Shift+G` recalls a past capture's framing |
| v2.2 | B3 | The browser dashboard shows the telescope's view, about twice a second |
| v2.3 | — | `[DASH]` opens the browser dashboard already signed in |
| v2.4 | — | The dashboard from any device on the home network, staying connected; weather and sky from Leoben into the ADC, the status window, the observation record and the assistant |
| v3.0 | 30 | Push-to assistant in the GoTo panel |
| v3.0 | 47b | Coordinates under the cursor and a direction rose, from a plate solve |
| v3.0 | 93 | Variable-rate slewing; the preview only produces pixels when the frame changed |
| v3.0 | 94 | Emulator stars, planet sizes from the ephemeris, and a Moon with a terminator |
| v3.0 | 31/32 | Single-star HFD and FWHM |
| v3.0 | 96 | Visual system built to survive night vision |
| v3.0 | 97 | Lunar and solar sizes, tracking rates, framing report, mosaics (`Ctrl+Shift+M`) |
| v3.0 | 98 | Camera panel review: log exposure slider, typed exposure, AE fixes, recording timer wired |
| v3.0 | 99, 100 | Dead code sweep, docking deleted, exposure rails enforced |
| v3.0 | 101 | Panels keep their saved open or closed state |
| v3.0 | 102 | POINT SOLVE → SYNC and PLANET LOCK wired; emergency stop disengages the lock |
| v3.0 | 103, 104 | Object panel and share view text stay inside their windows |
| v3.0 | 105 | The recording timer counts on frame-limited runs |
| v3.0 | 106 | FITS cube output, `[STACK]`, `Shift+K` |
| v3.0 | 107 | ROI following, `[FOLLOW]` |
| v3.0 | 108 | Derotation limit, `[DEROT]`, WinJUPOS file names |
| v3.0 | 109 | Surface lock for a target that fills the frame |
| v3.0 | 110 | Plate scale check on every solve |
| v3.0 | 111 | The toolbar's two rows |
| v3.0 | 112 | Camera controls review: typed values, sliders show the camera, AE hold, light ladder |
| v3.0 | 113 | Autorun, `[RUNS]` |
| v3.0 | 114 | Seeing-aware runs: hold for the sky, rank the runs |
| 3.0+ | 115 | Lunar feature targeting, and parallax on every lunar slew |
| 3.0+ | 116 | Satellite passes and high-rate mount control, on the Passes tab |
| 3.0+ | 117 | Image lock on a satellite pass, and a time nudge |
| 3.0+ | 118 | A night plan of satellites, run in turn |
| 3.0+ | 121 | Follow anything JPL Horizons predicts: asteroids, comets, spacecraft |
| 3.0+ | 122 | Track whatever is in the frame, from the image alone |
| 3.0+ | 123 | The pointing map graded on every solve, and applied when it helps |
| 3.0+ | 124 | `[STATS]`: every session at once, rig and emulator apart |
| 3.0+ | 125 | Scenarios: the emulator build tests itself. Fixed PLANET LOCK after a GoTo, recording limits and names from any tab, and Escape leaving the lock lit |
| 3.0+ | 126 | PLANET LOCK works on a Moon that fills the frame: it guides on the surface itself |
| 3.0+ | 127 | SKY SURVEY works again; satellite recordings are named for the satellite and run the whole pass; a calibration with one dead axis is refused |
| 3.0+ | 128 | Near-Earth objects on the sky map: orange diamonds with their magnitude and an hour's motion; click one to FOLLOW it. `NeoMagLimit` in rig.ini sets how faint |
| 3.0+ | 129 | Snapshots save their true colours (red and blue were swapped); Escape in a camera box shows the camera's value again |
| 3.0+ | 130 | The sky map shows the bright satellites and rocket bodies (squares) live, with a line to where each will be in 30 s; the ones you can see are bright. Every NEO and satellite is named, and the site panel shows the date and the time to the second (local and UT). The line under the map counts them and says how many NEOs `NeoMagLimit` let through |
| 3.0+ | 131 | Click a satellite on the sky map and press FOLLOW to fly its next pass, as TRACK SELECTED PASS does. A pass already under way is met where the satellite will be when the mount arrives |
| 3.1.0 | 132 | The instrument look: one palette shared with the browser pages, night vision that emits red and nothing else, custom-drawn buttons, lists and tabs, dark scrollbars, the Ctrl+K command palette, optional audio cues, the session stats page in the app's look, and the dashboard carried in the exe and opened as its own window, restyled and following night vision live |
| 3.1.0 | 133 | Fixes from the 2026-11-07 night: the target found by area rather than one hot pixel, NexStar commands sent one at a time, tracking kept across stops, a warning when the target fades, and files named for the panel's target |
| 3.1.0 | — | `[PLAY]` looks through a SER with a quality trace; `[TO SER]` and `fits2ser` convert FITS cubes and rescue an unclosed one |
| 3.1.0 | 134 | Panels dock together: they snap, form groups that move and resize together, fill a monitor with F11, go into a dock window by menu or by dragging, and are remembered by Ctrl+Shift+End |
| 3.1.0 | 135 | Recording that survives the disk and the process: a failed write ends the run, the disk is watched, the header counts frames during the run, a stalled camera recovers in about 1.5 s, an empty run leaves no file, and the threads are named |
| 3.1.0 | 136, 137 | Satellite elements as OMM (six-digit catalogue numbers); the Galilean moons' events and the Red Spot's transits |
| 3.1.0 | 139 | Autofocus that takes up the focuser's backlash, and says NOT NOW when focus cannot work |
| 3.1.0 | 140 | Auto-exposure meters the planet within a per-planet band, and the live view can be stretched for the eye |
| 3.1.0 | 141 | Galilean mutual events: predictions, a recording mode with the clock checked, and the light curve for IMCCE |
| 3.1.0 | 142, 143 | Jupiter runs listed for DeTeCt impact searches, and records with central meridians and a submission sheet |
| 3.1.1 | 138 | Once an hour the session log gets a `SEEING` line: the seeing forecast Leoben passed on (7Timer's class, the jet stream at 200 and 250 hPa) beside the seeing measured that hour, to learn which forecast, if any, predicts this site |
| 3.2.0 | 144 | Jupiter's events put to work: on Jupiter, Autorun puts a due focus sweep off while the Red Spot is near the meridian or a moon or shadow is on the disc (30 min at most, `AutorunPrimeDeferMin`), the run list says what was on the disc for each run, and the assistant knows the next 8 hours |
| 3.2.1 | 144.1 | A Jupiter run's observation record (`jupiter_disc`) and FITS header (`JUPDISC`) say what was on the disc as it started: the Red Spot near the meridian, moons and shadows crossing |
| 3.2.1 | B1 | The object panel (Shift+I) on a star no longer paints its description across the field diagram: the text goes beside the diagram or below it, whichever fits larger, and a long line under the figures keeps its second row |
| 3.3.0 | 145 | Autofocus in two stages: the coarse sweep on the half-flux diameter, then a fine pass on edge contrast (20 frames a point, the 75th percentile) that sharpens a big disc's focus and can focus on the Moon; `FocuserFinalDirection` sets which way every move ends, so the last travel can push the mirror against gravity |
| 3.3.0 | 145.5 | The fine pass reads its centre point again at the end: a target that dimmed or brightened while it swept is corrected for, and one that changed by more than 40% keeps the coarse result. On the Moon, autofocus compares the result with where it started and goes back if the start was really better |
| 3.3.1 | 146-152 | Planned: the real camera's throughput measured indoors, uncompressed AVI recording, TIFF (a 16-bit snapshot, sequence recording, SER to TIFF), readiness for any ZWO camera (cooling, long exposures, a second camera, the filter wheel), an outline for deep sky and stars, airplane mode (no internet ever required), and the AI assistant revisited with a preferred and a fallback model |
| 3.3.2 | 153-155 | Planned, from a review of the design: the wiring taken out of main.cpp into a tested application core, the hand-written network code fuzzed and decided on, and the unverified constants measured by the app itself and tested against real recordings |
| 3.3.3 | 146.0, 146.1 | Every run says where each frame it did not keep went: the camera or USB, skipped by the gate or a pause, our buffer, or a gap in the frame times nobody reported; exposure- or transfer-limited; and `ser_drop_audit` gives the same for any SER |
| 3.3.4 | 149.0b | Frames and profiles use the app's own pixel format instead of the camera maker's; profile files carry a format version and older ones still load; CI keeps the maker's names inside its own code |
| 3.3.5 | 149.0 | The camera describes itself: the plate scale is derived from its pixel size and the focal length (or the measured figure), and the full-sensor size, file and record names, the audience screen, the sky map's field circle and the assistant all follow whatever camera is connected. New settings `FocalLengthMm`, `FocalReducer`, `PlateScaleMeasuredArcsecPx` and `TelescopeName` |
| 3.3.6 | 155.1, 155.2 | Every number never checked against the sky carries an `UNVERIFIED(item N)` tag naming the clear-night item that would check it (20 so far), and `docs/UNVERIFIED.md` lists them. `tools/unverified_report.py` writes the list, and the build fails if a tag names an item the checklist lacks or the list is stale |
| 3.3.7 | 155 hygiene | Every message from the capture, mount, focuser, writer and solver code now reaches `raduk_log.txt`, time-stamped, instead of a console window nobody sees: 170 `printf` calls in 27 files go through `CoreLog`, and the build refuses a new one. Autofocus's own lines are written once, not twice. Three tracker functions nothing called were removed. When a target fades during autofocus, the final check after a fine pass now compares the start and the result on the edge metric, measured back to back under the same sky: the coarse score is too flat near focus to tell them apart, and could undo a good result |
| 3.3.8 | 151.0 | Airplane mode, proven rather than assumed: rig.ini `Offline=1` stops every internet fetch, and without it the first failed lookup stops them for ten minutes at a time. The satellite, NEO, Jupiter and mutual-event data say "offline" and keep their caches instead of reporting an error; LAN machines are never affected; the log names each skipped server once |
| 3.3.9 | 156-160 | Planned: phases 157 (fault injection, a soak, independent file checks, a qualification report), 158 (focus through the night), 159 and 160 (QHY and Player One cameras), and 149.6 (RGB on a mono camera); releases now come as milestones, 3.4 reliability, 3.5 planetary, 3.6 hardware, 3.7 science, then 4.0, with deep sky after 4.0. And phase 156: an unattended test run under a real sky. It skips targets outside your horizon limits, records failures and moves on, stops on clouds, a lost target or a stalled device, and parks at the end; then it marks each clear-night checklist item passed, failed or skipped, and hands the night's results to Claude Code on this PC, which writes up its findings and opens a draft pull request |
| 3.3.10 | 153.0 | Nothing changes on screen. The camera, focuser, mount link and frame pipeline now live in one application core that a test can build without a window, and a new test runs connect, focus and record against the emulators in groups. Planned for phase 156: tests in groups run for whatever you are observing, and in the emulator every group on a synthetic sky time |
| 3.3.11 | 153.1 | Nothing changes on screen. Autofocus's wiring (the press-twice when it is not ready, waiting for auto-exposure, the Moon's fine pass, its messages) moved out of the main program into a controller with its own tests |
| 3.3.12 | 153.2 | Nothing changes on screen. Recording's wiring (starting, the one way a run stops, the quality gate, the disk, limit and derotation stops, and whether a finished run is auto-stacked) moved into a controller with its own tests |
| 3.3.13 | 153.3 | Nothing changes on screen. A sequence of runs (`[RUNS]`) is driven by a controller with its own tests: when to focus and record, each run noted, the seeing hold and the Jupiter deferral announced, and the ranked list at the end |
| 3.3.14 | 161 plan, 161.0a to 161.3 | The focuser no longer moves from a position it could not read (a failed read used to count as step 0), and no single command travels further than `FocuserMaxTravelSteps` (12,000 by default): a longer one is refused and the focus status line says why, and GO TO asks for a second press. A second key press during a move adds to where that move ends. Autofocus checks that every move was accepted and arrived, stops the motor when one fails, and says "Aborted" for an abort. A stop cannot be overtaken: once STOP, an abort or the emergency stop has been pressed, no move of a running sweep can start, and the panel's STOP now ends a sweep. `Ctrl`+click on AUTO FOCUS runs CALIBRATE FOCUS, which measures the knob's slack, how well a position repeats, and the focal-plane travel of one step (so the focus zone in steps), and appends them to `focus_calibration.ini`. Focuser moves now go past by `FocuserOvershootSteps` (1,500 by default) before coming back, apart from the backlash figure, so an unmeasured backlash no longer leaves the mirror inside the knob's slack. The preview can no longer step back to an older frame when the camera pauses, and autofocus only counts a measurement from a frame taken after the focuser had settled. Auto-exposure, which already settled before a sweep and was held through it, now also gets a turn between the coarse sweep and the fine pass, at the coarse focus, so an exposure set on a defocused disc cannot clip the focused one. With it, the plan for phase 161 from a first-principles review of the focuser and autofocus. |
| 3.3.15 | 157.0 | A camera that stops sending for 15 s (or five frames' worth on a long exposure) now ends the recording and says so; it used to leave a time-limited run open for ever. Behind it, the emulator can be told to fail (`RADUK_EMU_FAULT`: a focuser stall, a camera drop short or for good, a GoTo that never arrives), and a new test checks the app's safe answer to each |
| 3.3.16 | 157.0b | A GoTo still slewing after 3 minutes is stopped and reported, instead of showing SLEWING for ever; a survey whose slew does not finish stops rather than solving in the wrong place |
| 3.3.17 | Testing | Nothing changes in the app. `docs/TESTING.md` is the one guide to testing it: the bench tests, Dash tested in a browser with Playwright (offline, and live against the running app, on a desktop and a phone-sized screen), the scenarios, and the sky. Every control at the telescope is to be reachable from Dash and tested through it, and the tests run by themselves so Claude only reviews their results. The first Dash test found that Dash asks the internet for a weather forecast, owed as 151.4 |
| 3.3.18 | profile per target, focus verdict | A GoTo or an ALIGN now switches the active profile to the target's own, and makes one when there is none (`profilesega.ini` for Vega), started from the Star profile for a star, DSO for a Messier/NGC/IC object, and otherwise the profile in use, with an empty note of its own. The status bar's `[name]`, the OUTPUT tab's profile and its notes therefore follow what the scope is pointed at; before, a GoTo to Vega kept Jupiter's. A lunar feature uses the Moon's profile. Profiles carry the camera they were made for (EDIT → Camera, offered the connected camera; blank means any), and a target with profiles for two cameras gets the one for the camera connected. Under the histogram, SHARP / PK / AV is replaced by a focus verdict: FOCUSED, SOFT or OUT against the live sharpness just after the last successful autofocus on this target, the figure as a percentage of that, and RUN AF when there is no reference yet. |
| 3.3.19 | 157.1, 157.2 | Nothing changes in the app. Every build now writes SER and FITS test recordings with the app's own writers and reads them back with readers that share none of its code (astropy for FITS, a SER reader written from the specification), checking every pixel, the header, the frame count against the file size, the time cards and the timestamps, and a SER from a run that crashed mid-recording. `tests
| 3.3.20 | 157.0c | PLANET LOCK and `[CENTROID]` on a small ROI now work after a GoTo. On the Star profile's 640x480 a GoTo's pointing error left the star at the frame's edge, calibration refused it, and the first soak made 0 locks in 7. The sequence now switches to the whole sensor to find, calibrate and centre, then goes back to the profile's frame centred on the target once locked; also when the sequence ends any other way, and right before a recording starts, so a wide frame is never recorded. rig.ini `AcquireWide` (on), `AcquireWideMaxW`/`AcquireWideMaxH` (0: whole sensor). Dash's ROI row says `WIDE` while it lasts. A RESET part way through a sequence now ends it: it used to leave the sequence marked as running until the next acquire. Dash's older telemetry strip (TARGET, GAIN, ROI, ...) now shows: a misspelt flag had kept it hidden since the first release. A 30-minute soak made 4 locks in 4 cycles, none refused. The frame no longer changes during an autofocus sweep: `[RUNS]` waits for acquisition to end before its first sweep or run, and a lock that arrives mid-sweep goes back to the profile's frame when the sweep ends. The first 4-hour soak found 28 sweeps in 30 with the frame changed part way through. |
un-soak.ps1` runs the emulator for hours through GoTo, lock, autofocus and runs, and fails on a leak (handles, memory, threads), a timestamp that does not move forward, or a frame lost without a reason. In the emulator, a GoTo to a star the emulator does not know by name (Kochab, Pherkad) now shows a star instead of Jupiter, and a star well out of focus is the doughnut an SCT makes, bright enough to find and focus on, where it used to fade to nothing; Mars has its dark markings and a south polar cap and turns at its own rate; Mercury, Venus and Mars are drawn at tonight's phase, lit from the Sun's side, so Venus is a crescent when it is one; and Mercury, Uranus and Neptune are drawn as themselves |
| 3.3.21 | 162 | The Moon map (`Y`). A project maps the whole Moon by quadrant and section, sized so a section fits the frame at any camera angle (5 x 5 a quadrant, 88 sections, on this rig's full sensor), and fills in over as many nights as it takes: green is captured, amber is wanted and in sunlight now. START (`Ctrl+Shift+Y`) captures every wanted section in sunlight in turn, with the slew, PLANET LOCK on the surface, autofocus and RECORD the app already had; GOTO and RECORD do one by hand. When every section is green the project says READY FOR MOSAIC and lists the files, with the light each was taken in, for a stitching program. Dash has the same map under MOON MAP. rig.ini `MoonMapSectionsPerSide`, `MoonMapLock`, `MoonMapRefocusEvery`, `MoonMapSettleSec`. Not yet run on the Moon: the bench tests, the scenario and the Dash test pass in the emulator. |
| 3.3.22 | 157.3 | At connect, the session log now names each device: an `Identity:` line with model, firmware, SDK and serial for the camera, the focuser and the mount (the EAF's firmware, the NexStar hand control's version; ZWO cameras do not report a firmware version, so it reads "not reported"). `docs/QUALIFICATION.md` lists the configurations actually run, with measured figures only, each with its date and source. So far: the ASI678MC (SDK 1.41), Celestron 8SE and EAF (SDK 1.7.7) on 2026-11-07, where three Uranus runs held 51.1 and 37.0 fps (exposure-limited) with no frame dropped and no gap in 20,374 frames; and the emulator's write path and soaks. The camera's full-sensor rate over USB, autofocus repeatability, pointing error and firmware versions are marked not yet measured. |
| 3.3.23 | 162b | The Moon map has buttons: MOON on the left rail, under GOTO, and MOON MAP beside GOTO SELECTED on the GoTo panel. Before, only `Y` and the command palette opened it. The rail's buttons are 50 px tall instead of 56, so eleven fit. |
| 3.3.24 | 163 | A night plan for planets and stars, on the GoTo panel's Tonight tab. Tick targets and press PLAN TONIGHT: each gets one visit while it is in GOOD (45-60 degrees) or PRIME (60 and up), PRIME first, worked out from its computed position over the night, with time to slew (from where the tube will be), lock and focus before it, never overlapping another visit or a pass ticked on the Passes tab. The plan says when and why for each target, and why any was left out. RUN TONIGHT takes them in turn: GoTo with the target's profile, PLANET LOCK, then RUNS; it moves on when the runs are done or the visit's time is up. PAUSE holds the plan, to stay longer on a target or change the ticks; CONTINUE plans what is left again from now. No lock in 5 minutes skips a target; STOP TONIGHT, the emergency stop, or a person stopping the runs stops the plan. Never within 30 degrees of a risen Sun. Dash has the same controls under NIGHT PLAN. rig.ini `NightPlanVisitMin`, `NightPlanMinVisitMin`, `NightPlanSettleSec`, `NightPlanLockSec`, `NightPlanFocusSec`, `NightPlanSunMaxDeg`, `NightPlanSunAvoidDeg`, `NightPlanPassMarginSec`, `NightPlanHours`. Not yet tried on the sky. |
| 3.3.25 | 157.0 (camera replug) | A camera whose USB cable is pulled and plugged back in now comes back by itself, at the format, gain and exposure it had. Before, the capture loop retried a stop and start on the old connection every second, which cannot revive an unplugged ZWO camera: its handle is dead. Now it closes it, finds the same camera again by model and serial (it may come back under a new ID), opens it and replays every setting. The emulator's camera now dies on an unplug the way the SDK's does, so `fault_injection camera-blip` proves the re-open; `camera_replug` tests the replay. Clear-night item 61 checks it on the real camera. |
| 3.3.26 | 154.0a | Dash without the access token can watch and stop, nothing else. With `WsLanOpen=1`, a device on the home network could connect with no token and send every command, and nothing checked which web page opened the connection, so any page in any browser on the network could try to drive the mount. Now a tokenless client gets the telemetry and the preview and may send only STOP (mount, recording, autofocus, the Moon map, the night plan); anything else is refused, and Dash says to enter the token. A browser page from the internet is not admitted at all. With the token, nothing changes. Also in this release: the plans from the 2026-11-17 review (157.0d, 157.0e, Phase 164, the assistant's advise-only rule). |
| 3.3.27 | 157.0d | A disk that falls behind during a recording is now said while it happens: the first frame the write buffer cannot take puts "Frames dropped: the disk is not keeping up with the camera" on the bar, once a run, and the run goes on. Before, it was said only at the end, as "reduce USB BW or exposure", which blamed the wrong thing: these drops are the disk's, and USB drops are counted separately in the run's record. Closing the app while recording ends the run through the same code as every other stop, so the SER's header counts its frames, the observation record is written, and nothing is stacked. In the emulator, `RADUK_EMU_FAULT=disk-slow@T+D` makes every write take 200 ms for D seconds from T seconds into each run. `fault_injection` has three new groups: `disk-slow-fits` (a 60-frame run loses nothing), `disk-slow-overflow` (74 frames lost, all 74 counted, 0 gaps unexplained) and `quit-mid-run`. |
| 3.3.29 | 162c | The Moon map is one long project. Opening it always carries on with the project you are working on, which is now remembered (`moonmaps\active.txt`) instead of guessed from the newest file, and the line under its name says which night of it tonight is, how many sections are captured and how many are ready now. The main row is only what a night needs: GOTO, MARK, CLEAR, START. NEW PROJECT, at the top, asks first when the current map holds captures (START NEW MAP or KEEP GOING); the old map goes to the archive. The arrows beside it show earlier maps without making them current: on an archived map START, GOTO, MARK and CLEAR are refused, and BACK or closing the map returns. Dash's NEW PROJECT asks the same, and its PREV and NEXT are gone, since Dash always shows the current map. Gated by `moon_map_run` section 11 and `tests/scenarios/moon-map-resume.scn`. |
| 3.3.30 | 162d | The Moon map knows every named place on the Moon: the IAU/USGS gazetteer, 9087 adopted names with their size and what each name honours, is kept in `data\moon_gazetteer.csv`. Each section big enough on screen shows its largest feature whose name fits whole (named craters before lettered ones), and picking a section lists its five largest. Also kept: NASA's LRO WAC map of the whole Moon (`data\moon_wac_4k.png`, 4096 x 2048 grey, from the SVS CGI Moon Kit), which 162e will draw under the grid, and a WIC image reader for it. `data\SOURCE-moon.txt` says where both came from. The section line is shorter: `NE-B4  21°N 64°E  in sunlight, Sun 17°  not captured`. Gated by `lunar_gazetteer` (33 checks: Copernicus, Tycho and Mare Crisium in the sections worked out by hand; the map the right way round) and `tests/scenarios/moon-map-names.scn`. |
| 3.3.31 | 157.0e | The focuser's position is remembered and checked. It is saved to `data\focuser_position.ini` after every completed move and when the focuser closes, and compared on every open. ZWO EAFs are reported losing their number over a power loss (reading 1000 against 13785, or 0, 2 or about 4761); when the number disagrees with the saved one by more than 5 steps, or the focuser's range changed, the bar says so with both numbers, and every absolute move is refused (GO TO, a profile's focus position, autofocus, a refocus, CALIBRATE) until you answer. Pressing AUTO FOCUS, CALIBRATE or GO TO asks: Yes puts the saved number back (EAFResetPostion; nothing moves), No keeps the focuser's number, Cancel decides later. Dash shows a POSITION IN DOUBT card in the EAF panel with both numbers and the same two answers, PUT BACK and KEEP. Relative steps (the jog buttons) still work, because a step means the same whatever the number. A focuser that stops answering is re-opened by itself, by serial, after 2 s and every 3 s, and its number judged again; nothing moves as part of it. In the emulator, `RADUK_EMU_FAULT=eaf-drop@T+D` unplugs the focuser at T s and brings it back D s later at 4761. |
| 3.3.32 | 162e | The Moon map shows the Moon. Under the grid is tonight's Moon: NASA's LRO map lit by tonight's Sun, from the same arithmetic that decides which sections are in sunlight, so the picture and the colours cannot disagree. A captured section shows your own picture of it: a few seconds after a run (or a GOTO and RECORD) credits it, the sharpest of 24 frames spread through the recording is cropped, scaled to 256 x 256 and kept beside the project, off the thread that draws. Over the nights the map becomes your photograph of the Moon. A recording with no lit surface in it (no frame sampled above 4% of full scale) makes no picture, so cloud never leaves a black hole in the map. CLEAR takes the picture with the capture. The wheel zooms about the pointer, a drag pans, Home shows the whole Moon. An archived map is drawn fully lit. Gated by `moon_render` (18 checks: the terminator at first quarter on the central meridian, and on 88 sections the picture agrees with the map), `moon_tile` (20: the sharp frame picked over blurred ones, from a SER written by the test; empty sky makes no tile), `moon_map_run` section 12, and `tests/scenarios/moon-map-picture.scn`. |
| 3.3.33 | 165 (plan) | A plan to stop depending on Leoben for the weather. RadukCapture will fetch and score the sky itself (Open-Meteo, 7Timer, NWS), always through the offline switch, so a night at the scope no longer needs the gaming PC awake. Site and focal length come from `rig.ini`; a missing value stays missing rather than being guessed. Leoben stays available as a source, side by side for a few nights, until the readings agree. No code yet: see `docs/Phase165-Plan-Sky-Weather-Without-Leoben.md`. |
| 3.3.34 | 165.0a, 165.1 | The weather, read and fetched by RadukCapture itself, not yet switched on. `core/SkyWeather.h` reads Open-Meteo's current conditions, 7Timer's astronomy forecast and NWS alerts, and keeps Leoben's dew, wind, cloud-layer and dust thresholds in metric. A value that is missing or unreadable stays unknown: no cloud figure is not 15% cloud, and a clear night's 24 km visibility is a number (Leoben's weather broke on it). 7Timer's seeing is now read from the key 7Timer actually sends, and its wind is a class, not knots. `core/SkyWeatherClient.h` asks the three services on their own cadences through the offline switch, never without a site, sends the site rounded to about 1 km, keeps each source's last good reply, and caches them so a restart offline still has the last weather with its age. Gated by `sky_weather` (75 checks) and `sky_weather_client` (42), on replies captured for public places. 165.2 connects it to the app. |
| 3.3.35 | 165.2 | RadukCapture now fetches the weather itself. `WeatherSource=` in `rig.ini` picks `internal`, `leoben`, `both` or `off`; with it unset, a rig with a `LeobenUrl` runs on `both` and one without on `internal`. In `both`, Leoben stands in whenever the internal fetch has no fresh reading, and every 10 minutes a `WXCMP` line in the session log compares the two, for a few parity nights. Everything that used Leoben's weather now reads whichever source is chosen: the ADC's live air, the dew risk on a fade, the hourly `SEEING` line (7Timer's forecast now reaches it; Leoben's never did), the observation record, the status window's `WX` row (which now names the source) and the assistant. Nothing is fetched without a site or with `Offline=1`. Gated by `site_weather` (40 checks). |
| 3.3.36 | 165.4 | The browser dashboard shows the app's weather. Connected, its SKY CONDITIONS panel takes the reading the app uses and names the source (RadukCapture's own fetch or Leoben), with no request of its own. Not connected, it asks Open-Meteo only once a location is set (it used to ask for latitude 0, longitude 0 on every load). With `Offline=1` in the app, it asks the internet nothing at all, forecast tab and address lookups included. A value not given shows `--`. Several made-up numbers are gone: 15% cloud when a reply had none, AQI 42, transparency 8.2/10 and seeing 2.8" that never came from any source, and an imaging score of 50 with no reading. New ↻ (`weather_refresh`) asks the app to fetch now. Open-Meteo is credited under the panel. Closes 151.4. Gated by `specs/weather.spec.js` and `offline.spec.js` (Playwright, desktop and phone) and `telemetry_night`. |
| 3.3.37 | 155.4a | The app keeps a night's evidence. Through every session it records, in `logs\validation_<night>_<time>.json`, what the clear-night checklist needs to settle the constants still marked unverified: each plate solve's scale against the configured one, how sharp the real frames are by target, exposure and gain (and how many sit at the 100% cap), the seeing figure through the night, every autofocus result with the backlash it measured on that sweep and the fine pass's own figures (where it moved focus from the coarse result, its fade check, its curve, and how noisy the edge metric was at each point), and the target's brightness and clipping against the profile's exposure band. Frames during an autofocus sweep or a slew are left out. `python tools\validation_report.py logs` joins any number of nights into one report, and recommends a new value only when enough nights agree, with a confidence interval; otherwise it says what is missing. Nothing is changed by it. Gated by `validation_log` and the report's self-test on CI. |
| 3.3.38 | 156 (rules) | The rules of the unattended sky run, ahead of the run itself. New `rig.ini` limits with no defaults, so the run refuses to start until they are set: `SkyHorizon` (a horizon profile by azimuth), `SkySlewAltMax` and `SkySlewAz`. Before starting it also checks the site, an aligned mount, the camera and room on the disk, and lists every reason it will not go. Tests come in five groups (any planet, Jupiter, the Moon, a star field, tracking); a group runs only on a target it fits and with the devices it needs, and a target below your horizon or setting too soon is skipped, not failed. Through the night: a failure is recorded and passed over, a lost target fails that test, clouds hold the run and the test is tried again when the sky clears, a stalled device stops the run and parks, and it parks at the end of the dark window or the list. `python tools\sky_checklist_update.py field-results\<night>\results.json` then marks the clear-night checklist with what passed, failed or was skipped, and never from an emulator run. A group whose result needs your eye (comparing stacks, judging focus by eye) is marked COLLECTED, never PASSED; the star-field group uses your own `SkyStars` list; the run works while the Sun is below `SkyDarkSunAltDeg` (-10 by default). Gated by `sky_run` (65 checks) and the updater's self-test on CI. The run itself, through Dash, comes next. |
| 3.3.39 | 156.2a | The sky run's first group, and park. **PARK** is a new button in the mount window and in Dash: it slews to `rig.ini` `SkyParkAltAz=az:alt` and turns tracking off, with no default position, refusing (and saying why) outside the slew bounds, unaligned or with no site. Dash gets a **SKY RUN** card: start, the plan with each group's status, the step running, STOP (parks). The app runs the night itself, so a closed browser does not stop it. The **tracking group** runs on any bright target: a box change from full to a third to a sixth and back with the lock held (item 48), a 200-pixel jog re-centred within 25 s (49), and the lock made in a small box, then a calibration refused near an edge with "centre it roughly" (50). The other groups say not built yet. ESC stops the run without a park. Gated by `sky_run_controller`, `park_controller`, `sky_run`, and the Dash specs `park` and `skyrun`. |
| 3.3.40 | 156.2b | The sky run's **planet group**. On any planet in view, after the lock: autofocus from +700 and from -700 steps (item 47's repeatability, and the fine pass for item 58), a 60-second throughput recording judged on unexplained drops and the camera's own rate (item 13), and the exposure ladder at 2, 5, 10 and 15 ms with the gain chosen so the highlight sits near 70% (item 55). The gain is found by halving the camera's own range, so it works on any make. **Each checklist item now gets its own status**, in `results.json` and in `sky_checklist_update.py`, so the ladder is never marked passed because throughput was. The camera's exposure, gain and AE are put back afterwards; the run's recordings are not auto-stacked. Gated by `sky_run_controller` (61 checks), `sky_run` and the updater's self-test. |
| 3.3.41 | 168 | **RGB ALIGN fixed.** It moved blue and red apart by one and a half times the colour spread it computed, so the preview looked doubled at the scope. Blue and red now move together by exactly that spread, split around green, along the zenith's direction in the frame (rig.ini `CameraZenithAngleDeg`, default 180 as before). With an ADC fitted, it adds nothing of its own. Display only; recordings were never affected. Gated by `rgb_align`. |
| 3.3.43 | 172 (fix) | **Tracking is no longer reported as refused when the mount accepted it.** On 2026-11-21 every tracking-on command was acknowledged and the mode check right after it failed, all night, while the mount tracked; the app said "mount refused tracking" and `T` then switched tracking off. Now that case reads "tracking sent, confirming" and TRK: ? until the position poll confirms it (or reports it not running); `T` and TRACKING ask for on when the mode is unknown. The mount window says **TRK: APP (lock)** while PLANET LOCK drives the axes (it said OFF). **An Xbox controller** (Bluetooth or USB, nothing to install): stick or D-pad jog through the arrow keys' path (the lock pauses and re-centres), B is ESC, A is PLANET LOCK, X is RECORD, LB/RB the jog rate; Y (autofocus) and the triggers (focus) are off until phases 167 and 169. Gated by `tracking_confirm`, `tracking_state` and `pad_map`; plan and the night's findings in `docs/Phase172-Plan-Gamepad-And-Night-Findings.md`. |
| 3.3.44 | 167 | **Autofocus no longer keeps a result that's worse than where it began.** At the scope on 2026-11-21 it took a nearly focused Saturn out to a donut and stayed there. The check that should have caught it only stepped in once the focus score had halved, and on a disc as large as Saturn the score is still over half while the image is already turning into a donut (shown on a synthetic Saturn defocused through an SCT, `focus_donut`). Now any result a tenth or more worse is compared with the start under the same sky. If the start's half-flux diameter is a tenth better, it goes back there, whatever the edge score says. The cause of the bad sweep itself is still to be read from that night's `[AF]` lines. Gated by `focus_donut`, `af_keep` and `autofocus_saturn`. |
| 3.3.45 | 166.0, 156.2c, 166.1, 166.2, 166.3, 156.4 | **The SKY RUN window, in the app (`Shift+R`).** It shows where the run is, the step running, every reason it won't start, and the plan with each group's and each item's status, with START and STOP (STOP parks). Dash's card now mirrors it. Your rule is written down and checked: the app is the instrument, and Dash is the remote for an iPhone or iPad and the test harness. CI reads every command Dash can send and fails if one has no control in the app itself, unless an open stage owes it; none is owed now. **The weather window (`Shift+W`, 166.1):** the whole reading, in °F and mph with °C and m/s, its source and age, and ↻ REFRESH, which Dash's button now mirrors. **Dash no longer makes things up (166.3):** the NASA / EVENTS and FAA / WILDFIRE panels (fixed lists written into the page, not data), the data-source lights for sources nothing asked, the wind score's deductions written for one telescope, and the forecast's assumed 10 mph wind are gone; a calm night's wind score is now 100. **Park's state on the mount window's PARK button (166.2):** PARKING..., PARKED, PARK FAILED (with the reason) or PARK (unset); before this, only Dash showed it. **Sending a night to Claude (156.4):** `tools\sky_handoff.py` takes any night: a sky run (the checklist marked from its results), a normal imaging night, or a Dash test night with Playwright's report. It bundles the summary, log lines, recordings list, Autorun rankings and validation log, commits them on the night's own branch in a separate worktree, pushes, and starts Claude Code to write the findings and open a draft pull request. It never merges. The log gives the exact command after a sky run and when the app closes. Also fixed: the sky run's log lines said `[SKYRUN]` twice. Gated by `sky_run_view`, `weather_view`, Dash's `dash-honest.spec.js`, `command_palette`, the parity check, the bundle and hand-off self-tests (a throwaway git repo and a stand-in for Claude), and `tests/scenarios/sky-run-refused.scn`, `sky-run-window.scn` and `weather-window.scn`. |
| 3.3.47 | 172 (fix) | **PLANET LOCK no longer overshoots and gives up after a long centring.** On 2026-11-22 a lock started with Saturn 480 px off centre on the full frame: while both axes ran at their correction limits, the guider's integral term kept adding up the large error, so at the centre it was still pushing hard, carried the planet 146 px past and abandoned the lock ("corrections were making it worse"). The integral now holds still while an axis is at its limit, and works as before once near the centre, where it absorbs a tracking rate that has gone stale over a long lock. Gated by `guide_windup`, which replays that night's numbers through a model of the mount. Also: the status bar said `RAW8` whatever the bit depth; it now shows what the camera is set to and records (the files were always right). |
| 3.3.48 | 167.5 | **Autofocus no longer keeps a fit made from a fade.** At the scope on 2026-11-22 Saturn faded about fourfold in haze halfway through a sweep, and autofocus moved 2,700 steps away from a start that was already in focus. Now, when the start re-measures at under half what it read before the sweep **and** neither the outward nor the return pass found a peak (both were flat that night), the start stands and the log says `the curve was the fade`. A fade through a sweep that still peaked keeps its result, which is right (3.3.55 corrected the first version of this rule). A sweep kept only because the sky changed no longer sets the focus readout's reference, which had made a focused planet read OUT. The status bar and Dash now say **APP (lock)** while PLANET LOCK drives the mount. Gated by `af_sweep_judge`. |
| 3.3.49 | 171 | **REPORT: tell Claude what went wrong, from the app.** A **REPORT** button on the left rail (above HELP), `Ctrl+Shift+R`, or the command palette opens a small window: describe the problem and press SEND, and the window closes at once. The app saves your words, what it was doing, its windows' screenshots, the log's last 4,000 lines and your `rig.ini`, with the site, the Dash token, keys, passwords and Leoben's address removed, and hands it to Claude Code on this PC (`tools\sky_handoff.py`, its own `report/<time>` branch, screenshots never committed, a draft PR, never merged). A notice says whether it went. The rail buttons are 44 px tall (were 50) to fit it. Also written: the plans for phase 169 (manual focus, one behaviour from every control, including absolute moves dropped while the focuser moves) and 170 (auto-exposure settles on its own path). Gated by `problem_report`, `toolbar_layout`, `command_palette` and the hand-off's self-test.. **And for developing outside:** the REPORT window is now always on top (on 2026-11-22 it opened behind the always-on-top panels and seemed to do nothing), every step is logged under `[REPORT]`, and `try_branch.bat` builds a branch Claude has pushed, and goes back to master afterwards (see *Developing at the scope with Claude*). |
| 3.3.50 | 172 (fixes) | **Every log line has its time.** `[SHARP]`, `[MOTION]`, `[ADC]`, `[AF]`, `[PHEMU]` and the rest were written without one, so a night's log could not be lined up against what happened; they now start with `HH:MM:SS.mmm` like the rest. **The mutual-event fetch backs off** when IMCCE cannot be reached (it retried every minute all night offline): 30 minutes, doubling to 6 hours, and the log says when it will try again. **RGB ALIGN's label says `off`** when it is off; it used to keep showing `+0 px`. |
| 3.3.51 | 172 (fix) | **The end of a recording no longer freezes the app.** On 2026-11-22 a 1280x960 16-bit run at 114 fps (about 280 MB/s) went to a disk that could not keep up; the write buffer filled, and when the run ended the app waited, frozen, for gigabytes to reach the disk. The mount's watchdog stopped the mount, and Windows closed the app as not responding. Now, while the last frames are written, the title bar says `finishing the recording: N frames still to write, please wait`, the mount keeps tracking, and Windows does not mark the app as hung. Let it finish: closing it then loses the end of the file. If you see `Write buffer FULL` during a run, the disk is too slow for that frame size and rate: use 640, 8-bit, or a faster disk. Gated by `capture_write_fail`. |
| 3.3.52 | 172 (fix) | **A run that its disk cannot keep up with is warned before it starts.** Each run measures how fast its disk actually writes and keeps the figure per drive in `rig.ini` `[DiskSpeed]` (for example `S=95`). When a run starts that needs more than that (frame size times frame rate: 1280x960 16-bit at 114 fps is about 280 MB/s, 640x480 16-bit at 105 fps about 65 MB/s), a warning says the rate, what the disk has managed, and roughly when the write buffer will fill. The log has a `[DISK]` line for every run. The first run on a new drive only measures. Gated by `disk_budget`. |
| 3.3.53 | 173 | **RUN DARKS: tonight's darks from tonight's lights.** At the end of the night press `Ctrl+Shift+D` (or pick *Run tonight's darks* in the command palette). The first press reads the observation records of everything recorded tonight and lists the dark sets the lights need: each distinct frame size, bit depth, exposure and gain, leaving out any you already have darks for. Cap the scope and press again within a minute: it records each set (200 frames, `rig.ini` `DarkFrames`) as Dark frames into a `Darks` folder beside the lights, named for the settings, with AE off. It then puts the camera back as it was. ESC stops it. Every step is logged under `[DARKS]`. Gated by `dark_plan`. |
| 3.3.54 | 174.0 | **A focus history, so autofocus can learn.** Every autofocus sweep is written whole to `logs\focus_history.jsonl`, one line each: the conditions just before it (target, filter, exposure, gain, temperatures, altitude, seeing), every coarse position's score going out and coming back with the planet's peak brightness at each, the fine pass, the start-against-result check and the verdict. For 15 minutes after a sweep it also records where you take the focuser by hand and the sharpness you settle on: your correction is the answer a sweep is judged against. The file goes into the night bundle for Claude. Next (Phase 174 plan): a temperature model, replaying recorded sweeps to test any rule change, and an MCP server so a language model can read the history and propose changes, never move the focuser. Gated by `focus_history`. |
| 3.3.55 | 167.5 (fix) | **The autofocus fade guard, corrected.** 3.3.48 kept the start when the target had faded and the sweep's two passes disagreed; the bench showed that also discards a right result when a target fades steadily through a sweep that still peaks where focus is. It now keeps the start only when the target faded and neither pass found a peak, as on 2026-11-22. Gated by `af_sweep_judge` and `autofocus_saturn`. |
| 3.3.56 | 174.2 | **Replay: recorded focus sweeps through today's rules.** TOOLS → **Focus replay** (or `RadukCapture.exe --tool focus_replay logs\focus_history.jsonl`) lists every recorded autofocus sweep: what it chose then, what today's rules choose, and how far each is from where you settled the focuser by hand. It reports any sweep the rules would now leave further away, so a change to autofocus can be checked against your real nights before it reaches the sky. For nights before 3.3.54, `python tools\af_log_to_history.py raduk_log.prev.txt --night 20261121 --settled 23:10=168893 >> logs\focus_history.jsonl` turns the log's autofocus lines into history. On 2026-11-22's fade, today's rules keep the start (228 steps from where you settled) where the old result was 2,909 steps away. Gated by `focus_replay`. |
| 3.3.57 | 171 (fix) | **REPORT opens even where its window would not.** At the scope the REPORT button was pressed and the log said `the report window could not be shown (error 0)`. If the window does not appear now, the app logs everything about it under `[REPORT]` and opens a plain window in its place, centred on the main screen and listed in the taskbar. |
| 3.3.58 | 174.1 | **Focus against temperature.** The focus history now fits where focus settled against the focuser's temperature, for each target and filter. The fit ignores a stray bad sweep, and the app trusts it only once it has 6 sweeps over 2 nights and 2 C of range. Each autofocus now logs `[FOCUSTEMP]`: what the model predicted next to what the sweep found. Nothing acts on the model yet. Run TOOLS → **Focus replay** with the option `--temp` to see the fits. |
| 3.3.59 | 174.3 | **The focus history, for a model to read.** `tools/focus_mcp.py` is a local MCP server and needs nothing online. Claude Code, or a local model, can list sweeps, read one whole, summarise what went wrong (fade, no peak, edge, backlash), read the temperature model and run replay over the history. It can also write a proposal into `focus_proposals.md` for you to accept. It cannot move the focuser or change a setting. Connect it with `claude mcp add focus-history -- python tools/focus_mcp.py --history <logs>\\focus_history.jsonl`. |
| 3.3.60 | screens | **Full-screen windows rotate to prevent screen burn.** Every 15 minutes, each window that fills a screen (whole screen, work area or maximised) moves one screen along: left to right, the last to the first. A sky map, status board or object panel therefore never holds one picture on one panel all night. The main window with the live preview stays where it is, and a screen that has no full-screen window is never covered. A turn waits while you are dragging or resizing something, and focus returns to wherever you were typing. A display change puts the saved layout back and starts the 15 minutes again. Set the interval with `rig.ini` `[Rig] ScreenRotateMinutes` (0 turns it off). Logged under `[SCREENS]`. Gated by `screen_rotation`. |
| 3.3.61 | 169.1 | **A focus move sent while the focuser is moving is no longer dropped.** At the scope, typing a position (or a GoTo loading a profile) while the focuser was still travelling did nothing: the EAF refuses a move while it moves, and only the log said so (`EAFMove(...) failed: 5`). Now the newest command wins. The move in flight is stopped, the motor comes to rest, and the new move goes out, logged as `move to N replaces the move in flight to M`. Pressing `F` again mid-move was hit by the same refusal; two presses now land at the sum of both steps. Gated by `focus_replace`. |
| 3.3.62 | 169.1 | **The keyboard focuses inward.** `F` and `Shift+F` only ever stepped outward, and the `+`/`-` and `[`/`]` keys the Help described did nothing. Now `+` (or `=`, or the numpad's `+`) and `-` step out and in by the profile's fine step, and `]` and `[` by its coarse step. They are in the command palette too, and ask twice there like every focuser command. A text box keeps the characters, so typing a position never moves the focuser. `Ctrl+[`/`Ctrl+]` is still the satellite nudge. |
| 3.3.63 | 167.5 (fix) | **Autofocus keeps a good fit when the target fades and focus is near the end of the sweep.** CI showed the 3.3.55 fade guard sending a correct sweep back to a start 2,500 steps off. The target had faded to under half, and focus sat so close to one end that neither pass could show a peak. Yet both passes swung twelvefold and rose together by position, which is focus, not fade. The start now stands only when, in addition, the two passes do not agree. Agreeing means each swings 1.3x or more and their correlation is 0.7 or more. The night of 2026-11-22 still keeps its start: its return pass was flat. Gated by `af_sweep_judge`, which holds both sweeps' own numbers. |
| 3.3.64 | 172 (finding 11) | **PLANET LOCK after ALIGN in about 11 s, not 36.** A sync, or a GoTo, changes the mount's tracking rates but not how the image moves for each axis: the camera rides the tube, and the azimuth's shrink with altitude is already corrected. So a lock now keeps the last calibration's response. It re-measures the rates, checks each axis still turns the same way, and measures the drift once. It calibrates in full when there is no calibration, the frame size changed, an axis turned the other way, or the calibration is over 4 hours old. A failure clears the kept calibration, so the next press calibrates in full. Logged as `[CAL] quick: ...` or `[CAL] full calibration: <reason>`. `rig.ini` `QuickRecalibrate=0` turns it off. Gated by `geometry_reuse` and `tracking_emulator`. |
| 3.3.65 | 172 (finding 4) | **PLANET LOCK keeps up with the target over a long lock.** Alt-az tracking rates change as a planet crosses the sky. The guider used to carry the whole change in its integral term (+9"/s after 80 minutes on 2026-11-22), so a jump started from a large integral, and a long enough lock would hit its limit and sit off centre. Now, when the lock has been calm for a minute, the integral moves into the base rate. The motor command doesn't change, and the integral starts again with full headroom. Logged as `[GUIDE] az base rate follows the lock: A -> B`. Gated by `rate_fold`. |
| 3.3.66 | 170.0 | **AE moves a setting back onto its path at the same brightness.** AE has one path through exposure and gain: gain to the HCG floor, exposure to its knee (20 ms), then gain, and so on. It only walked that path when the brightness was wrong. A setting off the path, from a profile or a hand change, stayed put once the planet was bright enough; Now, when the brightness is right and nothing is recording or focusing, AE slides along its path at the same light, at most a stop a step, and logs `AE: = rebalance, same light: ...`. For example, 25 ms at gain 230 on the default ladder becomes 20 ms at gain 249. (Correction, 3.3.69: Saturn's profile carries an exposure band of 8 to 25 ms, which makes 25 ms at gain 230 the right point on Saturn's path, so this does not change it; see 3.3.69.) Autofocus waits for it to finish. Gated by `ae_rebalance`. |
| 3.3.67 | 169.1 | **The focuser panel says when a move replaced one in flight.** Since 3.3.61 a focus move sent while the focuser is travelling stops that move and replaces it, but only the log said so. Now the panel's status line does too: GO TO shows `Focuser: replaced the move in flight to N`, and a step button shows `added to the move in flight (it was going to N)`. |
| 3.3.68 | 172 (finding 5) | **What is moving the guide error?** `python tools/guide_report.py raduk_log.txt --from 19:30 --to 20:30` reads PLANET LOCK's `[GUIDE]` lines and, for each axis of each locked stretch, reports the error (RMS, worst), how it correlates with itself 2 to 6 s later, any steady swing period, and how hard the loop leans. It reads those as SEEING (the error is close to random from one line to the next), LOOP (a steady swing that the loop itself is driving, so that axis's gain wants softening), or a slow wander (a rate). It is a reading of the marks, not a proof, and it says so. |
| 3.3.69 | 170 (correction) | **Why Saturn recorded at 25 ms: the profile's exposure band, not AE.** The 3.3.66 entry said AE would now take Saturn's 25 ms at gain 230 to 20 ms at gain 249. It does not. Saturn's profile carries an exposure band of 8 to 25 ms (`[exposure_band]` in `saturn.ini`), and inside a band AE uses exposure up to the ceiling before it adds gain, so 25 ms at gain 230 is exactly where that ladder puts it. The rebalance still applies to settings off their own path, but this was not one. The 25 ms ceiling is a starting value from amateur practice, never measured on this rig. For shorter exposures on Saturn, lower `ceiling_ms` in `saturn.ini` (more frames and more frozen seeing, at the cost of more gain and noise), or run the exposure ladder (clear-night item 55) to measure where detail peaks. |
| 3.3.70 | 172 (finding 3) | **SEEING says when focus is off.** The seeing score compares each frame with the best of the last 10 seconds, so a blurred but steady disc reads near 10. It showed 9.6/10 in green through haze on 2026-11-22. While the focus readout says SOFT or OUT, the line now reads `SEEING 9.6  focus OUT` in amber. The number is unchanged and the capture gate still uses it, but it no longer looks like good news when the disc is out of focus. Gated by `seeing_display`. |
| 3.3.71 | 172 (finding 5) | **`guide_report.py` says why it found nothing.** When no locked stretch turns up it names the reason: no `[GUIDE]` lines in the file (try the other log; each launch moves the last run to `raduk_log.prev.txt`), lines in a format it can't read (it shows one), every line outside `--from`/`--to` (it says when the guide lines actually run), or no LOCKED stage among them (it lists the stages it saw). |
| 3.3.72 | logs | **Every run's log is kept by date.** Each launch used to move the last run's log to `raduk_log.prev.txt`, replacing the one before, so a night survived a single restart. The 2026-11-22 night was lost that way before `guide_report.py` could read it. Now the outgoing log is also copied into `logs\history\`, named for when that run ended (e.g. `raduk_log_20261122-031005.txt`), and the newest 30 runs are kept. `raduk_log.prev.txt` works as before. Point any tool at a night's file there, e.g. `python tools\guide_report.py logs\history\raduk_log_20261122-031005.txt`. Gated by `log_archive` and `crash_diag`. |
| 3.3.73 | 172 (finding 5) | **`guide_report.py` allows for the guider's deadband.** Under 0.6" of total error PLANET LOCK sends no proportional correction, only the integral. Lines inside that band made the loop look weak: 0.10 /s on altitude in the owner's 2026-11-23 run, against the loop's real 0.3. The report now gives the share of lines inside the deadband, takes the loop's lean only from the lines outside it, and reads a slow wander mostly inside the band as the deadband working as designed. |
| 3.3.74 | 171 (fix) | **REPORT opens.** The window closed itself the instant it appeared: its text box shared an internal id with the CANCEL button, so putting the cursor in the box counted as pressing CANCEL. The controls have their own ids now, and only a real click on SEND or CANCEL acts. Every REPORT press since 3.3.48 had this. Gated by `report_dialog`. |
| 3.3.75 | rig setup | **The Rig setup drawing says what each mark is.** At the scope the green line was labelled "scope". It reads as where the scope stands, but it is where the tube points, so a correct setup looked wrong. Now the dot in the middle is labelled "scope", the green line reads "facing 121° (any height)" (the plan shows the direction only, so the line is full length at any altitude; the sky map shows height), "you" sits halfway along its own line instead of on top of the compass letter, and the clipped three-line note above the fields is one wrapping note that says what the white and green lines are. |
| 3.3.76 | alignment | **A stale alignment is caught.** On 2026-11-23 the hand controller was still aligned from an earlier setup. The app took its word, and four GoTos reported complete while the tube pointed at the horizon. Now three things flag it. At startup, a mount that was already aligned gets a notice, and the readiness check lists it to confirm by hand. And 20 seconds after a GoTo to a planet or the Moon, if nothing is in the frame, a notice says the alignment is probably stale; a second miss in a row says it is almost certainly so. Logged under `[ALIGN]` and `[GOTO]`. Gated by `goto_miss`. |
| 3.3.77 | 113 (the owner's direction, 2026-11-24) | **`[RUNS]` starts from what you set up.** Pressing RUNS means the target is centred and in focus, so that moment is the baseline for the whole sequence: the focuser position, sharpness, focuser temperature, altitude, the target's spot in the frame, exposure and gain, logged as `[RUNS] baseline`. No sweep before run 1. Each refocus is centred on the baseline, not wherever the focuser has wandered, and a sweep that fails or ends more than `RunsFocusMaxDrift` (2000) steps away sends the focuser back to the baseline before the next run, as on 2026-11-23 when a sweep kept a "success" 11,000 steps from focus. Every run gets a line against the baseline: focus steps, sharpness as a share of it, temperature, altitude, target offset, exposure and gain. The focus readout also takes its reference from your focus at the press. The night plan's sequences are unchanged. |
| 3.3.78 | 108 (the owner's direction, 2026-11-24) | **RECORD shows the limit it will really stop at.** With `[DEROT]` set to `STOP`, or in a sequence, a recording ends at the derotation window whatever OUTPUT says. Pressing RECORD now works that out first: when the window comes first, OUTPUT's frame limit becomes the window times the frame rate (100000 asked, a 2:43 window at 300 fps: 48900), or a time limit becomes the window, so the frame count and the countdown are right from the start. The log says `[DEROT] limit for this recording: 48900 frames, not 100000`. Your own figure comes back when the recording ends, and a profile SAVE during it keeps your figure. |
| 3.3.79 | 172 (the owner's report, 2026-11-24) | **A small focus step stays small, and every focus move is in the log.** The owner pressed for 10 steps in and the image went entirely out of focus; nothing in the log said why, because a manual step that succeeded wrote nothing. A hand step (the panel's arrows, `+`/`-`/`[`/`]`, Dash) now plans from what the motor is actually doing: added to the move in flight only when the focuser itself says it is moving, or a one-sided move's second leg is still to come; otherwise from the position read at that moment, and a target left over from an earlier command is ignored and said to be. Every hand step logs `[EAFFocuser] hand step -10: at 170933, from 170933 -> 170923`, and every other move except a sweep's own logs `move to N from M`, including the one a profile makes when a GoTo applies it. |
| 3.3.80 | 157 (the owner's report, 2026-11-24) | **STOP never freezes the app, and the panel says FLUSHING.** Stopping with the RAM buffer nearly full froze the window again: STOP waited on the window thread for every frame still in memory to reach the disk, with only the title bar saying so. STOP now returns at once. No new frames are taken, the frames already in RAM go on being written in the background, and the capture panel's status line reads `FLUSHING  15,000 frames  25%  ~0:45 left` while the RECORD button reads FLUSHING TO DISK in amber. A RECORD press meanwhile is refused with a notice, and a `[RUNS]` sequence waits for it before the next sweep or run. When the last frame is written the file is closed as before and a notice says *Recording written to disk*. Leaving the app still waits for the flush, so nothing in RAM is lost. |
| 3.3.81 | 172 (the owner's direction, 2026-11-24) | **The FOCUSER panel says what it does.** The step buttons were two rows mixed by size (5000 and 100 on one, 1000 and 10 on the other) labelled with chevrons, and the box between them looked like the position but was GO TO's target, copied from the position whenever it was not being typed in, so GO TO could send a number nobody had entered. Now: a state line under the position (`AT REST`, `MOVING`, `POSITION NOT TRUSTED`); one row of steps in order, each with its number (`−5000 … −10 STOP +10 … +5000`), with IN and OUT named; MOVE TO beside its own GO TO, empty until typed in; and a `Last:` line after every press saying where it moved from and to, or why it did not move. |
| 3.3.82 | the owner's request, 2026-11-24 | **Temperatures in Celsius and Fahrenheit.** The focuser's TEMP (`17.0°C / 62.6°F`), the status bar's sensor and EAF readings, the temperature chart's CAM and FOC labels, STATUS's AIR row, and Dash's sensor, EAF and weather temperatures (current, forecast highs and lows, the hourly table and the sky history) all show both units. Logs and files stay in Celsius. Also fixed in Dash: the sky history converted the forecast's temperature and dew point to Fahrenheit a second time, so a 60 °F night was recorded as about 140. |
| 3.3.83 | the owner's request, 2026-11-24 | **A clock on the main window and the target panel.** The status bar and the target panel (the one showing Saturn for the room) show the local time with seconds and the UTC time beside it, for example `21:43:07  ·  04:43 UTC`. Local is what people go by; UTC is what the log, the event times and every observation record use. The target panel updates it once a second. |
| 3.3.84 | 172 (the owner's report, 2026-11-24) | **PLANET LOCK holds through the meridian.** Saturn was centred, in focus and locked, and nine seconds later the lock was abandoned as "corrections were making it worse". It was about 15 minutes from the meridian, where a planet's altitude rate falls through zero and changes sign. The guider never lets an axis reverse (a reversal costs backlash), so with the altitude rate at -3.19 "/s it could not command the small rate the other way that the planet now needed; the correction sat at its cap while the planet drifted off. An axis moving slower than 5 "/s may now reverse: near zero the sky reverses it anyway. Faster axes are still never reversed. |
| 3.3.85 | 157 (the owner's report, 2026-11-24) | **CENTROID and PLANET LOCK no longer make the planet look out of focus.** To find and calibrate, acquisition reads the whole sensor (3840x2160) instead of the profile's frame (640x480), and at FIT the preview drew six times the area in the same window: the planet shrank to a third of its size and its detail averaged away, which looked exactly like defocus with the focuser never moving. While acquisition has the frame widened, the preview now keeps the scale and view it had on the small frame, so the picture does not change; the camera still reads wide for the tracker, and FIT goes back to normal when the frame is restored (locked, stopped, or a recording starting). |
| 3.3.86 | the owner's report, 2026-11-24 | **The status bar and the temperature chart no longer overlap.** Adding the clock and Fahrenheit made the status bar's fields run into each other (the EAF field drew over the mount's RA) and the temperature chart's CAM and FOC labels draw over each other. Each status-bar field is now measured; the camera and focuser temperatures are one field, `CAM 22.0°C 71.6°F   FOC 16.0°C 60.8°F`, and the EAF field is just its position; when the window is too narrow for everything, the least important fields drop out whole (resolution first, then the profile and a zero DROPS, then temperatures, the EAF and the mount), never overlapping. The temperature chart's labels are now a colour key, CAM and FOC, without the values, which are in the status bar. |
| 3.3.87 | 175 (plan) | Nothing changes in the app. The plan for holding PLANET LOCK through the meridian is written: the lock's base rate will be computed from the target's position every half second, as satellite tracking already does, instead of measured once at calibration. |
| 3.3.88 | 175.0 | **PLANET LOCK's tracking rate comes from the sky.** The lock used to measure the mount's tracking rate once, during calibration, and hold it. On 2026-11-24 that went wrong before the meridian was even reached: calibration measured Saturn's altitude rate as +1.3 "/s, and its "drift taken out" step, working through a poor calibration (axes 74 degrees apart), turned it into -3.19 "/s, the wrong sign. Now, every half second, the base rate for each axis is computed from where the mount is pointing and the site's latitude, the way satellite tracking already works, so it is right wherever the tube points and passes through zero at the meridian on its own. The guider only corrects what the model cannot know, and what it learns is kept on top of the model. The log says `[GUIDE] base rates from the sky model` with both figures after each calibration. rig.ini `LockFeedForward=0` goes back to the measured rate; with no site set, the measured rate is used. |
| 3.3.89 | 175.1-175.5 | **The rest of PLANET LOCK through the meridian.** When guiding gives up and hands tracking back, both axes' stops now go out and are confirmed before the hand control is told to track: before, the tracking command could go first, a stop then switched an axis's tracking off, and the panel said TRACKING while the mount's Dec walked away (2026-11-24). At the moment the sky model says the altitude axis reverses, the guider's integral is held for a few seconds (`LockReversalHoldSec`, 3) so the gears' slack is not taken for a tracking error. Above `LockZenithLockoutDeg` (87 degrees) the lock stops making image corrections and lets the sky model's rates carry the mount, and Tonight's list marks a target that passes that high as `ZENITH`. The centroid was tested for the bias a sky gradient or a turning ringed planet could cause, and has none. |
| 3.3.90 | 175.1, 175.4 | **The app checks that the mount really tracks after a hand-back.** For a minute after PLANET LOCK hands tracking back to the hand control, the app watches the mount's own RA/Dec. A tracking mount holds them to a few arcseconds; if they move more than 30" the bar says so (*The mount is moving after tracking was handed back: press STOP, then turn tracking on at the hand control*) and the log records how far. On 2026-11-24 that would have fired about 20 s after the lock gave up. FOLLOW was also tested through a simulated meridian crossing, with the tracking 5 "/s off and reversing, the backlash jump and a three-frame delay on window moves: it kept the planet at least 178 px inside a 640x480 window throughout. |
| 3.3.91 | 174 (2026-11-23's false SUCCESS) | **Autofocus no longer reports SUCCESS without finding focus.** On 2026-11-23 a sweep saw a peak on its outward pass only, the fine pass could not bracket focus twice, and the routine kept the one-sided peak and reported SUCCESS (+0.4%) about 11,000 steps from focus. Now, when the fine pass gives no result, the coarse peak is kept only if both passes of the sweep saw it; otherwise the sweep fails with *Focus not found*, the focuser goes back to where it started, and a sequence counts it as a failed sweep. |
| 3.3.92 | the owner's request, 2026-11-28 | **A GoTo no longer moves the focuser.** A GoTo loads the target's profile, and the profile used to drive the focuser to its saved position: a number from whichever night it was saved (on 2026-11-23, Saturn's was 168,665 and the Moon's 179,746, against a real focus near 170,923). On this train every planet, the Moon and the stars focus at the same place, so the jump only ever took a focused rig out of focus. A GoTo now applies the profile's camera settings, frame and tracking mode and leaves the focuser where it is; the log says `focuser left at N`. LOAD on a profile still moves the focuser to its saved position. rig.ini `GoToMovesFocuser=1` brings the old behaviour back. |
| 3.3.93 | 176 (plan) | Nothing changes in the app. The plan for GoTos that are still right hours after an ALIGN is written: a record of every GoTo and sync first, then precession to the date, a pointing model fitted in the mount's own alt/az from several aligns, and a check of the hand control's clock and site. |
| 3.3.173 | 186.1a | **Retro-record: save what already happened.** Set `rig.ini` `RetroSeconds` (for example 60) and the app keeps every frame of the last seconds in RAM, sized from what the camera sends and at most `RetroRamPercent` (25%) of the RAM free. `Ctrl+Shift+K` (or *Keep the last seconds* in the command palette) saves them to `<target>_retro_<time>.ser` in the captures folder, each frame with its own timestamp, on a thread of its own; a recording carries on untouched. While it saves, new frames are not kept. Off by default. Not yet sky tested. |
| 3.3.172 | 197.0 | **USB telemetry under CAMERA.** The blank space under the CAMERA section now shows every USB device: what it is (camera, focuser, mount, drive, keyboard, mouse), the speed it actually negotiated (USB3 5G, USB2 480M...), where it is plugged in (controller C1 or C2, any hubs, the port), and the driver that controls it, with `open in RadukCapture` for the camera, focuser and mount the app is using. It updates within a second of plugging or unplugging something. A line at the top gives one piece of advice, for example "The camera shares a controller with the S: drive: move one of them to a port on controller C1." **Software cannot measure electrical noise**, so the flags are stand-ins, and say so: two busy devices on one controller or hub, a USB3 camera running at USB2, the camera's stream against its link and USB %, dropped frames that line up with disk writes, a device dropping off the bus, and what Windows itself reports (a problem code, an over-current or low-power port). Every device, plug, unplug, change and advice is written to the log (`[USB]`) and to `telemetry.db` (tables `usb_device` and `usb_event`; a database from 3.3.159 gets them the first time it opens). **The emulator never writes to telemetry.db**; it still lists the PC's real USB devices. Gated by `usb_telemetry`; **not yet rig tested**. |
| 3.3.171 | 196.0 fix (the owner's first import, 2026-12-05) | **The telemetry importer finds captures wherever they were written.** The first import on StarMachine found only one real-rig night, because it searched just `D:\RadukCapture\captures` and older nights were saved elsewhere. Now every recording named in a real-rig session log is looked for where the log says it was written (any drive or folder, under its WinJUPOS name too). One whose sidecars are gone still becomes a run from the log alone, with its time, frames, drops and length. The summary lists how many recordings the logs name and the folders they went to. Skipped focus and pointing rows now say whether they fell in an emulator session or in no session log. `--captures` (repeatable) still adds folders by hand, e.g. `--captures D:\RadukCapture\captures --captures S:\Captures`. A capture folder on a different drive from the data root no longer stops the import with "path is on mount 'S:'": its rows are named by full path. Recordings in a `Darks` folder (or named `Dark_...`) are stored with frame type Dark and left out of the sky-night count, including ones an earlier import stored untyped. Folders that differ only in letter case (`s:\captures`, `S:\Captures`) are listed once. Gated by `telemetry_import.py --self-test`. |
| 3.3.168 | 183.7, 183.2a | **Recordings can move to a bigger, slower drive on their own, checked before anything is deleted.** Set `ArchiveFolder` in `rig.ini` to a folder on your big drive (on StarMachine, a folder on S:) and keep capturing to the fast drive. Once a minute, while nothing is recording and the write buffer is empty, recordings older than `ArchiveAfterMinutes` (30) are copied to the same place under the archive folder, read back from both drives and compared (size, a 64-bit hash, and for a SER its frame count), and only then deleted from the fast drive. Starting a recording pauses the mover within a fraction of a second; a plain copy picks up where it left off. A file already in the archive with the same name but different contents is reported and left alone. `ArchiveKeep=best 25` keeps the best 25% of each SER (ranked by the quick-look stacker's score) as `<name>_best25.ser` plus `<name>_best25_stack.fits`, a 16-bit stack of them, and deletes the full recording; a SER it cannot rank (short, cloud-out, no clear disc) is kept whole. The default, `ArchiveKeep=all`, keeps every frame. Every action is a line in `RadukCapture-mover-ledger.csv` in the archive folder and an `[ARCHIVE]` line in the log. `--tool tier_move <fast> <slow> [--keep ...] [--dry-run]` runs one pass by hand. Not yet tested on the rig. Gated by `tier_mover`. **QUICK STACK's engine (183.2a):** `--tool quick_stack <file.ser> --percent 25` ranks every frame of a finished SER, lines the best 25% up on the best frame to a fraction of a pixel (by the disc, then correlation; correlation alone for the Moon or Sun filling the frame) and writes a 16-bit FITS stack, a CSV of every frame and a preview. **QUICK STACK in PLAY (183.2b):** the PLAY window's QUICK STACK button (or `Q`) does the same while you keep looking, shows `STACKING n%`, then shows the stack (`V` switches back to the frames) and saves it beside the recording, with your master dark applied when it matches; `QuickStackPercent` in `rig.ini` (25). Gated by `quick_stack`. |
| 3.3.166 | rescore follow-up | Nothing changes in the app. The October report links the 2026-12-05 rescore; the rescore notes that phase 183.1 made the live stack 16-bit with sub-pixel shifts, wavelets and SAVE (written, untested); the wiki comparison's live-stacking row says the same. |
| 3.3.164 | code of conduct | Nothing changes in the app. The repository gains `CODE_OF_CONDUCT.md` (the Contributor Covenant 2.0, written by the owner in PR 290), so anyone who joins the project knows the rules and where to report a problem. |
| 3.3.160 | wiki publish fix | Nothing changes in the app. `wiki\publish-wiki.bat` no longer takes over or hangs the console. Its `git diff --stat` summary used to start git's pager (`less`) in an interactive cmd window, which sat at a `:` prompt and, when interrupted, left the window broken; every git call that can page now runs with `--no-pager`. Git's terminal username and password prompt is always off, so a push without stored credentials fails with a message saying how to sign in instead of waiting forever. The new `--no-prompt` option also turns off Git Credential Manager's sign-in window, for runs from Claude Code or any other captured shell. An unknown option is now an error. `publish-wiki.sh` gets the same pager and prompt rules. Not yet run on Windows. |
| 3.3.159 | 196.1 | **The telemetry database records the rest of the night.** On top of the runs, drop ledger, seeing and RUNS baselines from 3.3.155, `telemetry.db` now keeps: every frame's sharpness for each recording (read from its `_quality.txt` after the run, in the background, so the per-frame record survives deleting the SER); every autofocus sweep and where you settled the focuser afterwards; every EAF move from command to arrival, with where it started, the overshoot leg, how long it took, and whether it arrived, stopped short, was replaced or stopped, or was refused and why; every mount command except the routine position polls, plus any poll that failed or took over a second; PLANET LOCK and CENTROID stage changes, losses and reacquisitions; the lock's error against the frame centre once a second, in pixels and arcseconds, with altitude and azimuth; every GoTo, arrival, sync and lock from the pointing log (the site left out); and the focuser and camera temperatures once a minute. A database from 3.3.155 is brought up to the new layout the first time it opens, with its rows kept. **The emulator still never writes to it.** `tools/telemetry_import.py` creates and upgrades the same layout. Gated by `telemetry` and `telemetry_import.py --self-test`; **not yet sky tested**. |
| 3.3.158 | 188.1a | **SEEING on screen, in the mode you choose.** rig.ini `SeeingMode=planet` measures from the target's own motion; `SeeingMode=dimm` from a printed two-hole mask (set `DimmHoleMm` and `DimmSeparationMm`), with an ROI on the star. Every 5 seconds the HUD shows `SEEING 1.10"` with the mode, and the log gets a `[SEEING]` line. Not yet sky tested. |
| 3.3.156 | 188.0b | Nothing changes in the app yet. Seeing in arcseconds gets the two modes asked for: *planet only*, from the planet's own motion with nothing on the telescope (rough), and *printed DIMM mask*, a card with two holes over the front of the tube that splits a star in two, so the mount's shake cancels and only the air is measured. Tested on the bench; 188.1 adds the `SeeingMode` setting and shows it. Gated by `seeing_arcsec`. |
| 3.3.155 | 196.0 (the owner's request, 2026-12-05) | **A telemetry database, so tuning data outlives the recordings.** Deleting SERs for space used to take some of a night's measurements with them, and what the drop ledger, the hourly seeing tally and the RUNS baseline measured lived only in the log, which keeps a limited number of launches. Now the app keeps one database, `telemetry.db`, in the folder set by the new rig.ini key `TelemetryDir` (empty means `<data root>\telemetry`; on StarMachine point it at the big slow drive). Every recording, its drop ledger, each hour's seeing and every RUNS baseline go in, sharing the same session, run and time keys, so autofocus, GoTo, lock and seeing can later be studied together. It writes in the background and never slows a recording. If the drive is asleep or unplugged, rows wait in `<data root>\telemetry\spool` and go in when the drive is back. A network folder is refused, because SQLite can corrupt a database on a share. Once a day the app copies the database to `<data root>\telemetry\backup` (the newest two are kept). **The emulator never writes to it.** To fill it from everything already on disk (session logs, every `_observation.txt` and `_quality.txt`, the focus history, the pointing log and model, the repo's sky nights and confirmations), run `python tools\telemetry_import.py --root D:\RadukCapture --db <TelemetryDir>\telemetry.db --repo <checkout>`. It skips emulator data and anything already imported, and it lists the nights that have real-rig runs. The newest 120 launch logs are now kept, up from 30. Plan: `docs/Phase196-Plan-Telemetry-Database.md`. Gated by `telemetry` and `telemetry_import.py --self-test`; **not yet sky tested**. |
| 3.3.154 | 185.1a | **DETAIL on screen.** While a STACK mode is on, the aligned stack is measured every 2 seconds and the finest detail it holds is shown under LIVE and STACK, in arcseconds, beside the telescope's limit (`DETAIL 0.71"  limit 0.56"`). The log gets a `[DETAIL]` line, and each recording's best when it ends. It uses the plate scale and `ApertureMm` from rig.ini. Not yet sky tested. |
| 3.3.153 | wiki for users | Nothing changes in the app. The wiki's Home page now opens with what RadukCapture does, who it is for, what it runs on and where it stands, before the architecture. Four new pages: **Hardware Compatibility** (every camera, focuser, mount and helper program, labelled by what has been shown on it), **Failure Modes** (what the app notices, says, does and keeps when the camera drops, the disk fills, the app freezes or the mount stops answering, each with the test that covers it or a plain "no test"), **Security and Privacy** (who can connect, every remote command grouped by whether it can move the mount or the focuser, and what leaves the PC) and **Screenshots** (generated from the UI tour's pictures; `tests\ui-tour.ps1 -Wiki` fills it). `tools/wiki_check.py` checks in CI, and before every publish, that the wiki's links and anchors resolve, linked source files and line numbers exist, documented `rig.ini` keys and remote commands match the code, and Screenshots is current. Publishing now pins source links to the commit published and stamps every page's footer with that commit and the app version. |
| 3.3.152 | competitive rescore | Nothing changes in the app. `reports/Competitive rescore 2026-12-05.md` rescores the planetary field on the October weighting with vendor pages re-read on 2026-12-05: SharpCap 8.25, FireCapture 7.35 (v2.7.15 of March 2025 is still its latest), ASICap 6.05, RadukCapture 5.88, still fourth. It reads all three sky nights (2026-11-07, 11-21, 11-23/24) and records the owner's review of them: six features confirmed, auto-exposure partly, seven failed with fixes unproven. It counts Phase 74's quick-look stack as a weaker equivalent to SharpCap's live stack, names the cheapest gain (146.2, indoors) and the 7.10 ceiling that the license and release policy set. |
| 3.3.151 | comparison progress | Nothing changes in the app. The October competitive comparison (`reports/Astronomy capture software comparison.md` and the wiki's Comparison With Other Software) gains a progress section dated 2026-12-05: what each recommendation became, its evidence level from `docs/PHASE-STATUS.md`, corrections to the comparison's own claims, and RadukCapture rescored from 5.15 to 5.88 with the competitors held at their October scores. |
| 3.3.130 | autofocus | **A red glow while autofocus runs.** The edges of the preview glow red and pulse slowly, a breath about every 2.4 seconds that never goes fully dark, for as long as autofocus is busy (including while it waits for auto-exposure to settle). It fades in over 0.4 s and out over 0.8 s. Drawn over the preview only; the recording and the analyser never see it. |
| 3.3.150 | 176.6 | **A tidier sky map.** The pointing-model points no longer fill the map. They are hidden unless you press `Ctrl+M`, and a new point shows them for a minute with the newest ringed. They are drawn as small amber crosses, because the amber diamonds are near-Earth objects. Only outliers (more than twice the rms off after the fit) carry a label; hover over any point for its error, where it came from (align, solve, lock) and how old it is. A new point within a degree of one already held replaces it, so locking on the same planet all night no longer piles points up in one patch of sky, where they outweighed the rest of the fit. The model's summary moved from under the observing-site panel to the status lines at the bottom. `Ctrl+Shift+X`, pressed twice, clears the model and keeps the old file as `pointing_model.csv.bak`. Shadowed satellites are no longer named (hover still names them), and labels that would land on top of one another are dropped, most important first: planets, then deep sky and stars, then NEOs, then sunlit satellites, then model outliers. Planets are always named. |
| 3.3.149 | 182.2 | **Edit tonight's plan, and runs as long as you want.** On the GoTo panel's Tonight tab, a length box beside PLAN TONIGHT sets how long each visit runs: minutes, hours (2h), or ALL for each target's whole GOOD and PRIME window, with no cap (the old 240-minute limit is gone). Pick a visit in the plan to change it: type minutes, an end time such as 23:30, or ALL (until the next visit), and press SET, inside its window or not, with the minutes below GOOD shown; or REMOVE it. Lengths are kept per target for the next PLAN and for CONTINUE. A visit's RUNS now go on for the whole visit rather than stopping after `AutorunRuns` runs (`NightPlanRunsFill=0` for the old way). Dash has the same controls. |
| 3.3.148 | 183 (plan), 183.0, 183.1, 183.8 | **Stacking becomes a goal, and the live stacker can be checked on a recording.** The roadmap no longer calls stacking a non-goal: phase 183 plans it, from finishing the live stack (16-bit, wavelets, SAVE) and a QUICK STACK of a recording, to multi-point alignment as a long project, with recordings moved from the fast drive to the slow one. AutoStakkert stays the final stacker until RadukCapture's own stack measures as good. New: TOOLS → **Stack replay** (or `RadukCapture.exe --tool stack_replay capture.ser`) runs a recording through the live stacker exactly as the preview would, and says how the best-15% live stack and a best-15% stack of the whole recording score against the best and a typical single frame, whether the quality gate held steady, and why frames were turned away. It writes `<name>.replay.csv` and three pictures (`.ppm`) beside the recording; `--no-files` skips them. **The live stack, finished:** the STACK modes now keep the stack in 16 bits, line frames up to a fraction of a pixel, and `Shift+B` sharpens it (off, low, medium, high). `S` while stacking also saves `_stack.png` and a 16-bit `_stack.fits`. **In the sky self-test:** a new test, "Live stack and stack replay", runs the live stack on a locked planet, saves it, records 30 s and replays it, for tomorrow night's automated testing. Gated by `stack_replay`, `live_stack` and `sky_run_controller`. |
| 3.3.147 | 195.0, 195.2 | **TOOLS → SKY SELF-TEST: test one feature, every feature in about an hour, or all night.** The SKY RUN window (`Shift+R`) becomes the sky self-test. It lists eleven tests in the order the hour runs them, what failed on the sky on 2026-12-04 first, each with its time cap and the features it settles. ◀ ▶ pick one and **ONE** runs it, leaving the tube where it is; **1 HOUR** runs every test that fits in 60 minutes and lists the rest as not run; **NIGHT** loops them until dawn and parks. A test past its cap is not reached, never failed. Results go to `results.json` (now with each test's features) and `confirmations.json` in REPORT's format: a pass is never complete, collected evidence records nothing, and an emulator run records no confirmations. After a sky night the same files wait in `selftest-outbox` for the pull request the app will open (a later stage); `tools\report_confirm.py` folds them in by hand until then. **Built: the tests of what failed on the sky on 2026-12-04.** STOP under load (STOP back in 0.5 s, the window never paused a second, FLUSHING ends, frames in the file), PLANET LOCK after ALIGN with the CENTROID view judged apart, EAF GO TO (five moves across the backlash, a dropped one caught, the focus put back), auto-exposure from three starts, and the seeing score over 2 minutes, beside autofocus and tracking from the sky run. The meridian, the AutoStakkert handoff, plate solve and RUNS say not built yet. |
| 3.3.143 | 194.0 | Nothing changes in the app yet. Focus by ear is written and tested on the bench: a tone that rises as the image sharpens, slides rather than jumps, ticks when you beat your best, and gives one low tick when you have turned past focus. 194.1 adds the sound and a key, off by default. Gated by `focus_tone`. |
| 3.3.142 | 193.0 | Nothing changes in the app yet. The apparition ledger is written and tested on the bench: one line per run with the finest detail and the conditions, the best run of each night, and after eight nights or more, which conditions have mattered at your site and which have not. 193.1 fills it from each run and shows it in [STATS]. Gated by `apparition_ledger`. |
| 3.3.141 | 192.0 | Nothing changes in the app yet. WinJUPOS-ready names are written and tested on the bench: a run's file name in WinJUPOS's own date-and-time form (or PVOL's), from the middle of the recording, and a small text file beside it with the central meridians and whether the run is long enough to need derotation. 192.1 offers it as a setting, off by default. Gated by `winjupos_package`. |
| 3.3.140 | 191.0 | Nothing changes in the app yet. TIMING CHECK's analysis is written and tested on the bench: with an LED lit by a GPS receiver every second in front of the camera, it finds how far each frame's timestamp is from true time, to a fraction of the exposure. The hardware is chosen with the owner before 191.2 makes it a tool. Gated by `timing_check`. |
| 3.3.139 | 190.0 | Nothing changes in the app yet. The transit planner's search is written and tested on the bench: from the satellite elements the app already keeps, it finds when the ISS or another satellite will cross the Moon, the Sun or a planet from your site, how long it spends on the disc, and how far to drive to be on the centre line. 190.1 adds the list and a countdown. Gated by `transit_plan`. |
| 3.3.138 | 189.0 | Nothing changes in the app yet. Thermal readiness is written and tested on the bench: from the focuser's temperature against the outside air, it learns how fast this tube cools, estimates the mirror, and says when it will be within a degree of the air, or that it cannot catch up while the air keeps falling. 189.1 shows it. Gated by `thermal_readiness`. |
| 3.3.137 | 188.0 | Nothing changes in the app yet. Seeing in arcseconds is written and tested on the bench: from how much a star's image jumps between short frames, it works out the seeing in the same units as a forecast, takes out slow drift, and spots a shaking tube or tripod by its single frequency so the shake does not count as bad air. On a planet the figure says "about", because a disc and a star do not measure the air the same way. 188.1 shows it. Gated by `seeing_arcsec`. |
| 3.3.136 | 187.0 | Nothing changes in the app yet. The collimation coach's arithmetic is written and tested on the bench: it measures how far the dark hole in a defocused star sits from the middle, learns how each of the three screws moves it from one small known turn, and then says the turns that centre it. 187.1 makes it a tool. Gated by `collimation_donut`. |
| 3.3.135 | 186.0 | Nothing changes in the app yet. Retro-record's memory is written and tested on the bench: a fixed block of RAM that always holds the last minutes of frames, oldest overwritten, so a key or an event can save what already happened, each frame with its own timestamp. 186.1 wires it to the camera and a key. Gated by `retro_ring`. |
| 3.3.134 | 185.0 | Nothing changes in the app yet. The Detail meter's measure is written and tested on the bench: from an image's power spectrum, the finest period it holds above the noise, in arcseconds, set against the finest the telescope can pass at all (0.56" for this 8-inch at 550 nm). 185.1 will measure every run and show it. Gated by `detail_meter`. |
| 3.3.133 | 146.4 | **THROUGHPUT TEST: the indoor measurement as a button.** Phase 146.2's procedure, run by the app: cap the camera, press `Ctrl+Shift+T` (or *Throughput test* in the command palette), read what it will do, and press again within a minute. It plans from whatever camera is attached: the full sensor at 8 bits three times, a smaller frame (1280x960 on the ASI678MC), and the full sensor at 16 bits, each 60 s (`rig.ini` `ThroughputTestSec`), at 0.1 ms with AE off, high-speed on and USB at its ceiling. Each run's drop ledger becomes a row in `data\qualification_throughput.md`, in the shape of QUALIFICATION.md section 2.1, ready to copy in with its Config set. A size the camera refuses is a row saying so. The camera is put back as it was. ESC stops it. Gated by `throughput_test`. |
| 3.3.132 | 184.0, 184.1 | **No GoTo ends at the Sun, or passes it.** Until now a typed GoTo had no Sun check at all; only recall and the night plan had one. Every GoTo, from any window or thread, now goes through one check at the mount: while the Sun is up, a slew that would end within 20° of it, or cross within 20° on the way (both axes at once, the short way round), is refused. Nothing moves, and the notification bar says why. From the GoTo panel a dialog says it too, and offers a solar session for when a full-aperture filter is fitted: confirmed there, the guard is off until the app closes. Moving the tube by hand toward a risen Sun is warned with the fault tone the moment it comes within 20° (184.1), dashboard GoTos are refused without a dialog, and the dashboard hears every refusal. Emulator builds can turn it off for daytime bench work with `RADUK_EMU_SUNGUARD=0`. |
| 3.3.130 | autofocus | **A red glow while autofocus runs.** The edges of the preview glow red and pulse slowly, a breath about every 2.4 seconds that never goes fully dark, for as long as autofocus is busy (including while it waits for auto-exposure to settle). It fades in over 0.4 s and out over 0.8 s. Drawn over the preview only; the recording and the analyser never see it. || 3.3.129 | tech debt | **Uranus and Neptune in the ALIGN list.** MOUNT CONTROL's ALIGN list offered the Moon, Venus, Mars, Jupiter and Saturn, so a night spent on Uranus or Neptune could not add a point to the pointing model. Both are now listed like the other planets when above 5 degrees, their positions computed for the moment of the align from the same elements the sky map uses. Neptune is about magnitude 8: centre it on the camera, not by eye in the finder. |
| 3.3.129 | tech debt | **Uranus and Neptune in the ALIGN list.** MOUNT CONTROL's ALIGN list offered the Moon, Venus, Mars, Jupiter and Saturn, so a night spent on Uranus or Neptune could not add a point to the pointing model. Both are now listed like the other planets when above 5 degrees, their positions computed for the moment of the align from the same elements the sky map uses. Neptune is about magnitude 8: centre it on the camera, not by eye in the finder. |
| 3.3.128 | 182.0, 182.1 | **GOTO + RUNS: a session that knows when to stop.** On the GoTo tab, pick an object, choose how the session ends (after N runs, for so many minutes, until a clock time, or until the sky window falls to POOR or another level, optionally also on poor seeing) and press GOTO + RUNS: it slews, locks, and runs until then. A run in progress always finishes. The rail's RUNS and the night plan are unchanged. |
| 3.3.127 | README and Wiki by evidence | Nothing changes in the app. The README's Status section and the wiki's Home page now say plainly what has been shown and how: nothing yet confirmed under the sky, what was seen at the scope on 2026-11-07 and 2026-11-24, what is tested only in the emulator, and what is written but untested, with the first Alpha tag. The generated Feature Status page moves into `wiki/`, which is what `publish-wiki` copies, so it now reaches the GitHub wiki (it was written beside it and never published), and the wiki's sidebar links it. |
| 3.3.126 | 179 A3 | Nothing changes in the app. The release notes for the first Alpha, `v3.3.125-alpha.1`, are in `docs/releases/`: what has been shown under the sky (nothing confirmed yet), what is written but unverified, what is known broken, and what comes next. The tag points at 3.3.125. |
| 3.3.125 | roadmap | Nothing changes in the app. The roadmap (`docs/ROADMAP-Next.md`) is brought up to date with everything merged through 3.3.121, and its "Next, in order" list now matches what is actually next: the open pull requests, your Alpha launch on StarMachine, the UI tour's leftovers, tagging the Alpha and rewriting the README and Wiki by evidence, then the main.cpp cleanup and the clear-night list. |
| 3.3.124 | 161.4a, 161.5b | Autofocus's fine pass visits its points from the centre outward, each approached the final way, so a slow change in the light or the seeing no longer tilts its curve; a steady change of up to a factor of three through the pass is taken out, where a change of 40% used to end it. Its position comes from every point near the peak where there are enough, not only three, and the result carries an error bar: the status line reads `AF done: pos=168214 ±9`. The bar comes from resampling the frames and is a lower bound. A position where nothing could be measured is left out of the coarse fit, not counted as zero. The fine pass's region is sized from the target in focus, not from whatever the live frame shows when the pass begins, and it waits for a size rather than guessing. rig.ini `AutofocusChannel=green` scores the green sites only, which may focus better on a target low in the sky. |
| 3.3.123 | 132.10c | **The browser dashboard goes red with night vision, almost all of it.** Colours written into the dashboard's own panels, its drawings and the lines it writes as it runs now follow the theme, so night vision reaches them; measured on 2026-11-12 the share of the night page that was not red fell from 6.27% to 0.29%. Emoji icons and a few small details keep their colours. Dash is the second screen; the app itself already went fully red. |
| 3.3.122 | map zoom | **The sky map zooms on what you picked.** Click or right-click an object, then scroll: the map zooms in with that object in the middle, so a target in one region of the sky stays in view instead of the zoom running off to the zenith. With nothing picked (or after clicking empty sky), the zoom keeps the point under the mouse where it is. Before, the first zoom in from the whole-sky view always went to the middle of the map. Also `tests\ui-tour.bat`, which runs the UI tour on a PC whose PowerShell refuses scripts ("running scripts is disabled on this system"): `.\tests\ui-tour.bat -Open`. |
| 3.3.121 | 179 A2 | **The app says it is the Alpha.** The title bar and the log's first line now read "RadukCapture v3.3.121 alpha", and every REPORT records the stage, so a screenshot or a report always says what it came from. The version number keeps counting as before. |
| 3.3.120 | 175.0 | **PLANET LOCK through a transit, tested on the bench.** A new test locks a planet six minutes before it crosses the meridian on the emulated 8SE and holds it through the crossing, checking that the lock is not abandoned and stays within 25 px. It reports the worst error in arcseconds against the 2" goal. Nothing changes in the app; the sky test (checklist item 67) still decides it. |
| 3.3.119 | 181.3b | **Tooltips on the Moon map and the preview's side panels.** Hover over a Moon map section, the map itself or any of its buttons (GOTO, MARK, CLEAR, START, NEW PROJECT, the archive arrows, BACK), or over the histogram and temperature panels beside the image, and a tip says what it is. 191 tips. |
| 3.3.118 | 181.4 | **No new control without a tooltip.** The build now checks that every button, box, list and slider added to a window has its line in "Every control, in one line". The few left without one (the startup and settings dialogs, and GoTo's pop-up confirmations) are listed and can only go down. Nothing new to see in the app. |
| 3.3.117 | 181.3 | **Tooltips on the sky map and the status bar.** Hover over anything on the sky map (a planet, a star, a satellite, the green mount crosshair, a pointing-model point, or empty sky) and a tip says what it is and what a click does. Each readout along the status bar (FPS, DROPS, format, mount, focuser, temperatures, clock, profile) says what it means. F1 over any of them opens the Help. 178 tips. |
| 3.3.116 | 181.2b | **Tooltips on the dialogs.** The readiness check, rig setup, the site dialog, the align helper and the object panel now have tips on every box, tick and button. 159 tips. The sky map, Moon map and status readouts, which are drawn rather than made of controls, come next (181.3). |
| 3.3.115 | 181.2a | **Tooltips on GoTo, TOOLS, REPORT, Help and the assistant.** Every button, box, list and tab in those windows has a tip, and F1 over any tip, in any window, opens the Help at its section. 136 tips so far. |
| 3.3.114 | 181.1 | **Tooltips on the control panel, the rail and the toolbar.** Every button, slider, box and list on the four tabs, the thirteen rail buttons and the view and capture-format rows now has a one-line tip, and F1 over a tip opens the Help at its section. Tips follow the panel as it scrolls and switches tabs, and greyed-out buttons still show theirs. 95 tips in all so far, listed in the Help under "Every control, in one line". |
| 3.3.113 | 181.0 | **Tooltips, starting with MOUNT CONTROL.** Hover over any control on MOUNT CONTROL (a button, the readouts, the lamp, the motion plot) and a line says what it does; press F1 while it shows and Help opens at the section that explains it. Even a greyed-out button such as LOCATE shows its tip, so you can see why it is waiting. The lines come from a new Help section, "Every control, in one line", which also reads as a quick reference. Tooltips follow night vision. `rig.ini` `[Rig] Tooltips=0` turns them off. The other windows follow in 181.1 and 181.2. |
| 3.3.112 | 178 fix | **The build works again.** Merging the 178 branches left REPORT with a duplicated click handler (the build stopped with "case value already used") and two plain buttons drawn on top of its styled ones. Both are gone, and the build check script and the feature table were repaired. Nothing new for you to see. |
| 3.3.111 | 178.3b | **No system-grey buttons or white boxes left.** The AI assistant, Help, the object panel, rig setup, the site dialog, the readiness check, the align helper, MOUNT CONTROL's align list and the startup and settings dialogs now draw their buttons, text boxes and lists in the app's own style, red in night vision like the rest. The build check that counts system-style controls now allows none at all. |
| 3.3.110 | 178.3a | **One look for buttons, fields and lists.** The TOOLS and REPORT windows lose their white system text boxes and grey system buttons: everything in them is drawn in the app's own style, and goes red in night vision with the rest. The same style is now one shared piece (`gui/FlatControls.h`) for every window, and a build check stops any new window from bringing the system style back. Nine older windows still to convert are listed in `docs/control_style_baseline.txt`; 178.3b does them. |
| 3.3.109 | 178.2 | **MOUNT CONTROL fits its contents.** The seeing lamp's advice line ("descending" and the like) was cut off: the lamp's drawing was given 58 px of a 68 px area, so the line under it sat on the lamp's foot, and the line itself was 16 px tall for a font that needs about 20. Each row now gets the height its text needs, and the window is sized to its rows rather than a fixed 400 px, so a row added later makes the window taller instead of squeezing the rest. |
| 3.3.108 | 178.1, 181 | **A check for text that does not fit.** The UI tour (`.\tests\ui-tour.ps1`) now measures every label, button and check box in every open window in its own font, and lists each one whose text is cut off, by how many pixels, on the contact sheet and in `fit.txt`. It is the list the UI cleanup works through; it does not fail anything yet. Also planned: phase 181, a tooltip on every control, written in this Help file so the two never disagree. |
| 3.3.107 | 180.1 | **REPORT records what you tested, and keeps it on GitHub.** REPORT's window now lists every feature not yet proven under the sky, the newest first. Click a row to mark it: works in part, works in full, broken, or back to not tried. What you mark goes into the report as `confirmations.json`. The report is pushed to your GitHub repository on its own branch, `report/<stamp>`, and stops there, so it is kept even with no Claude credits; `rig.ini` `[Rig] ReportRunsClaude=1` also starts Claude Code on it, as before. Later, `python tools\report_confirm.py --branches` folds every report's marks into `docs/sky_confirmations.jsonl`, and the README's feature table relabels itself from them. The rig.ini copy in a report still leaves out the WebSocket token (it can command the telescope) and the site lines. |
| 3.3.106 | 180 | **The README says what is proven, by evidence.** A feature table in the README (and `docs/wiki/Feature-Status.md` for the Wiki) labels every phase Sky-proven, Partly sky-proven, Failed on the sky, Rig-tested, Emulator-tested, Written but untested, or Planned, and marks NEW what changed since the last sky night. Nobody writes those labels: `tools/feature_table.py` builds them from PHASE-STATUS, your sky confirmations and this history, and CI fails if the table is out of date. |
| 3.3.105 | 179 | Planned: an Alpha release. The old v1.1.2, v2.0 and v3.0 releases are to be withdrawn, the title bar will say "alpha", and the code stays the owner's and Claude's only until a Beta opens to testers. Nothing in the app changes yet. |
| 3.3.104 | 178.4a | **The ▼ on the panel's section headers is gone.** IMAGE, CAMERA, TELESCOPE and the other headers each carried a ▼ and a hand cursor from before the panel had tabs, when a section folded up. Since the tabs (3.2) a click did nothing. The headers are now plain labels across the full width, and about 300 lines of the old fold-up code and its unused painters are deleted, so nothing can wire them up again by mistake. |
| 3.3.103 | 178.0 | **The UI tour.** `.\tests\ui-tour.ps1` runs the emulator through every panel tab, Mount Control, GoTo, both sky maps, the Moon map, TOOLS, Sky Run, Weather, Help and the assistant, in day mode and night vision, and writes one page with every picture: `test_runs\ui_tour\index.html` (`-Open` opens it). CI runs it on every change and keeps the pictures as the "ui-tour" download. Nothing in the app changes; this is what the UI cleanup (178.1 to 178.4) works from. |
| 3.3.102 | 178 | Planned: a UI cleanup. Every window photographed day and night, a check that fails on any clipped text, Mount Control sized to its content, and one control style everywhere. Nothing changes in the app yet. |
| 3.3.101 | 177 | **TOOLS: the four command-line tools are inside RadukCapture.exe.** FITS to SER, SER drop audit, the moon-event light curve and focus replay were separate programs built beside the app. They are now one button on the rail, TOOLS: pick the tool, choose its file, add options if it takes any, RUN; what it says appears in the window and in the log. Nothing else is built beside RadukCapture.exe any more. For scripts, `RadukCapture.exe --tool <name> [file] [options]` runs one with no window (the focus-history helper uses this). |
| 3.3.100 | 176.3b | **The hand control's clock is set from the PC on every connect.** The PC's clock is the accurate one; the hand control's was keyed in by hand. Until now the app set it only on a mount that was not yet aligned. It now sets it on an aligned mount too, then reads the alignment back and logs `Clock set from the PC on an aligned mount: accepted; alignment kept`. If the hand control ever reports the alignment lost after the clock is set, the app says so and asks for a re-align; `rig.ini` `[Rig] PushClockToAlignedMount=0` then turns this off. The site is still never written to an aligned mount (that is what cost an alignment in October); a site that differs from `rig.ini` is still only warned about. |
| 3.3.99 | 176.4 | **The sky map shows the pointing model.** The green crosshair is now where the tube really points (the hand control's position corrected by the model), not where the hand control thinks it is. Each point the model was fitted from is an amber diamond where it was taken, labelled with what is left of its error after the fit, in arcminutes, and a line in the corner says how many points, how many terms, the rms and how old the newest point is. When you GoTo a target more than 30 degrees from every point, where the model is guessing, the app says so and names the nearest bright alignment star above 20 degrees: ALIGN on it first for a better GoTo there. |
| 3.3.98 | 176.2 | **GoTos that stay right as the sky turns: the alt-az pointing model.** The hand control on Quick Align plus a sync is right where you synced and wrong elsewhere, because the mount's real errors (a tripod not level, the tube not square, the axes not square, the zero points off) live in altitude and azimuth, and two hours later the target is somewhere else. The app now fits those six errors itself from every point where it knows both where the tube really points and where the mount says it does: an ALIGN, a plate solve, and PLANET LOCK centred on the target you sent it to. Every GoTo is then corrected for where the target is at that moment. With fewer than three points it fits only the two zero points, so one ALIGN behaves like a sync; with six or more well-spread points it fits all six. Because a hand-control sync would change the mount's own model under the points already fitted, ALIGN and plate solves no longer sync the hand control while the model is on: they add a point instead. The log has a `[POINT] model:` line for each point (the terms and the fit's rms) and a `[POINT] model GoTo:` line for each correction. The points are kept in `data\pointing_model.csv` while the mount stays aligned, and dropped when it starts unaligned (re-aligned or power-cycled). A point more than 10 degrees out, or a correction over 5 degrees, is refused and logged. The older RA/Dec pointing map is no longer applied while the model has points. `rig.ini` `[Rig] AltAzModel=0` returns to syncing the hand control. The sky map's mount marker still shows the hand control's own position (176.4 will show the model). |
| 3.3.97 | 176.5 | **LOCATE: a search for a target the GoTo missed.** A LOCATE button on the MOUNT panel, between ALIGN and PARK. It can be pressed when a GoTo has been made, the mount is still, and there is no centroid in the frame and no PLANET LOCK. It switches the camera to FULL and searches outward from where the target should be in a square spiral, nearest first: step, settle a second, look at three frames, and stop where the target is seen on two looks in a row. Then it starts PLANET LOCK, and the frame you had comes back once the lock has the target. If it reaches its radius (`rig.ini` `[Rig] LocateMaxDeg`, default 1 degree) or time limit (`LocateTimeLimitSec`, default 900 s) it says so and goes back to the starting point. Pressing it again (it reads STOP LOC), STOP, or a new GoTo ends it. Points below the horizon limit, outside the slew bounds, or past the cord-wrap limit are skipped. The steps are about 80% of the full frame (0.17 by 0.10 degrees with this camera at 0.203"/px), so a miss of a few tenths of a degree is found in a handful of looks, and a whole degree takes a couple of hundred. |
| 3.3.96 | 176.3 | **The hand control's clock and site are checked at connect.** The hand control computes every GoTo from its own clock and site, and on an aligned mount the app has left both alone since 3.0 (writing them can upset the alignment), so nothing ever looked at them. Now, when the mount is already aligned, the app reads them and logs the difference from the PC's clock and `rig.ini`'s site in a `[POINT] hand control:` line (differences only, never the site itself). A clock more than 2 minutes out, a wrong date, or a site more than 0.1 degrees off is shown as a warning with the figures. The fix is on the hand control, followed by a re-align; the app never changes them silently. |
| 3.3.95 | 176.1 | **GoTo and SYNC now speak the hand control's epoch.** The app's catalogue and planet positions are J2000; the NexStar works in the equinox of date, about a third of a degree away in 2026. The NexStar driver now precesses every GoTo and SYNC to the date before sending it, and converts the position the mount reports back to J2000, so the rest of the app never sees the difference. This removes about 0.37 degrees from every GoTo. It is not the cause of misses of several degrees two hours later; that is the pointing model (176.2). `rig.ini` `[Rig] MountEquinoxOfDate=0` sends J2000 as before. The emulator is unaffected. |
| 3.3.94 | 176.0 | **Every GoTo, sync and lock is recorded.** A `[POINT]` line in the log and a row in `data\pointing_log.csv` for each GoTo as it is sent (`goto`), the hand control's slew-complete (`arrive`), every SYNC (`sync`) and the moment PLANET LOCK has the target centred (`locked`): the UTC, the app's sidereal time and site, the target in J2000 and precessed to the date, where the app computes it in altitude and azimuth, what the mount reports, and the difference. The `locked` rows are the true pointing error, because the target is in the middle of the frame. One night of slewing away from a target and back two hours later says why GoTos miss by degrees (checklist item 68). Nothing changes in how the mount is driven. |

---

*RadukCapture Help v3.1 — the Phase History gains a row with every pull request*
