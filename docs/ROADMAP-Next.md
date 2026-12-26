# Roadmap — next phases

Written 2026-10-12, after a long emulator session. Sources: the owner's
findings from that session, the existing roadmap table in
`RadukCapture-Architecture.md`, and `docs/CLEAR-NIGHT-CHECKLIST.md`.

**Reviewed whenever a phase closes, not on a schedule — a date here
only ever told you how stale it was.** Most of what follows is
finished: Tiers 0, 1 and 3 entirely, and the debt items D1–D3. The
tier sections are kept as the record of what was planned and why, with
their outcomes marked.

**The direction, set by the owner on 2026-11-01. This outranks the
competitive scoring wherever the two disagree.** First, make this the best
planetary imaging capture application ever made, surface detail above all.
Then make it the best astrophotography application for a CMOS camera, on a
telescope or on its own. Adoption is not a goal. Tier 5's hardware breadth
and distribution items measure a market this project is not competing in,
so they no longer drive the ranking. **The primary targets will always be bright objects
visible from this site:** planets, satellites, rockets and the like, so
faint deep-sky work ranks below all of them. A release may come months or years
from now: [`Plan-Installer-And-Release-PARKED.md`](Plan-Installer-And-Release-PARKED.md).

**Stacking is a goal (the owner, 2026-12-04).** Lucky-imaging stacking is
now a goal of this project, "even if it is a many years long effort and
ultimately involves other people." It was a stated non-goal until then (B2).
AutoStakkert stays the default final stacker through [STACK] until phase
183's own harness shows RadukCapture's stack is as good on the owner's
recordings. Plan: [Phase 183](Phase183-Plan-Stacking.md).

**The app first, Dash second (the owner, 2026-11-21).** Dash is a
secondary option, for an iPhone or iPad and for automated testing, and is
never used in place of the app. Every control and reading lives in the
app first; Dash mirrors it. A plan that puts a feature's only control in
Dash is corrected before it is built. The debt this left is
[Phase 166](Phase166-Plan-App-First.md), and 156.2c.

**This file is the source of truth for planning, set by the owner on
2026-11-11.** Work planned anywhere else (a pull request, a phase plan, a
research note, a chat) is not queued until it has a row in [Next, in
order](#next-in-order), and an open pull request is not finished until
[Open pull requests](#open-pull-requests) records how it was resolved.
Status is still asserted only in [`PHASE-STATUS.md`](PHASE-STATUS.md):
this file says what comes next and why, that one says what state a phase
is in.

**Reviewed again 2026-11-11, for external data and open pull requests.**
A pass over the public astronomy data ecosystem against this project's
direction ([`Data-Sources-2026-11-11.md`](../research_notes/Data-Sources-2026-11-11.md))
found one advertised feature quietly losing coverage (satellite elements
can no longer carry new objects, Phase 136), one clear-night item at risk
for want of a star catalog (the plate scale, item 3), and one
season-bound gap (Jupiter events, Phase 137). A pass over the three open
pull requests found a frame-losing defect planned in PR #91 and never
queued (Phase 135), and a phase-number collision. See [Data
sources](#data-sources) and [Open pull requests](#open-pull-requests).

**This file ranks. It does not assert status.** What state a phase is
actually in — and the difference between built, wired, gated and
measured — is [`PHASE-STATUS.md`](PHASE-STATUS.md), which is the only
place that claim is made.

**Reviewed again 2026-10-19,** after a competitive comparison against
the planetary-capture field (`reports/Astronomy capture software
comparison.md`, and the wiki page **Comparison With Other Software**).
That review added **Tier 5**, seven items about competitive position
rather than about defects, re-scoped four entries in the unstarted
table, and promoted clear-night item 3 to the top of the live-sky
list. Nothing in Tiers 0 to 4 changed: the comparison found no new
bug, it found missing surface area.

**The live list is [Next, in order](#next-in-order).** Two live
sections sit above it and are easy to miss: **P4.1, the Xbox
controller**, backlogged on hardware rather than finished, and the
whole of **Tier 5**, which is new work and not a record of old work.
Everything else above the live list is the dated record.

**Reviewed again 2026-10-25,** after P5.5 and P5.6 merged, checking
this file's claims against `git` and the tree rather than against
itself. It found two figures that were never true (no tags, 58
commits), a phase called done here and `BUILT` in
[`PHASE-STATUS.md`](PHASE-STATUS.md), status asserted here for P5.5 and
P5.6 that the status file had no row for, a fix that never reached the
Done table, and a hardcoded-path list about half complete. All
corrected in place; see [Found by the 2026-10-25
review](#found-2026-10-25). The ranking did not change.

**Reviewed again 2026-12-23,** against the owner's 63-item platform review.
Its items are aligned with this file rather than kept as a second list:
[the mapping](#platform-review-2026-12-23) points 43 of them at the phase
that already carries the work, holds 20 as candidates (`RC1` to `RC20`), not
queued, and marks the 18 that the current rig limits (alt-az mount, uncooled
color camera, EAF), so a later rig can record how each limit changes.

**The product requirements, 2026-12-24.** [`PRD.md`](PRD.md) says what
RadukCapture becomes: planetary imaging, the NEO Observatory and deep sky as
three disciplines inside one Operator Studio, and the Public Observatory as a
fourth pillar designed in from the start (the owner, 2026-12-23). It queues
nothing: its requirements marked New, like the candidates above, become work
only with a row in [Next, in order](#next-in-order). The owner answered its
eight open decisions on 2026-12-24 (its section 15), adding the Dash rename,
B5 below.

**The technical architecture plan, 2026-12-24.**
[`ARCHITECTURE-PLAN.md`](ARCHITECTURE-PLAN.md) says how the code gets there:
the capture engine's contract (CE-1 to CE-12), the target layers, and five
stages of single-PR steps (A0.1 onward), starting with taking `RunApp` apart
mechanically. Like the PRD, it queues nothing; a stage becomes work with a row
in [Next, in order](#next-in-order).

**The prioritized development backlog, 2026-12-24.** [`BACKLOG.md`](BACKLOG.md)
ranks the PRD's unfinished requirements and the architecture plan's steps
into eight phases (0, now, through 7, deep sky on added hardware), each item
with its dependencies, hardware gate and acceptance criteria, keyed by the
IDs that already exist here, in the PRD and in the architecture plan. It
proposes; this file still queues. It asks the owner three decisions (BD-1 to
BD-3), among them which of its items become rows in
[Next, in order](#next-in-order).

**The UI/UX design specification, 2026-12-25.** [`UI-UX-Spec.md`](UI-UX-Spec.md)
lays out the screens: Operator Studio as one shell with a mode chip, a night
bar and the panel's tabs under the view layout contract (207.1); the tabs and
dock of each discipline, with Deep Sky drawn for the reference rig and every
gated control shown with the hardware it needs; and the Public Observatory's
eleven audience wall states, its caption table, the presenter strip, the
guest page and the tour. Like the three before it, it queues nothing. It asks
the owner nine decisions (UD-1 to UD-9).

**The public live view specification, 2026-12-26.** [`LIVE-VIEW-SPEC.md`](LIVE-VIEW-SPEC.md)
specifies a public page where anyone with the link watches the night while
the owner shares it, as a fourth Public Observatory surface: StarMachine
publishes one capped stream outbound only, a single Cloud Run relay in the
owner's Google Cloud fans it out, SHARE is off at every start, and nothing
that locates the site leaves StarMachine. It proposes PO-19 to PO-27 and
phases LV1 (after 1.11) to LV4, queues nothing, and asks the owner sixteen
decisions (LV-1 to LV-16); he answered five and parked one the same day (remote viewers in
the PRD, a $15 a month spend cap, past nights as stills and GIFs with no
video, `radukcapture.com` at Cloudflare as his landing page with the live
view, gallery and software details as its sub pages, and the live view off
until configured in Preferences, its token kept only on StarMachine); YouTube and Twitch are parked.

---

## How this is ranked

A telescope is used on a small number of usable nights a year. That
makes the ordering principle simple:

1. **Anything that silently corrupts or loses a night's data.**
2. **Anything that could move the telescope by accident, or hurt someone.**
3. **A feature that is advertised and does not work** — worse than one
   that does not exist, because you plan around it.
4. **Things that cost time at the eyepiece**, every session.
5. **Things that only cost comfort.**
6. **Things that cost nothing now and pay later** — docs, structure.

A separate axis cuts across all of it: **can it be settled on the
bench, or does it need sky?** Bench work can happen tonight. Sky work
has to be queued and batched, because a clear night is the scarce
resource and you do not want to spend it discovering that a number was
never calibrated.

---

## Tier 0 — broken now

### P0.1 · AI assistant stopped answering — ✅ DONE
**Bench. Small, unless it is the driver change.**

Reported: "AI is not answering questions. Did it handle all of the
driver updates OK?"

This is the highest-ranked item because it is a feature that exists,
is on screen, and does nothing — and because the suspected cause is a
machine-level change that may have broken more than the one symptom.

Diagnosis order, cheapest first:

1. Is the model process reachable at all? The panel talks to a local
   Ollama-style endpoint; if that service is not running or moved port,
   nothing in the app is at fault.
2. Did the GPU driver change remove or starve the compute runtime? This
   rig is pinned to a unified pre-R610 branch for the 2060 + P1000 pair
   (see the memory note on the driver constraint). A model that used to
   run on the GPU and now silently falls back — or fails — is the most
   likely explanation for "it stopped after updates".
3. Is the failure visible anywhere? This is the third time in this
   codebase that a feature's only diagnostic was a `printf`, which a
   GUI-subsystem build discards. Whatever the cause, the AI panel needs
   its errors in `raduk_log.txt` before anything else is guessed at.

**Do 3 first regardless.** It is small, and without it every other step
is guesswork.

### P0.2 · Status panel bleeds into everything else — ✅ DONE
**Bench. Small-medium.**

Reported as part of the status redesign, and separated here because the
bleeding is a defect, not a layout preference. A panel that draws
outside its own bounds corrupts whatever is next to it, which on a
five-screen desk now means other readouts.

Fix the bleed first and in isolation, then do the redesign (P2.1).
Rolling them together risks shipping a redesign that happens to hide
the bug rather than fix it.

---

## Tier 1 — safety

### P1.1 · READY as a modal, everything else greyed — ✅ DONE (`8cdf3ef`)
**Bench. Medium.**

Requested explicitly as a safety feature: the READY check becomes its
own window, large, centred on the main screen, holding focus, with
every other screen dimmed until it is acknowledged.

Worth noting what this *re-introduces*. A modal readiness dialog cost
most of an afternoon in Phase 84, because it blocked startup — the app
appeared hung. The lesson then was not "never make it modal", it was
"never let it block the message loop before the UI exists". So:

- Dim the other screens with borderless always-on-top overlay windows,
  one per display, not by disabling input globally.
- Keep the main message loop running throughout. The gate is about
  attention, not about freezing the program.
- It must be dismissible from the keyboard. A modal you can only clear
  with a mouse is a hazard of its own in the dark.

Pairs naturally with **Phase 46 (Connect/Disconnect All Hardware)**,
already on the roadmap at priority 2 — the readiness gate and the
single connect action are the same moment in the session.

### P1.2 · Map selection sets the GoTo target — ✅ DONE (`b192682`)
**Bench. Small.**

Reported: picking an object on the map and slewing should write that
object into the Telescope card's GoTo field, so that a later mis-click
on GOTO sends you to the object you were already going to, rather than
to whatever was left in the box.

This is a small change with a real safety argument, and it is the
cheapest item in Tier 1. It makes the dangerous control's default the
*intended* target rather than a stale one.

---

## Tier 2 — accuracy, and what needs sky

These decide whether the numbers on screen mean anything. Several are
already on the clear-night list; the new reports slot into it.

### P2.0 · Histogram accuracy — deep dive — ✅ bench half DONE (`898c546`)
**Mixed. Bench first, then sky. Medium.**

Asked directly: "Is this histogram accurate?"

Honest answer: **partly bench-answerable, and it should be taken apart
on the bench before a night is spent on it.**

What can be settled without sky, by feeding known synthetic frames
through `FrameAnalyzer` and checking the output against hand
calculation:

- Does the RGGB demosaic pick the right pixels for each channel? A
  half-pixel error here mislabels colour balance permanently.
- Is the G channel the average of Gr and Gb, and is that the right
  choice? It halves G's noise relative to R and B, which biases any
  comparison between channels.
- Do the clip percentages count what they claim — pixels at 255 after
  the 16-bit left-align shift, not after display stretch?
- Does calibration (dark/flat) run before or after the histogram? If
  after, the histogram describes an image nobody is looking at.
- Is it measuring the raw frame or the stretched preview? These give
  completely different answers and only one of them is useful for
  exposure.

What genuinely needs sky: whether the resulting numbers match a real
sensor's behaviour, and whether the 99.9th-percentile highlight that
auto-exposure now drives is the right statistic on a real planet.

**Mark the second half as live-sky debt** — it joins item 10.

Related existing phase: **36, Sensor Analysis / Smart Histogram**
(priority 3, Hard). The deep dive should be done first; it may well
absorb or redirect Phase 36.

### P2.1 · SHARP / PK / AV accuracy
**Live sky. Already debt item 1.**

Reported as questionable, with the correct caveat that it may be the
emulator. It is almost certainly the emulator: `SHARP_CEIL = 1000`
against a noiseless synthetic frame gives readings around 0.5%, and the
app's own watcher already says so — `CEILING TOO HIGH: 400 of 400
readings at or below 10%`.

This cannot be settled on the bench, because the constant exists to be
calibrated against real sensor noise. No new phase; it is clear-night
item 1 and it is already instrumented to report itself.

One bench-side improvement is available: the sharpness window could
show the raw variance alongside the percentage, so the ceiling's effect
is visible rather than inferred.

---

## Tier 3 — the five-screen workspace, finished

Phase 42 delivered placement, persistence and a rescue path. These are
the parts that are now obviously missing once windows live on screens
of their own.

### P3.1 · Status as its own window, and out of the side panel — ✅ DONE
**Bench. Medium.** *(after P0.2)*

Three parts, in order:

1. Extract the status drawing the way the histogram, sharpness and
   temperature painters were extracted — one implementation, two
   callers.
2. A `StatusWindow` beside the histogram on the chart screen.
3. Remove it from the control panel's GDI strip.

Step 3 is what the owner actually asked for and it is what removes the
bleed's blast radius for good.

### P3.1b · Status telemetry: all drives, and a disk figure that moves ✅ DONE (v1.2.6)

Both parts done. What follows is the original entry, with the outcome
of each part at the end of it.

**Bench. Small-medium. Two separate things.**

The status window exists now (`Shift+D`, on the telemetry screen). What
it shows is the same four numbers the old panel section did. Two
additions were asked for during the session that produced it.

**1 · Every drive, by letter.** Show size and free space for each
logical drive, not just a single figure for the capture directory. The
machine writes SER files that run to gigabytes a minute, and "which
disk still has room" is a question you want answered before a capture
rather than during one.

Mechanically simple: `GetLogicalDriveStringsW` for the list,
`GetDiskFreeSpaceExW` per drive, skip anything that is not
`DRIVE_FIXED` unless it is the capture target. The interesting part is
layout, since the count is not known in advance and the window is
resizable -- one row per drive with a bar, the capture drive marked,
and the rows sized to fit whatever the window currently is.

Worth showing **free** space rather than used. Used is what the current
figure reports, and free is what actually decides whether the night's
capture completes.

**2 · The disk figure reads zero while recording.** Reported under a
synthetic test. The number comes from:

```cpp
float diskGB = capturer.IsRecording()
             ? (float)capturer.BytesWritten() / 1e9f : 0.0f;
```

So it is bytes written this session, not disk usage at all -- the label
says HDD and the bar is scaled against 500 GB, which makes it read as
free space when it is nothing of the kind. If `BytesWritten()` is not
advancing during the emulator's synthetic recording, that is a second
bug underneath the first and needs checking separately: a byte counter
that stays at zero while frames are being written would also mean the
capture-size estimate and any limit-by-size logic are wrong.

Do the diagnosis before the display work. If `BytesWritten()` is
genuinely stuck, that is worth more than the drive listing.

**Outcome, part 2 — the counter was not stuck.** The underlying bug was
found earlier in the session: `StartRecording` was being handed a
hardcoded `8` for bits-per-pixel instead of the ROI's actual depth, so
the write buffer was sized wrong. With that fixed the counter advances
correctly. Measured on the emulator at 1280x960 RAW8: 0.000 GB at
start, 0.070 GB at 4s, 0.188 GB at 10s — 0.0197 GB/s against a
predicted 1,228,800 bytes x 15 FPS = 0.0184 GB/s. Right, not merely
non-zero.

The display problem the entry describes was real and is also fixed: the
row is now `REC`, not `HDD`, and is scaled against free space on the
capture drive rather than a flat 500 GB.

**Outcome, part 1 — one row per fixed drive**, by letter, with the
capture drive marked `*`, the bar showing space used and the spelled-out
number showing space free. Thresholds are in GB rather than percent, for
the reason in the entry above. Verified against `Win32_LogicalDisk`:
C: 352/499 GB, D: 641 GB/1.00 TB, S: 1.45/2.00 TB, percentages 71/64/72
— exact matches.

Two things the entry did not anticipate:

- **The scan runs on a background thread**, every five seconds. A
  sleeping external USB drive can take seconds to answer, and on the UI
  thread that would stall the preview and the capture loop.
  `SetThreadErrorMode(SEM_FAILCRITICALERRORS)` as well, or a removable
  drive with no media pops a system dialog from a background thread
  mid-exposure.
- **Free space is the per-user figure**, not the raw free total. Under a
  disk quota they differ, and the smaller one is what decides whether
  the capture fits.

### P3.2 · Hide the viewfinder overlays — `U` ✅ DONE (v1.2.6)

One key hides everything drawn over the viewfinder *except* the
reticle. Done as `U`, either case.

The earlier `Shift+O` version gated only the side panels and the
quality graph, so pressing it left the caption, zoom hint, ADC arrow,
pixel readout and HUD status line still over the image — the view was
not actually cleared. The rest turned out to be nearly free: caption,
zoom hint, mode labels, pixel readout and the LIVE line all live inside
one `if (m_hudFont && m_titleFont)` block in `PreviewRenderer::Render`,
so gating that block plus the ADC call covered everything outstanding.

The reticle is drawn *before* that block and is deliberately left
ungated: it is the one overlay you look through the image with rather
than read off it, and clearing the view to judge a target is exactly
when you still want to know where centre is.

Measured on the emulator, lit pixels per region, `U` on vs off:

| Region | Overlays on | Overlays off |
|---|---:|---:|
| Caption + zoom hint | 2904 | 22 |
| Histogram panel | 5316 | 218 |
| Temperature panel | 2415 | 218 |
| Sharpness graph + LIVE line | 2976 | 0 |
| Reticle (vertical arm, dark sky) | 320 | **320** |
| Status bar — a GDI control, not an overlay | 4807 | 4817 |

The setting persists in `rig.ini`. The key there is still
`OverlayTelemetry`, from when the gate was narrower; renaming it would
have thrown away the saved state to buy a tidier word.

### P3.3 · Resizable AI / GoTo / Help, with larger fonts — ✅ DONE 2026-10-17
**Bench. Medium-Hard. The biggest of the workspace items.**

Requested: let the three panels use a whole screen through normal OS
windowing, with fonts scaled up to suit.

This is harder than it sounds and the estimate should say so. These
three windows lay their child controls out at absolute pixel positions
computed once at creation. Making them usable at 1920x1080 means:

- A layout pass that runs on `WM_SIZE` rather than only at creation.
- Fonts created from the window size, as the chart windows now do,
  rather than fixed point sizes.
- A minimum size, so the controls cannot be crushed.

Doing this properly for one window first — **Help is the best
candidate**, being mostly a text box and therefore mostly free — would
prove the pattern cheaply before committing to GoTo, which has the
densest layout in the app.

### P3.4 · Map window larger — ✅ DONE (`ef736e1`)
**Bench. Small — possibly already done.**

Asked: "can the map window be larger now that we can use an entire
screen?"

It already can: it takes a maximise box and `F11` fills whichever
screen it is on, and the capture confirms it running at 1936x1048. So
the question is really whether its *contents* scale — whether the star
labels, the object list and the hit targets grow with the window or
stay at their original pixel sizes. **Check before planning work.** If
they already scale, this is closed; if not, it is the same font-scaling
job as P3.3 and should be done alongside it.

### P3.5 · Mount controller enlarged, laid out like a gamepad — ❌ DROPPED (2026-10-14)

Owner's call: the current mount panel is fine as it is, and the real
Xbox controller does not need an on-screen twin to be wired against.

The earlier entry had this as a prerequisite for P4.1 on the reasoning
"design the on-screen layout around the controller first, then wire the
real controller to it". That reasoning does not survive contact with
what P4.1 actually is. Wiring a physical controller is a mount-command
and input-mapping job; it reads nothing from the on-screen panel and
would not be made easier by the panel resembling a gamepad. The
dependency was invented, not found.

P4.1 is therefore independent and can be done at any time.

---

## P3.6 · Make the assistant worth asking

> **Option C done 2026-10-17, and it found a real defect.** The prompt
> told the model the ASI678MC has **2.9um** pixels. It has 2.0, and the
> plate scale two lines below said 0.203"/px — which is 2.0um at
> 2032mm, not 2.9. The model was handed two facts that cannot both be
> true and no way to choose. `CODE_REVIEW_2026-06-10` caught this at
> line 503 in June and it shipped anyway.
>
> Also done: the plate scale now comes from `rig.ini` instead of being
> typed into the prompt, so a Barlow or a reducer changes it rather
> than leaving a stale number being quoted confidently; and the field
> of view is computed and stated for both the full sensor and the live
> capture format, which is what "will the moons fit" actually asks.
>
> **The written check the entry asked for exists:**
> `tests/ai_context_facts.cpp`, in the gated suite. Fifteen checks on
> the facts the model is given, because a model cannot be right about
> a number it was handed wrongly. It includes the **site-precision
> rule as a test** rather than a comment — no coordinate-sized number
> in the context may carry more than one decimal. Everything in that
> prompt can be quoted back, logged, or pasted into a bug report.
>
> **Still to do: B then A.** B is retrieval over the real corpus and
> remains where the value is. A is a larger model and is still behind
> D4.


**Bench. Medium. Not urgent — it is now honest about what it does not
know, which was the dangerous part.**

The assistant is currently llama3.2:3b, running on CPU, answering only
questions about the app. That is a deliberately narrow box, drawn
because the model outside it was confidently wrong: asked about
planetary exposure it offered "typically around 1-10 seconds", out by
three orders of magnitude.

The box is the right short-term answer. This phase is about earning the
right to widen it.

### What is actually limiting it

Three separate things, worth separating because the fixes differ:

1. **The model is small.** 3B parameters is enough to paraphrase a
   document in front of it and not enough to be trusted on domain
   facts from memory.
2. **It runs on CPU**, because of the driver/CUDA conflict in D4. That
   caps how large a model is practical.
3. **Its knowledge of the rig is a prompt**, rebuilt per question, and
   capped at 8 KB of help text by relevance matching. It has no memory
   of previous sessions and no access to what actually happened on
   them.

### Options, cheapest first

**A · A larger model, still local.** 7-8B instruct models are
materially better at not inventing numbers. On CPU, an 8B at ~5 tok/s
is slow for chat but fine for the advisory loop, which writes one
sentence every few minutes and nobody waits for. Worth measuring before
assuming: the prompt-processing cost matters more than generation here,
because the context is long and the answers are short.

Blocked behind D4 if the GPU is wanted. An 8B on the 2060's 6 GB is
feasible at 4-bit, which makes solving D4 worth more than it looks.

**B · Retrieval over the real corpus.** The help file is already
section-matched. The same approach extended to the architecture notes,
the clear-night checklist and the session logs would let it answer
"what did I do about focus drift last time" — questions nobody else can
answer, because the data is local and private. This is the option with
the highest ratio of usefulness to risk: it widens what the model can
be *right* about without asking it to know more.

**C · Ground the numbers in the app, not the model.** The cases where
it was most wrong are exactly the cases the app already computes:
exposure, gain, plate scale, dispersion, seeing. Rather than letting
the model recall them, give it the app's own figures as facts in the
prompt and let it do what it is good at, which is phrasing. The
advisory loop already works this way and is the model of how to do it —
it was restructured precisely so the model phrases concerns that code
supplies.

**D · A fine-tune or a domain model.** Most work, least certain payoff,
and it would need a corpus that does not exist yet. Listed for
completeness and not recommended.

### Suggested order

**C, then B, then A.** C is cheap and removes the worst failure mode
without touching the model at all. B is where the real value is, and it
gets better as the session logs accumulate. A is the one that costs
hardware work, and it should come last because it makes the other two
better rather than replacing them.

### How to know it worked

The scope rule stays until a candidate passes a written check: a set of
questions with known answers drawn from the rig's own numbers — plate
scale, the exposure slider's range, what the ROI button does, what the
clip percentage means — plus the ones that caught the current model
out, like planetary exposure times. Widen the scope one category at a
time, and only for categories that pass.

Safety stays out of the model's hands regardless of how good it gets.
`LooksLikeSafety()` and the forced safety section are not a workaround
for a small model; they are how a safety-critical answer should be
produced on a telescope shared with children.

---

## Tier 4 — new capability

### P4.1 · Xbox controller input
**Bench — needs a controller, not a clear night. Medium.**

Operate the mount, focuser and capture by feel, in the dark, with
gloves on, standing at the telescope instead of at the keyboard. That
is a bigger quality change than the feature list suggests, and unlike
most of what is left it can be finished indoors.

It also buys something a keyboard physically cannot give: **a
proportional slew rate.** Arrow keys are on or off, so centring a
planet is a series of taps; a stick is a continuous rate control, which
is the right instrument for the job.

#### The blocker, which is not in the controller

`NexStarMount::SlewFixed()` sends only the fixed-rate command:

```
P 2 16|17 36|37 <rate 0-9> 0 0 0
```

Nine discrete rates. Wire a stick to that and the stick is a
nine-position switch — all the analog resolution is thrown away at the
last step, and the thing that made the controller worth having is gone.

The NexStar protocol also has a **variable-rate** command in the same
`P` family:

```
P 3 16|17 6|7 <rate_hi> <rate_lo> 0 0      rate = arcsec/sec x 4
```

So step one is `SlewVariable(axis, dir, arcsecPerSec)` alongside
`SlewFixed`, on the same fire-and-forget path. Small, and independently
useful — continuous rate is also what any future centring or
closed-loop nudge wants, and `GuideRateArcsecPerSec` already exists in
`RigConfig` for a related purpose.

**Verify it against the mount before building on it.** The command is
documented but hand-controller firmware varies. If this mount rejects
it, the fallback is quantising the stick to the nine fixed rates — the
phase still works, it is just coarser, and the roadmap should say which
of the two shipped rather than leaving it ambiguous.

#### Feasibility — checked on this machine, 2026-10-14

| | |
|---|---|
| `XInput1_4.dll` | present (10.0.22621.1) |
| SDK 10.0.26100.0 | `XInput.h` and x64 `xinput.lib` both present |
| Compiles and links | yes — a probe was built and run, all four slots enumerate |
| USB headroom | two independent USB 3 host controllers, Intel and ASMedia, so the camera need not share one with a pad |
| **Bluetooth** | **none. No radio in this machine at all** |

So the software side is free and the hardware side needs one purchase:
a cable, an Xbox Wireless Adapter, or a generic USB Bluetooth dongle.
The adapter is the one that matches the phase's purpose, because a
cable tethers you back to the desk and standing at the telescope is the
entire point.

#### Input layer

XInput: two functions, ships with Windows, made for this controller.

- Poll connected pads in the existing readout loop and use
  `dwPacketNumber` to skip unchanged state.
- **Polling empty slots is fine, contrary to the usual advice.** An
  earlier draft of this entry repeated the received wisdom that
  `XInputGetState` on a disconnected slot is slow enough to need a
  once-a-second scan instead. Measured here it is **21-24 us**, so all
  four empty slots cost 89 us -- 0.27% of a 33 ms frame at 30 fps. That
  warning appears to date from older XInput versions; on this machine
  it is not worth engineering around, and a plain poll every frame
  gives hot-plug detection for free.
- **On disconnect, stop both axes immediately.** A controller battery
  dying mid-slew must not leave the mount running. This is the single
  most important line in the phase.

#### Deadzone and response curve

Pure arithmetic on a struct, so this part is unit-testable with no
hardware and belongs in `tests/` as a merge gate.

**Radial deadzone, not per-axis.** Per-axis thresholds carve a *square*
dead region: push diagonally and each axis clears its own threshold
while the stick is barely off centre, so a near-resting stick creeps
the mount diagonally. Take the magnitude, subtract the deadzone,
rescale the remainder.

`XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE` (7849 of 32767) is a starting
point, not an answer — a worn stick drifts past it. Configurable, and
default generous. This is the one place a bug moves the telescope with
nobody touching it.

**Expo response**, not linear: `rate = maxRate * magnitude^k`, k around
2.5–3. Linear spends the first tenth of stick travel on the entire
useful centring range and the rest on speeds nobody wants. The curve is
what makes the stick feel like an instrument rather than a switch.

#### Arming — the part that deserves the most thought

This telescope is shared with family, children included, and a gamepad
is the most inviting object in the room to a child. The READY gate
exists for that reason and this needs the same care.

- **A deadman, not a mode.** The mount moves only while a shoulder
  button is held; release and it stops. A mode you toggle is a mode you
  forget, and a forgotten armed state plus a knocked stick is an
  unattended slew. The deadman also solves the controller-set-down-on-a
  -table case for free.
- Disarmed on connect, on disconnect, and when the app loses focus.
- A resting stick produces no motion in any state.
- **STOP is one button, ungated by the deadman, and never a combo.**
  Combinations fail in the dark with gloves on, which is exactly when
  STOP is needed.
- The mount panel shows ARMED. "Is it live" has to be answerable by
  looking, not by remembering.

#### Mapping

A starting point, not settled — the ordering wants trying by hand.

| Control | Action |
|---|---|
| Left stick | Slew, proportional. Deadman held |
| D-pad | Single fine nudges, one step per press |
| Shoulder (hold) | Deadman / arm |
| Shoulder (tap) | Step the rate preset |
| Face button | STOP. Ungated, always live |
| Face buttons | Snapshot, record, reticle cycle |
| Start / Back | GoTo panel, READY screen |

**Focus is a trap worth naming.** Analog triggers have no detent, so a
resting hand creeps the focuser, and a stray focus command during a
capture is wasted frames. Put focus on the D-pad as discrete steps, or
behind its own hold — not on a free-running analog axis.

#### Rumble, as an output channel

`XInputSetState`. Worth more here than it sounds, because during a
session you are at the eyepiece and not looking at any of the five
screens: slew limit reached, cord-wrap warning, recording started or
stopped, autofocus finished. The controller is in your hands and not on
the mount, so none of it can shake the image.

#### Configuration

Deadzone, curve exponent, maximum rate, button mapping and rumble
on/off in `rig.ini`, like every other preference.

#### What gates a merge

The deadzone, curve, arming state machine and mapping are all pure
logic driven by synthetic `XINPUT_GAMEPAD` values — `tests/` can cover
every one of them, including the cases that matter: a resting stick
produces zero rate, a diagonal near-centre stick produces zero rate,
STOP works while disarmed, and a disconnect produces a stop command.

What needs the hardware is only the feel of the curve and whether the
mount accepts the variable-rate command. Neither needs sky.

---

### P4.2 · A deep wiki, and a documentation cleanup — ✅ DONE (`43e915e`)
**Bench. Medium — mostly writing.**

Requested: a wiki in the repo explaining how the architecture works and
*why the decisions were made*, with the loose Markdown files moved into
it or archived, so the wiki becomes the thing that is maintained.

This ranks below working software but above polish, for one reason:
this codebase's comments carry an unusual amount of hard-won reasoning
— why the flat is normalised per Bayer position, why the stacker needs
three agreeing frames before re-anchoring, why `printf` is useless
here, why a window's title bar can land somewhere unclickable. That
reasoning is worth more than the code it sits next to, and it is
currently scattered across source comments, nine Markdown files and
commit messages.

Suggested shape:

| Section | Source |
|---|---|
| Architecture and data flow | `RadukCapture-Architecture.md` |
| Decisions, and what was tried and rejected | commit messages, source comments |
| Operating the rig | `RadukCapture-Help.md` |
| Calibration and what still needs sky | `CLEAR-NIGHT-CHECKLIST.md` |
| Phase history | the roadmap tables |

Archive rather than delete. The Markdown files are the record of how
the thing was built.

---

## Tier 5 — competitive position

Added 2026-10-19, out of a comparison against the planetary-capture
field. The report is `reports/Astronomy capture software comparison.md`
and it lives in the wiki as **Comparison With Other Software**.

Ranked on weighted criteria against the three products that actually
compete for this workload, RadukCapture came fourth: SharpCap 8.25,
FireCapture 7.50, ZWO ASICap 6.05, RadukCapture 5.15. N.I.N.A. and
Sequence Generator Pro were excluded rather than scored, because they
do not do this job at all: N.I.N.A.'s tree writes only TIFF, FITS,
XISF and RAW and contains no SER or AVI writer anywhere in it, and
SGPro's own vendor FAQ states the product is not compatible with
planetary or video cameras. Scoring them on a planetary scale would
have produced a number that looks like information and is not.

The shape of the score matters more than the position. Output fidelity
scored 8, level with SharpCap and FireCapture; planetary decision
support scored 7. Hardware breadth and distribution both scored 1.
**The gap is surface area, not sophistication.** The capture path, the
measured guide solve, the ADC advisor and the emulator are competitive
or better than what the field ships. What loses points is how few
cameras the application drives, how few formats it writes, that it has
no star-focus aid, that nobody can install it, and that nobody else
can contribute to it. Everything in this tier follows from that, and
none of it is a rewrite of something that works.

> ### Caveat: most competitor facts here are second-hand
>
> The comparison was researched on 18 October 2026 under a network
> policy that denied direct access to **firecapture.de,
> sharpcap.co.uk, zwoastro.com, sequencegeneratorpro.com,
> nighttime-imaging.eu, cloudynights.com and archive.org**. Almost
> every vendor-sourced fact therefore arrived through a search index
> that read those pages server-side, not from a page anyone opened and
> read end to end. Quoted strings are second-hand transcriptions.
>
> Two exceptions carry the strongest evidence in the set: the N.I.N.A.
> figures were measured from a full clone of the repository, and the
> ZWO SDK figures came from directly fetched GitHub sources.
> RadukCapture's own figures were measured against this tree.
>
> **Any P5 item whose justification rests on what a competitor does or
> does not do should have that justification re-checked when the
> vendor sites are reachable.** P5.1 is the most exposed, because its
> value as a differentiator depends on nobody else doing it.
>
> Five things the research could not settle, recorded as open
> questions rather than as absences, because inferring them would be
> inventing them:
>
> 1. ASIStudio's UI toolkit.
> 2. SGPro's UI framework.
> 3. Whether SharpCap 4.x has moved off .NET Framework 4.8.
> 4. FireCapture's UI toolkit.
> 5. ASICap's timestamping and buffering behavior.
>
> The last one bears directly on P5.1.

### P5.1 · Exposure-midpoint SER timestamps: effort S

**Bench. Small.**

`src/core/CaptureThread.cpp:147` stamps the frame with
`Timestamp::Now()` immediately after `GetVideoFrameEx` returns, and
`src/core/SERWriter.cpp:87` maps that QPC reading onto a wall clock
correlated once at `Open()`. That is frame-arrival time, not the
midpoint of the integration.

The comparison checked whether that is a deficit and found it is not.
SharpCap's author has acknowledged that SharpCap's SER timestamp is
also the arrival time from the camera SDK, that its FITS path does
subtract the exposure, and that the SER code was never updated to the
better estimate. **So this is parity with the market leader, not a
deficit**, and Phase 59 already fixed the version of it that actually
mattered: before that fix the trailer recorded disk-write time and
could lag the photons by up to ten seconds behind a full backlog,
which makes a file useless for derotation while it still looks
entirely valid.

What is left is a cheap place to lead rather than follow. Subtract
half the exposure and report the midpoint of integration. At a 10 ms
exposure that removes a 5 ms systematic bias: irrelevant to WinJUPOS
derotation over minutes, material to occultation timing, which is the
one planetary workload where absolute time is the measurement rather
than a label on it.

**One correction to the report's framing, found by reading the code.**
The report says the exposure value is already to hand in the writer.
It is not: `SERWriter` has no exposure field at all (see
`src/core/SERWriter.h`), while `CaptureThread` holds it as
`m_exposureMs` and already reads it twenty-odd lines above the stamp
to size the SDK timeout (`src/core/CaptureThread.cpp:120`). The
subtraction therefore belongs at the stamp site, or the exposure has
to be threaded through `WriteFrame`. Still small, but it is not a
one-line change in `SERWriter.cpp`.

Done looks like: the trailer holds midpoints; the convention is
recorded somewhere a future reader can find it, in the header comment
or the quality sidecar, so nobody has to guess which of the two
conventions an old file used; and a test pins the arithmetic.

**The claim to being first should be re-checked before it is made in
public.** No product in the surveyed field is known to write exposure
midpoints, but FireCapture's behavior is unconfirmed and ASICap's is
entirely undocumented. That is second-hand evidence of an absence,
which is the weakest kind there is.

### P5.2 · Camera and focuser behind real interfaces: effort M

**Bench. Medium. No user-visible feature at the end of it, which is
exactly why it has to be a phase rather than an assumption.**

The mount is already polymorphic: `src/core/IMount.h:25` defines
`IMount`, `main.cpp` holds a `std::unique_ptr<IMount>`, and
`ASCOMMount`, `NexStarMount` and `MountEmulator` all implement it.
**The camera and the focuser are not polymorphic at all.** There is no
`ICamera` and no `IFocuser` anywhere in the tree.
`src/core/DeviceFactory.h` picks between `CameraEmulator` /
`EAFEmulator` and `ASICamera` / `EAFFocuser` with an
`#ifdef RADUK_EMULATOR`, by header name, at compile time. So the
application supports exactly one camera family and one focuser, and
the emulator is not a second implementation of a contract, it is a
different build.

Hardware breadth is the single largest scoring deficit in the
comparison: 15% of the weight at a score of 1, against roughly 14
native camera families in SharpCap and around 8 native vendors plus
ASCOM and INDI in FireCapture. None of that can be approached until
there is a seam to put a second driver behind, and this phase is the
seam and nothing else.

Done looks like: `ICamera` and `IFocuser` exist; `ASICamera` and
`CameraEmulator` both implement `ICamera`; the emulator is chosen at
runtime rather than by a compile flag; and the existing emulator build
behaves identically. The last clause is the risk worth naming, because
this touches the hot path and a refactor that quietly adds a virtual
call per frame inside the capture loop should be measured rather than
assumed harmless.

### P5.3 · ASCOM reconsidered, and the premise corrected: effort M

**Bench. Medium.**

`src/core/ASCOMMount.h` is a real 792-line `ITelescopeV3`
implementation over COM `IDispatch` late binding. **It is not
disabled, and the roadmap should not repeat that it is.**
`src/main.cpp:738` calls `ASCOMMount::FindCPWIDriver()` first on the
hardware path and only falls back to `NexStarMount` on the serial port
when no driver resolves, or when the one that does turns out to be a
simulator. The wiki marks the class "Superseded"
(`wiki/Device-Layer.md`, `wiki/Code-Map.md`) and the comparison
inherited that, together with the stronger claim that every known
driver is blacklisted. Neither survives reading `FindCPWIDriver()`:
CPWI is not blacklisted, it is the first ProgID tried.

What *is* foreclosed is the part that would have bought breadth.
`FindCPWIDriver()` (`src/core/ASCOMMount.h:336` onward) prefers three
Celestron ProgIDs, and its sweep of everything else in the registry
skips `ASIMount`, `ASIFocuser`, `DeviceHub`, `JustAHub`, `OmniSim`,
`Simulator` and `ScopeSim`. DeviceHub is the ASCOM hub, which is to
say the one driver whose entire purpose is to put arbitrary other
drivers behind a single connection; it was dropped from the preferred
list as "always misconfigured here" and blacklisted in the sweep as
well. Simulators are rejected twice, once by name and once by
`IsSimulator()` at connect, which also means the generic path cannot
be exercised on the bench at all.

So ASCOM here is live as a Celestron path and closed as a generality
path, and that was decided as a local fix for a COM3 conflict rather
than as a policy about hardware coverage. This phase is the
re-examination, not the re-enabling: the code is built, and what has
to change is a blacklist, a preference order and a simulator rule, not
a subsystem.

Record what would have to be true to widen it, so the next person is
not re-litigating a fait accompli:

- DeviceHub connects and holds a mount on this machine when it is
  configured correctly, or it is shown that it cannot.
- A named non-Celestron ASCOM driver connects, reports position and
  accepts a pulse.
- The simulator exclusion is narrowed to the live hardware path, so
  `ScopeSim` or `OmniSim` can be used to test the generic route
  indoors. As it stands the blacklist makes the ASCOM path untestable
  without a telescope, which is the opposite of what it should be.

### P5.4 · Distribution: installer, tagged releases, and no hardcoded paths: effort M

**Bench. Medium, and none of it needs a new subsystem.**

Distribution carries 15% of the comparison's weight and scored 1. The
pieces are small and individually dull:

- **Hardcoded output paths.** `D:\RadukCapture\...` is compiled into
  `src/main.cpp:104` (the log file itself), `:1034` and `:3757`,
  `src/core/CaptureManager.h:36`, `src/core/SessionLog.h:40-47`,
  `src/net/APEXTelemetry.h:89`, `src/gui/AIChatPanel.h:52-54`,
  `src/gui/ControlPanel.cpp:1347`, `:1352` and `:2280`,
  `src/sky/PointingModel.h:72` and `src/profiles/ProfileManager.h:22`;
  `D:\astap\astap.exe` is in `src/sky/ASTAPSolver.h:54`, and two `D:`
  AutoStakkert locations in `src/core/AutoStakkertRunner.h:175-178`.
  Counted 2026-10-25 by grepping `src/` for `D:\\`; line numbers drift,
  so re-grep rather than trusting this list. The application does not
  run correctly on a machine with no D: drive, which is most machines.
- **Tags, but no releases.** An earlier version of this entry said `git
  tag` was empty against 58 commits. Neither was true: there are 13
  tags, `v1.0.6` to `v2.0`, against 220 commits on `master` (counted
  2026-10-25). What is missing is a release -- no artifact of any kind
  is attached to any of them. The version numbers used to disagree as
  well (`Version.h` 1.2.3, help-file labels up to v1.2.7, newest tag
  `v2.0`); the owner settled that on 2026-10-25 as **2.0**, and
  `src/Version.h` read `2.0.0` (2.1.0 since phase 48). The `v2.0` tag itself still points
  at `6cb4032` from 2026-10-12, 111 commits back, so a release cut
  from today's tree needs a new tag rather than that one.
- **No installer.** There is `build_all.bat`, which is not something a
  person who is not the author can run.

All of this currently sits inside unstarted phase 20, "Distribution /
ASCOM support", marked VH. That marking hides a cheap and separately
valuable piece of work inside a very hard one, and it is a good part
of why none of it has been started. **Split it out.** Phase 20 is
re-scoped to the distribution half, which is this phase; the ASCOM
half goes to P5.3; and neither remaining piece is VH.

Done looks like: a path root resolved at runtime from the executable
location or from `rig.ini`, with no `D:` literal left in `src/`; a
tag on the commit the release is built from, matching `src/Version.h`;
and one artifact that somebody else could
download and run.

### P5.5 · Lower the CMake floor: effort S [DONE 2026-10-25]

**Status: MEASURED (bench) 2026-10-25. The floor is 3.21, as
`cmake_minimum_required(VERSION 3.21...4.2)`.** Every version below
was built in both configurations with MSVC 14.50, and its compile
flags were read, not just its exit code:

| CMake | Result |
|---|---|
| 3.12.4 | not run: no `-S`/`-B` (3.13+), and it fails the C++20 test below anyway |
| 3.16.9 | builds, but **wrong**: maps C++20 to `/std:c++latest`, a C++23 preview on this compiler |
| 3.21.0 | builds, `-std:c++20`. **The floor** |
| 3.22.6 | builds, `-std:c++20` |
| 4.1.2 | builds with Ninja and the VS 18 2026 generator. This is **VS 2026's own bundled CMake, which the 4.2 floor refused** |
| 4.3.0 | builds; generated `build.ninja` byte-identical to the 4.2-floor one |

What the entry did not foresee: "configures and builds" is not enough
of a test. 3.16 passes it and compiles a different language mode, which
is the kind of quiet difference this project exists to refuse. The
`...4.2` policy ceiling keeps current CMake's behaviour exactly as it
was. Kitware builds below 4.2 lack the VS 2026 generator and need
`-G Ninja`. Ubuntu 22.04 ships 3.22 and 24.04 ships 3.28, though
RadukCapture is Windows-only, so that matters only for tooling.

**Bench. Small.**

`CMakeLists.txt` line 1 is `cmake_minimum_required(VERSION 4.2)`. That
is an unusually recent floor, it will refuse to configure on most
current distributions, and nothing in the file is known to need it. It
is an avoidable barrier in front of anyone who tries to build this,
a future owner on a new machine included, and the comparison counted
it under distribution for that reason.

Done looks like: the oldest CMake that actually configures and builds
this project is established by trying it, and that is the number on
line 1. Guessing a lower number without testing would be worse than
leaving it alone, because the failure would move from the first line
of configuration to somewhere deep in the build.

### P5.6 · The WebSocket parser is the one place memory safety is not theoretical: effort S to M [GATED 2026-10-25]

**Status: GATED (bench) 2026-10-25 — `tests/ws_protocol.cpp`,
`tests/ws_fuzz.cpp` (under AddressSanitizer), `tests/ws_server_loopback.cpp`.
owes: one connection from the real dashboard to the real app, and from
`apex_bridge.py` on the streaming PC if that is still in use — it is not in
this repository and will need the token too.**

What was done, and what changed on the way:

- **The threat was wider than this entry said.** Loopback did not keep
  out the observer's own browser: browsers do not apply the same-origin
  policy to WebSockets, so any page open on the capture PC could connect
  to `ws://localhost:8765` and slew the mount. The token is therefore
  required on loopback too, not only under `RADUK_WS_LAN`.
- **Token:** 32 bytes from `BCryptGenRandom`, 64 hex characters in
  `rig.ini` as `WsToken`, sent as `?token=` (browsers cannot set headers
  on a WebSocket), compared in constant time, never logged. Empty or
  under 32 hex characters admits nobody.
- **Parser** moved out of the socket code into `src/net/WsProtocol.h`.
  Defects fixed: a fragmented command was dispatched as its first
  fragment and the rest dropped; a frame arriving with the handshake was
  discarded; unmasked frames, RSV bits and reserved opcodes were
  accepted; pings got an empty pong; header names were case-sensitive;
  `Access-Control-Allow-Origin: *` was sent. `APEXCommand::Parse` called
  `isdigit` on a signed `char` from the network (undefined for bytes ≥ 0x80).
- **Limits added:** 16 clients (Windows `select()` watches 64 sockets at
  most), a 10 s handshake deadline, an 8 KB handshake, reassembled
  messages held to 1 MB.
- **The fuzzer was checked against planted bugs**, since one that has
  never failed proves nothing: removing the wait-for-whole-frame check was
  caught by AddressSanitizer, accepting surrogates by the UTF-8 reference,
  and dropping continuation frames by the differential. A fourth mutant
  (an off-by-one in the UTF-8 truncation test) survived because it is
  equivalent: the byte it reads is the string's terminating NUL, which
  fails the continuation test either way.

**Bench. Small to medium, and it carries a safety argument, which is
why it sits where it does in the queue.**

`src/net/WebSocketServer.h:83` said it plainly, until P5.6 replaced it
with the token check: the server binds 127.0.0.1 by default and **the
command set has NO authentication**.
`RADUK_WS_LAN=1` exposes it on the LAN (`src/main.cpp:935-944`).
Behind that socket is a hand-rolled RFC 6455 frame parser in C++, with
hand-rolled SHA-1 and base64, reading attacker-controlled length
fields, masking, fragmentation and continuation frames
(`src/net/WebSocketServer.cpp`, 356 lines). The commands it accepts
move the mount.

The comparison's language section is otherwise unkind to the
native-code case: nothing in the gathered field record attributes a
dropped astronomy frame to garbage collection, and the interop
objection fails on arithmetic. **The one place the memory-safety
argument lands is here.** Current CISA and NSA joint guidance lists
C# and Java among the memory-safe languages and does not list C++, and
the convergent industry figure for memory safety as a share of
high-severity defects is around 70%. A hand-written network frame
parser is the exact shape of that bug class, and it is this project's
only network-facing attack surface.

Two pieces of work, and neither substitutes for the other:

1. **Fuzz the frame parser** against malformed, truncated, oversized
   and pathologically fragmented frames. The existing clamps
   (`MAX_WS_PAYLOAD` at 1 MB and `MAX_RECV_BUF` at 2 MB,
   `src/net/WebSocketServer.h:80-81`) are the right instinct and are
   not evidence of correctness.
2. **Authenticate the command path** before `RADUK_WS_LAN` is ever
   used in anger. A shared token is enough. Loopback-by-default is a
   good default and is not a substitute for one.

`docs/SECURITY_REVIEW_2026-07-11.md` already raised this: its
attack-surface table carries the row "WebSocket server :8765
(mount/focuser commands, **no auth**)", and Phase 57 hardened the
parsing (the length clamp and the receive cap above) without closing
the authentication gap. **This phase is the follow-through, not a new
discovery.** The honest counterweight from the report is worth keeping
in view while doing it: a managed-language server with no
authentication would not be safer in practice than a fuzzed C++ one
with a token.

### P5.7 · License: PolyForm Noncommercial is the binding constraint on continuity

**Effort: an owner decision, not code. Nothing here can be done by
writing software.**

`LICENSE` is PolyForm Noncommercial 1.0.0. It is source-available and
it is not an OSI open-source license, because it discriminates by
field of use. Three consequences follow mechanically rather than as
opinion: it is GPL-incompatible, it will not be packaged by any Linux
distribution, and it is unavailable to any contributor whose employer
runs a legal review.

The comparison put a number against the thing this is usually weighed
against. **N.I.N.A. is also effectively single-maintainer**, with
6,467 of its 8,152 commits by one author, about 79%. It is in no
danger of disappearing anyway, because MPL-2.0 plus 78 distinct commit
authors means it can continue without him. This project has 220 commits
from essentially one person and a license that keeps everyone else
out. (An earlier version said 58; it was never right.) **For the
bus-factor risk this project already records about itself, the license is doing more damage than the contributor count
is, and MPL-2.0 is the working proof inside this very category.**

That is the finding. The decision is the owner's, and this entry is
not pretending the decision has been taken:

- **Keep PolyForm Noncommercial.** What it buys is precisely aimed: it
  stops a camera manufacturer shipping this capture engine inside a
  product, while permitting every actual amateur to use, modify and
  redistribute it. If protection from commercial appropriation is the
  goal, it is the correct instrument and the continuity cost is simply
  the price of it.
- **Relicense to MPL-2.0.** Weak copyleft, so the file-level
  protection survives; OSI-approved, so packaging, GPL compatibility
  and corporate contributors all become possible. What is given up is
  precisely the protection above: a manufacturer could ship it, subject
  to publishing changes to the covered files.
- **Dual license.** Gets both, and costs a contributor license
  agreement and somebody to administer it. For a one-person project
  that administration is not free and should be priced before it is
  chosen.

Record the decision whichever way it goes. An unmade decision here
reads as the restrictive answer, because that is what it currently is.

**Decided by the owner, 2026-11-01: PolyForm Noncommercial stays.** The
aim is that nobody takes this work and makes money from it, while anyone
who stumbles on it is free to benefit. That is the first option above.

---

## New debt found today

### D1 · Display device names are not stable — ✅ DONE (`812672a`)
**Severity: high for the layout system. Found 2026-10-12.**

Between two captures in the same session, the monitors re-enumerated:
what was `DISPLAY5, 2, 3, 4` became `DISPLAY1, 6, 7, 8`. The primary
changed name. No cable was touched.

This matters because `WorkspaceLayout` resolves monitors by device name
first, on the explicit assumption — written into the Phase 42 plan as
rule 1 — that device names survive what enumeration order does not. On
this two-GPU rig, **they do not**.

Nothing broke, because the fallback chain ends at the primary and the
caption-reachability check stops anything landing off-screen. But the
saved layout silently stopped matching, and every window would have
collapsed onto the primary on the next launch.

The fix is to match on something stable underneath the name. Options,
in order of preference:

1. `DISPLAY_DEVICE.DeviceID` — already captured, currently unused as a
   key. Needs checking that it is actually stable across this rig's
   re-enumerations, which is a bench test taking minutes.
2. The monitor's EDID / serial, via the Setup API — definitive, more code.
3. Position and resolution as a fallback, which is what a nearest-rect
   match already approximates.

**Until this is fixed, a re-enumeration means pressing `Ctrl+Shift+End`
again to re-save the layout.** Worth a line in the help file now.

### D2 · Stock Win32 chrome — the cheap half DONE 2026-10-17

The three things the deferred entry said were worth keeping are done,
and the measurements moved a long way. Percentage of each window that
is NOT red with night vision on, lower being better:

| Window | was | now |
|---|---|---|
| Help | 60% | **10.7%** |
| AI chat | 88% | **16.0%** |
| GoTo | 98% | **39.2%** |

Done: dark title bars via `DwmSetWindowAttribute` (attribute 20, and
19 for pre-20H1), list-view background and text through `LVM_SETBKCOLOR`
and friends, and `SetWindowTheme(h, L"", L"")` on edits and combos so
the app's own `WM_CTLCOLOR*` brushes are what actually gets used.

Applied through the same enumeration D3 uses, so a window added later
is covered without being registered anywhere, and re-applied on every
night-vision toggle — the list colours follow the mode even though the
title bars do not. Title bars are dark in both modes, which is right:
this app is dark whatever it is doing, and a white title bar was never
correct.

**What is left is buttons, list headers and tab strips**, and it is
left on purpose. All three take their face from `COLOR_BTNFACE` once
de-themed, so stripping the theme trades a themed grey for a classic
grey and changes how they look in DAY mode for no night-vision gain.
Colouring them properly means owner-draw or `NM_CUSTOMDRAW`, which is
the expensive half this entry deferred in the first place. GoTo's
remaining 39% is almost entirely its buttons.

**Phase 132 (planned 2026-11-07) takes part of this.** 132.5 adds hover
and press to the owner-drawn buttons, and 132.6 puts the stock controls
on `DarkMode_Explorer`. Owner-drawn list headers and tab strips are
still in no plan. See the "Not covered" section of
[`Phase132-Plan-Instrument-UI.md`](Phase132-Plan-Instrument-UI.md).

Still the standing judgement: leave them unless they prove annoying at
the eyepiece. `tests/manual-night-vision-coverage.ps1` re-measures the
table above if that question comes up again.

### D3 · Repaint and rescue reach only the layout list — DONE 2026-10-17

`kPlacedWindows` is the roster the workspace places and saves BY NAME,
so it has to be maintained by hand: a saved layout needs a role for
each entry. Three other things had come to depend on it being
**complete**, which is a different and much weaker claim. A window
added without a line there fell silently out of all three.

Measured on the running app: **14 top-level windows of ours, 12 roles.**
`RadukObjectInfo` was the one outside, which is the window the original
note named.

Anything that just wants "all our windows" now asks the OS.
`EnumThreadWindows` returns every top-level window on the UI thread,
filtered to our own class prefix — every class this app registers
begins with `Raduk`, and one that did not would not be ours. Three
uses converted:

| | was | now |
|---|---|---|
| Night-vision repaint | the 12 roles | every window we own |
| `Ctrl+Shift+Home` gather | the 12 roles | every window we own |
| Stranded-window rescue on a display change | the 12 roles | every window we own |

The toolbar strip and the notification bar turned out to be CHILDREN
of the main window rather than top-level, so `RDW_ALLCHILDREN` had
them covered all along; the preview is a child too, for the same
reason.

What is left depending on the list is placement, capture and save,
which genuinely need names. That is a real requirement rather than an
accident, and a window with no role simply is not part of the saved
arrangement.

Verified: `tests/manual-window-coverage.ps1` lists our top-level
windows against the roles and names the gap. The repaint itself was
checked by sampling six window bodies across a toggle — all six moved
together, red-dominant to blue-dominant.

### D4 · The AI runs on CPU — not actionable in code

**Measured again 2026-11-01. Lower priority than the score work, by the
owner's call.** The driver is still 546.01. `OLLAMA_LLM_LIBRARY=cpu` in
the environment is what pins Ollama to the CPU. With it removed, on a
second temporary server, Ollama 0.40.13 found the RTX 2060 through
`cuda_v12`, then crashed at load with `CUDA error: device kernel image is
invalid`, also with `CUDA_VISIBLE_DEVICES=0`. So taking the setting away
is not enough on this driver. `OLLAMA_CONTEXT_LENGTH=262144` is why a 2 GB
model takes 17 GB of RAM, and `OLLAMA_HOST=0.0.0.0` listens beyond this
PC. A newer model on the RTX needs this crash solved first, with a driver
that passes the unified-package check for both cards.

Referenced from several places above and, until now, defined nowhere.

The local model runs on the CPU because the installed NVIDIA driver
(546.01) caps CUDA at 12.3, below what the runtime wants, and the
RTX 2060's 6 GB would in any case only fit an 8B model at 4-bit. Both
halves are environment, not code: nothing in this repository can move
them, and a driver update is entangled with the five-monitor setup that
the two cards currently drive.

Recorded as debt because it bounds P3.6 option A — a larger
assistant model — and because an undefined reference is how a reader
concludes the document is unreliable.

---

<a name="data-sources"></a>
<a name="strategic-review-2026-11-13"></a>
## The 2026-11-13 strategic review, mapped

The owner brought a strategic roadmap review on 2026-11-13 and asked to
add its recommendations unless they were already planned. Its sequence was:
1. stabilize;
2. planetary excellence;
3. hardware;
4. science;
5. professional distribution.

It also proposed releases 3.4 to 4.0, success metrics, and a license review.

**Already planned or built, so not added:**

| Recommendation | Covered by |
|---|---|
| Capture integrity, drops, buffers, a throughput benchmark | 146 (drop ledger, `ser_drop_audit`, 146.2), 135, P4.3 |
| Timestamps, crash recovery | 135.2 (live headers), 141 (SNTP), 146 |
| Tracking and autofocus accuracy and repeatability | 133, 139, 145; clear-night items 47, 53, 58 |
| Structured logging | 155 (CoreLog) |
| Measured values rather than passed tests | 155.2 (the register), 155.4 (the validation mode), 156 |
| A hardware-in-the-loop procedure, field sessions | 156 (the unattended sky run), 133 |
| Seeing assessment, trends, thresholds, reports | 114, 124 (`[STATS]`), 138, 155.4 |
| Capture scheduling by altitude, rotation, derotation and events | 108, 113, 114, 118, 144 |
| Multi-pass autofocus, backlash, curve analysis, planet metrics | 139, 145 |
| ADC assistance, ROI, derotation | the ADC window (item 12), 107, 108 |
| A device abstraction, capabilities, diagnostics | 149.0b, 149.1, 153 |
| Jupiter transits, the Red Spot, mutual events, reports | 137, 141, 143, 144 |
| Satellites: SGP4, passes, element age | 116 to 122, 136, 151.1 |
| Lunar features, libration, mosaics | 97, 115 |
| Observation records with a versioned schema | 48 (`raduk-observation 1`), 143 |
| AutoStakkert, WinJUPOS, ASTAP, Siril, PIPP, PixInsight | `[STACK]`, 108, the solver; SER and FITS are their formats |
| Layered architecture, mount safety apart from the UI | 153, and the architecture document |
| The license | P5.7: decided 2026-11-01, PolyForm Noncommercial stays |

**Added:**
- Phase 157 (reliability qualification);
- 149.6 (RGB sequencing on a mono camera);
- Phase 158 (focus through the night);
- the backlog row in the ranked summary.

**Reopened by the owner and adopted:**
- QHY and Player One cameras (phases 159 and 160);
- deep sky moved after 4.0 (phase 150, with 149.2 and 149.3);
- the release milestones 3.4 to 4.0, with MINOR now marking a milestone.

**Kept as decided:** the installer, updater, beta group and public
documentation stay parked (owner, 2026-11-01:
[`Plan-Installer-And-Release-PARKED.md`](Plan-Installer-And-Release-PARKED.md)).
The review's beginner and advanced modes and its first-run wizard serve
adoption, which the owner has said is not a goal. They are left with the
parked plan.

## The 2026-11-17 ChatGPT review, mapped

The owner brought ChatGPT's "flagship platform modernization" review on 2026-11-17 and asked for each recommendation to be steelmanned, added if it held up, and explored where uncertain. Most of it restates the README and the 2026-11-13 mapping above: the same P0 to P5 programmes and the same 3.4 to 4.0 milestones. Its closing request for a ZIP of the repository does not apply, because the review was done in the repository. Each point was checked against the code.

**Already planned or built, so not added:**

| Recommendation | Covered by |
|---|---|
| Keep the capture thread off disk, serial and locks | The architecture as built (ring buffer, `WriteBuffer`) |
| Multi-hour capture, disk full, camera timeout, independent SER/FITS checks | 157.0 to 157.2, 135.1, 135.3 |
| USB disconnect and reconnect (camera) | 3.3.25: `ICamera::Reconnect`, the emulator's handle now dies on an unplug like the SDK's |
| Focuser safety as mandatory | 161.0 to 161.2, written; release 3.4 |
| `main.cpp` as a testing risk, a layered core | 153 (`AppCore`, the controllers) |
| Adaptive exposure (as a fixed band), seeing-aware runs | 140.1, 140.2, 114 (see 164 below for the adaptive part) |
| Frame quality, ROI, ADC, feature tracking | 107, 109, 157.0c, the ADC window, the quick-look stacker (live, aligned, quality-gated) |
| Focus drift, refocus | 158 |
| Vendor-independent cameras, QHY, Player One, mono, filter wheel, more than one camera | 149.1, 149.4 to 149.6, 159, 160 |
| Guide camera, deep sky | 150, after 4.0 by the owner's word |
| Dew or haze, whether a target is still worth it | `FadeWatch` (133.2), 114's seeing hold |
| Recording windows, session comparison, nightly reports | 113, 144, 124 (`[STATS]`), 143 |
| Observation records, science export, satellites, lunar | 48, 143, 116 to 122, 162, the 3.7 science backlog |
| Keep PolyForm Noncommercial | P5.7, decided 2026-11-01 |
| Don't build ahead of validation | The ranking rule at the top of this file, and `UNVERIFIED.md` |

**Not added, with why:**
- **Multi-region quality analysis while capturing.** That is the stacker's job (AutoStakkert's alignment points). At capture, one figure per frame is what decides a run. *(2026-12-04: the stacker's job is now RadukCapture's own too, as phase 183.4; still not at capture.)*
- **Installer and distribution (its P5).** Parked by the owner, 2026-11-01. Adoption is not a goal.

**Added:**
- **154.0a, moved into release 3.4 by the owner the same day, and written (3.3.26).** The token for hardware commands, which 154.3 already planned, pulled forward on its own. Checked: the rig runs `WsLanOpen=1`, a tokenless LAN client gets every command, and the handshake checks no `Origin`. So a web page on any device on the home network can try to drive the telescope. The review saw an inconsistency between documents; the code shows the gap is real and switched on.
- **157.0d.** A slow-disk fault, and quitting mid-recording, in the fault harness. Both are handled by design, and neither is gated.
- **157.0e.** The focuser re-opened after an unplug, distrusting its position when it comes back different. Explored: EAF owners report losing position on power loss, and the app saves no last position to compare against. The mount gets no automatic reconnect.
- **Phase 164, exploratory.** Whether the best exposure moves with the night's seeing. Clear-night item 55 on three nights decides whether anything is built.
- **A written rule in 152.** The assistant advises and never acts on hardware. True today; written down before a stronger model makes tools tempting.

<a name="platform-review-2026-12-23"></a>
## The 2026-12-23 platform review, mapped

The owner brought a "world-class astronomy platform" review on 2026-12-23. A
first pass turned it into a 63-item review list, kept outside the
repository, each item tagged exists, partial or new. The owner then asked for
it to be aligned with this backlog rather than kept as a second list, and for
a column saying whether an item is limited by the hardware he uses now, "so
later when I add hardware we can note the differences of the limitations
which will help other people learn".

Each row keeps the review list's number, so the two can be read side by side.
Nothing here is queued. A **candidate** (`RC1` to `RC20`) is a review idea
with no home in this file yet; like everything else planned outside
[Next, in order](#next-in-order), it is not work until the owner gives it a
row there, and not all of them will be built. Covered and partial rows point
at the phase or entry that already carries the work, so nothing is
duplicated. The review list's own tags were recalled from project notes; this
pass checked each one against `master` (`8d21864`) and changed 25 of them,
mostly items tagged new that are already built, planned or decided (11, 12, 15
and 8, for example).

**Counts:** 18 covered, 27 partial, 18 new candidates; 18 limited by this rig (RC2 partial since 219.0, RC1 covered since 219.1, row 4 covered since 219.2, row 13 since 220.0, row 10 since 221.0).

### The reference rig, and how its limits are recorded

| Code | Hardware | What it limits |
|---|---|---|
| **AZ** | Celestron NexStar 8SE, alt-az fork, direct serial | The field rotates during a long exposure, so deep-sky subs stay short. No meridian flip and no polar alignment exist on an alt-az mount. The gear train shows altitude slack and azimuth drag (the 2026-12-17 and 2026-12-20 nights: "azimuth lags its motor", phase 218's altitude catch-up) |
| **UC** | ZWO ASI678MC, uncooled one-shot color (IMX678, 2.0 µm, RGGB) | No set-point cooling, so darks match only at the sensor temperature of the night. RGB comes from the Bayer filter, not a wheel. The Detail meter cannot read below about 0.8" at 0.2"/px (185.1b), so it ranks runs rather than measuring against the telescope's 0.57" |
| **SF** | 2032 mm at f/10 with 2.0 µm pixels | 0.203"/px and a 12.99' x 7.31' full-sensor field: few reference stars per field (multi-star work needs a catalog to about mag 14, 94.5), and the sampling is already finer than Nyquist for 203 mm, so drizzle gains nothing |
| **AP** | 203 mm aperture | The faintest target the rig can record, which decides whether a predicted close approach is observable at all |
| **EAF** | ZWO EAF on the SCT focus knob | The focuser keeps no position across a power loss (157.0e distrusts it on reopen), and the knob moves the primary mirror, with backlash (clear-night item 78) |

**When the hardware changes, add a column; don't edit this one.** Name the
new column for the rig (for example "EQ mount, cooled mono") and fill each row
with *Lifted*, *Changed* or *Same* and a few words of why. Kept side by side,
the two columns show what a hardware change actually buys, which is what
someone choosing hardware for planetary or deep-sky work wants to know. The
same rows feed the wiki page Hardware Compatibility.

### Track 0: foundation and reliability

| # | Review item | Match | Existing entry | Limited by this rig |
|---|---|---|---|---|
| 1 | Real-sky validation of planet lock, CHASE, LOCATE and autofocus | Partial | 208 (clear-night items 145, 146), 176, 211, 218, 198.5 (item 108), items 79 to 82. The code is on `master`; the sky checks are owed | Partly (AZ): some of the 2026-12-17 failures are mechanical; see 2 and 3 |
| 2 | Azimuth lag during calibration, and a refused ALIGN shown on screen | Covered: **RC1**, built as **219.1** (2026-12-24) | Seen on 2026-12-17 ([results](Sky-Night-2026-12-17-results.md): "azimuth lags its motor"). A refused ALIGN already warns on the bar (`doAlign`). 219.1 names an azimuth-lag calibration failure as drag at the mount (clutch, cables, dew strap, balance), says on a repeat that a retry will not fix it, and warns when a passing calibration saw azimuth lag (`AzLagWarning.h`, `GuideCalibration::azLagSec`); clear-night item 176 | Yes (AZ): azimuth drag in the 8SE's gear train; the fix is mechanical |
| 3 | Altitude anti-windup and gear preload | Partial: **RC2**, software half built as **219.0** (2026-12-24) | Builds on 218.0 (altitude catch-up and the calibration preload) and `LockAltSlackTakeUpAs`. 219.0 gives a centring left centred the fast band LOCKED has, the gear train's windup brake (`AltFastBandOn`; the 2026-12-19 20:15 runaway); clear-night item 175. 219.3 ends every app GoTo with the altitude gears lifting the front-heavy tube (`AltApproach.h`, `GoToAltApproach`); clear-night item 178. Balance on the dovetail is the owner's, at the mount | Yes (AZ): altitude gear slack. Preload is a mechanical fix, not code |
| 4 | Hardware recovery hardening: camera, mount, EAF | Covered: the mount's reopen built as **219.2** (2026-12-24); the EAF on Bluetooth while its cable is out, **222.0** | 46 (`[HW]`), `ICamera::Reconnect` (3.3.25), 157.0e (EAF reopen), #354 (a lost NexStar link locks moves), 157's fault table. 219.2: while the link is lost the mount's serial port is reopened (8 s, 16, 32, then every minute), moves staying locked until STOP; clear-night item 177. A different COM port after a replug is still a manual reconnect | Partly (EAF): no position across a power loss |
| 5 | A reproducible session record: settings, target, pointing, quality, focus, processing | Partial | 48 (observation record), 143, 196 (`telemetry.db`), 203 (SER records), 185.1b and 188.1b (detail and seeing in the record). Processing settings follow 183 | No |
| 6 | A formal release gate tied to the clear-night list | Covered | 180 (the feature table by evidence, `sky_confirmations.jsonl`), 155.4, each milestone's acceptance, [Release-3.4-Readiness](Release-3.4-Readiness.md), `tools/sky_proof.ps1` | No |
| 7 | Installer, dependency and hardware discovery, guided setup, sample data, config backup, update notice, rollback | Covered (parked) | P5.4 and [the parked plan](Plan-Installer-And-Release-PARKED.md), 179. The emulator build is the sample-data mode; 206.0 backs up `telemetry.db`. Unparking is the owner's call | No |
| 8 | Beginner, Advanced and Expert levels of the UI | Covered (decided) | Left with the parked plan in [the 2026-11-13 mapping](#strategic-review-2026-11-13) (adoption is not a goal); 207.1's tabs come after release 3.4 | No |
| 9 | Review the PolyForm Noncommercial license | Covered (decided) | P5.7, decided 2026-11-01 | No |

### Track 1: planetary imaging

| # | Review item | Match | Existing entry | Limited by this rig |
|---|---|---|---|---|
| 10 | Target profile on selection: diameter, alt/az, central meridian, Red Spot, moons, shadow transits | Covered: built as **221.0** (2026-12-24) | 92 (object panel), 3 (apparent size), 137 (central meridians, Red Spot, moon and shadow events), 141, 214; 221.0 puts them on the object panel at once (AZIMUTH, WHERE, LIT, CENTRAL MERIDIAN, RED SPOT, ON THE DISC, NEXT). 215.0 (the Red Spot's own events and the main view's dock line) built as 225.0 (2026-12-25), from JUPOS's measurement database | No |
| 11 | Capture length from rotation, and a starting exposure and gain | Covered | 108 (the derotation limit), 140.2 (per-planet exposure bands), 198 | No |
| 12 | Atmospheric dispersion guidance by altitude | Covered | 35 (the ADC window), 168 (RGB ALIGN corrects the dispersion it computes) | No |
| 13 | Guided capture checklist: ROI, focus, histogram and clipping, derotation-aware plan | Covered: built as **220.0** (2026-12-24) | P1.1 (READY), 139.3 (NOT NOW), 36, 108. 220.0 puts them in one list before REC (`RecChecklist.h`, `E`), which never blocks RECORD; clear-night item 181 | No |
| 14 | Seeing monitor: sharpness, limb, detail, jitter, focus drift, transparency, plotted live | Partial | 188 (seeing in arcseconds, shake detector), 185, 114, 124, 138, `FadeWatch` (133.2), 212 (the telemetry deck) | Partly (UC): the detail floor of about 0.8" on a color sensor |
| 15 | Seeing-gated capture: record the good stretches, pause through the bad | Covered | 114 (a sequence waits for the sky and ranks its runs), 182 (stop on poor seeing), 186 (retro-record) | No |
| 16 | In-app processing: inspection, ranking, multi-point alignment, stacking, wavelets, deconvolution, RGB alignment | Partial | 183 (183.0 live stack finished, 183.4 multi-point, 183.5 deconvolution, 183.6 speed), 168. AutoStakkert stays the final stacker until Gate G1 | No |
| 17 | Stacking percentage, manual frame rejection, drizzle, GPU, non-destructive history | Partial | 183.6 (speed). Drizzle is not planned (183's plan). Left: manual rejection and a processing history | Partly (SF): at 0.203"/px drizzle gains nothing; an undersampled rig would want it |
| 18 | Raw frame, live stack and final image side by side | New: **RC3** | Builds on 183.0's live stack | No |
| 19 | Comparison against a labeled reference image | New: **RC4** | Builds on 216 (frames matched to the LRO map) for the Moon; nothing for planets | No |
| 20 | Lunar Explorer: click to target, terminator tracking, libration, suggested targets | Partial | 115 (lunar feature targeting), 162 (162d names, 162e tonight's lit Moon, 162f's suggestion, planned), 211, 216 | No |
| 21 | A cumulative lunar atlas of what is captured | Covered | 162, 162h (footprints, clear-night item 103) | No |
| 22 | WinJUPOS-compatible timestamps and naming | Covered | 192 (#396, off by default) | No |
| 23 | Native multi-video derotation, orientation, combined sessions | New: **RC5** | WinJUPOS does this today, fed by 192 | No |
| 24 | Planetary animations and Jupiter rotation time-lapses | Partial | 215 (Jupiter turning, from the owner's images; planned). The Red Spot GIF pipeline lives outside the app | No |

### Track 2: public observatory

| # | Review item | Match | Existing entry | Limited by this rig |
|---|---|---|---|---|
| 25 | Audience Mode: a separate full-screen view, no dialogs or errors | Partial | 104 (the share view on the audience screen), 42 (the five-monitor workspace), Dash under 166 | No |
| 26 | Live image evolution: frame count, best frames, stack improving | Partial | The quick-look stacker, 183.0. Left: the counts and progression shown for an audience | No |
| 27 | Overlays: Red Spot, moons, shadows, lunar features | Partial | 137's events, 162d's lunar names. Left: labels on the live image | No |
| 28 | Educational object panels | Covered | 92, 214 (#442, rotating facts) | No |
| 29 | Presenter controls, so the operator stays in charge | New: **RC6** | | No |
| 30 | Tablet and phone viewers on the local network, tokens, read-only guests, local only | Partial | Dash, P5.6 and 154.0a (a tokenless LAN client can watch and stop only), loopback by default. Left: a guest that cannot stop either | No |
| 31 | A public image refreshed every 10 to 30 seconds, apart from acquisition | New: **RC7** | | No |
| 32 | Tonight's gallery with a QR take-home page | New: **RC8** | The repository's `gallery/` is a static page, not a per-night one | No |
| 33 | Star Party Planner: an order from altitude, Moon phase and conditions | Partial | 163 (the night plan for planets and stars), 118, 182.2 (the Tonight tab) | No |
| 34 | Telescope Tour Mode: announce, map and slew, explain, live, final image | New: **RC9** | Builds on 213 (the sky map) and 182 (GOTO + RUNS) | No |
| 35 | Presenter script at child, beginner and enthusiast levels | New: **RC10** | | No |
| 36 | Ask the astronomer: visitors submit questions | New: **RC11** | Builds on the assistant (50, 152) | No |
| 37 | Visitor achievements | New: **RC12** | Low value for one operator (the review list's own note) | No |
| 38 | End-of-night report: targets, best images, counts, quality, weather, events | Partial | 124 (`[STATS]`), 143 (the nightly sheet), 171 (REPORT), the sky-night results in `docs/` | No |

### Track 3: near-Earth objects

| # | Review item | Match | Existing entry | Limited by this rig |
|---|---|---|---|---|
| 39 | NEO dashboard: size, distance, speed, magnitude, motion, closest approach, visibility, difficulty, fit to the gear | Partial | 128 (NEOs on the sky map), 121 (Horizons targets) | No |
| 40 | A predicted close approach told apart from a real chance to observe it | Partial | 128's count line, which explains the magnitude limit | Yes (AP, SF): the faint limit and the small field decide it |
| 41 | Acquisition: ephemeris, predicted field motion, GoTo, short exposures | Covered | 121, 122 (image-only tracking), 127 | No |
| 42 | Moving-object detection against registered star fields | New: **RC13** | | Partly (SF): few reference stars in a 13' x 7' field |
| 43 | Astrometry: WCS centroids, mid-exposure UTC, residuals | New: **RC14** | Builds on 47b (`PixelWCS`), 110, P5.1 (midpoint stamps), 191 (timing against GPS); 33 (photometry) is planned | Partly (SF, AZ): few reference stars, and a field that rotates |
| 44 | MPC-format export | New: **RC15** | Needs RC14, 191 and an MPC observatory code | Partly: inherits 43's limits |
| 45 | Orbit visualizer with a time slider | New: **RC16** | | No |

### Track 4: deep sky (after 4.0, phase 150)

| # | Review item | Match | Existing entry | Limited by this rig |
|---|---|---|---|---|
| 46 | Multi-star autofocus with FWHM and HFR | Partial | 31/32 (single-star HFD and FWHM, done), 150. Multi-star waits on a catalog to about mag 14 (94.5) | Yes (SF): few stars in the field |
| 47 | Exposure sequencing, gain and offset, cooled-camera temperature control | Partial | 149.2 (cooling), 149.3 (long exposures), 150 (sequences) | Yes (UC, AZ): no cooler, and field rotation caps the exposure |
| 48 | Calibration capture: darks, flats, bias, dark-flats | Partial | 173 (RUN DARKS), 150 (the calibration library) | Partly (UC): darks match only at the night's sensor temperature |
| 49 | Filter wheel, PHD2 guiding, rotator | Partial | 149.5 (EFW), 149.4 (a second camera), 150 (guiding on a star). No rotator is planned | Yes (UC, AZ): RGB comes from the Bayer filter; on alt-az, guiding without a rotator still leaves field rotation |
| 50 | Meridian flip | New: **RC17** | Not applicable here. 175 handles the alt-az meridian crossing for PLANET LOCK, which is a different problem | Yes (AZ): no flip exists on an alt-az mount; recorded for an equatorial mount |
| 51 | Plate-solve framing and auto-centering | Covered | 209 (POINT SOLVE), 110, 47 (click to recentre), 123, 30 (push-to) | No |
| 52 | Framing assistant: the sensor's field over a star map, rotation, mosaic panels | Partial | 213 (the sky map), 97 (mosaic plan and runner). Left: the field drawn with its rotation | Partly (AZ, SF): the field turns through the night, and the Moon needs 18 panels |
| 53 | Multi-night projects: target, rotation, settings, integration time | Partial | 162 (the Moon as a project of many months), 150 | Partly (AZ): the field angle differs each night |
| 54 | Native deep-sky processing: calibration, registration, integration, color, stretch | New: **RC18** | After 150, and after compatibility with existing tools | Yes (AZ, UC): little long-exposure data to process on this rig |

### Track 5: intelligence and data

| # | Review item | Match | Existing entry | Limited by this rig |
|---|---|---|---|---|
| 55 | Observatory assistant through Leoben: measured against predicted, never moves hardware without an OK | Partial | 50/12b (Ollama), 152 (the written rule: it advises and never acts on hardware), 165 | No |
| 56 | Atmospheric history: seeing, transparency, temperature, humidity, dew point, focus, altitude, quality | Partial | 196, 205 (the rig model), 189 (thermal), 138, 174 (the temperature focus model) | No |
| 57 | Replay engine: reopen a session and rebuild its processing | Partial | 155.5 (the replay camera with real clips), 196.2 (pixel samples), 203.4 (best-frames clips), 48 | No |

### Track 6: architecture and ecosystem

| # | Review item | Match | Existing entry | Limited by this rig |
|---|---|---|---|---|
| 58 | One target model for planets, Moon, asteroids, satellites, DSOs and stars | Partial | `SkyObject` covers the planets, Moon, Messier objects and bright stars; satellites (`Sgp4.h`, 116) and Horizons targets (121) keep their own types | No |
| 59 | A gradual move to core, astronomy, imaging, hardware and observatory modules | Covered | 153 (`AppCore` and a controller per subsystem, staged) | No |
| 60 | A local API layer with operator, audience and remote clients | Partial | The WebSocket command path with tokens (P5.6, 154.0a), 154 (fuzzing), 166 | No |
| 61 | More cameras and wider ASCOM mount and focuser support | Covered | 149, 159, 160 (release 3.6), P5.3 | No (adding hardware is how a limit above is lifted) |
| 62 | Plugin architecture | New: **RC19** | | No |
| 63 | Optional community gallery, never required | New: **RC20** | Low value for one operator (the review list's own note) | No |

**What the review missed, from its own notes:** the live-sky problems of
December are mechanical (altitude slack, azimuth drag), and no software track
fixes them. RC1 and RC2 carry the software half; the mechanical half (gear
preload, azimuth drag) is the owner's at the mount, and belongs beside
Track 0. The review's flagship, "the Jupiter Experience", is items 1, 13, 14,
18, 25, 26, 27, 31, 32 and 38: three of them are candidates (RC3, RC7 and RC8), and the rest are
built or partial.

## Data sources

**Reviewed 2026-11-11.** Evidence and sources in
[`Data-Sources-2026-11-11.md`](../research_notes/Data-Sources-2026-11-11.md).
The ranking axis is this project's direction, not scientific standing:
the world's best archives mostly answer questions nobody asks while
recording Jupiter.

| Source | Decision | Where it lands |
|---|---|---|
| CelesTrak OMM, with `stations`, recent launches and ISS supplemental elements | **Pull, replacing TLE** | Row 36 |
| ASTAP D80 star database | **Pull, before the next clear night** | Blocked on weather, item 3. It also meets Phase 94.5's own return condition, a catalog already on the rig, so 94.5 would never need Gaia |
| Horizons moon vectors, cached at dusk | **Pull, per Jupiter night** | Row 37 |
| 7Timer seeing, Open-Meteo 200/250 hPa wind | **Pull, in Leoben** | Row 38 |
| meteoblue seeing | Hold | Only if row 38's log shows the free sources have no skill here |
| IERS UT1 and leap seconds | No | B4 instead |
| JPL DE440, MPC orbits, NOAA SWPC | No | Horizons and Meeus cover the first two; the third returns only with H-alpha solar imaging |
| Gaia DR3 or DR4 in bulk, MAST, Pan-STARRS, VizieR, more SIMBAD | No | Deep sky ranks below every bright target. Gaia DR4 (due 2026-12-02) reaches this app only through ASTAP's catalogs |
| ESO, HEASARC, NRAO/ALMA, LAMBDA, NED, Exoplanet Archive, SDSS, NOIRLab, CADC, simulation archives, ADS | Never | Not this instrument's questions |

## Ranked summary

Updated 2026-10-25; the Done table carried to 2026-11-15, plus the merges of 2026-12-13 and 14. Everything above the line is finished and pushed;
the ranking below it is what to pick up next.

### Done

| Item | Shipped as |
|---|---|
| AI assistant stopped answering (P0.1) | HTTP status checked before token reading; errors surfaced |
| Status panel bleed (P0.2) | Status moved to its own window, out of the GDI strip |
| Map selection sets the GoTo target (P1.2) | `b192682` |
| READY as a modal, everything else dimmed (P1.1) | `8cdf3ef` |
| Display identity (D1) | `812672a` — matched on device interface path |
| Wiki + doc cleanup (P4.2) | `43e915e` — 26 pages |
| Histogram accuracy, bench half (P2.0) | `898c546` + the test suite that gates merges |
| Overlay hide on `U` (P3.2) | `ffe917d` |
| Status telemetry: all drives (P3.1b) | `fb99470` |
| ADC alignment tool (phase 35) | `9360842` — gated on *ADC fitted* |
| Five-monitor workspace finished (phase 42) | `66d62a1` |
| Sensor analysis / smart histogram (phase 36) | `665bb78` |
| Write buffer sized to the run, not a flat 512 | `8a8214e` — 292 MB/s drive measured, dips to 141 |
| Recording moved off the render loop onto the capture thread | `37b8c50` — the loop capped it near 62 fps |
| Scope position telemetry: lamp, status row, SER sidecar | `84bdf32` |
| LIVE-line telemetry on the status window | `9e018fd` |
| `Ctrl+Shift+End` confirms the save, after verifying the file | `a59aa50` |
| Xbox controller feasibility checked on the machine | `8fed05a` — works; needs an adapter, no Bluetooth here |
| Mount controller as a gamepad (P3.5) | ❌ dropped — the panel is fine as it is |
| Help and sky map text scale with the window (P3.3 part, P3.4) | `ef736e1` |
| Observing site moved to the map's upper left, at full precision | `20385c1` |
| Share view for a second screen (phase 89) | `c48c6de` — Shift+V, workspace role `share` |
| The emulator gets a field of view (phase 91) | `4af73e6` — angular sizes, cap lifted to the full sensor |
| Share view focus trap, and the sky map's dead F11 | `6ba0167` — `WM_GETDLGCODE`, and `Ctrl+Shift+V` |
| A second sky map (phase 90) | Shift+M, `skymap2` role on the control screen |
| Write path proven at 293 MB/s, zero drops | `9f886d6` — discharges clear-night item 13 |
| Emulator delivers 120 fps, cap lifted (P4.3) | `99140bc` |
| `[PERF]` log behind `RADUK_PERF=1` | `9f886d6` |
| Night-vision chrome, cheap half (D2) | `9f886d6` — Help 60%→10.7%, AI 88%→16%, GoTo 98%→39% |
| Assistant told the truth about the rig (P3.6 C) | `545cbf9` — the prompt had the wrong pixel pitch since June |
| Object panel (phase 92) | `be572c2` + `c3b567b` — Shift+I, and four defects the unread database was hiding |
| Knowledge base reachable at last (92a) | `b97902d` — sqlite3.dll shipped; `sqlite3_open` needed `sqlite3_initialize` |
| SIMBAD distances: 9 → 107 objects | `190b001` — invalid query, wrong row names, and a counter that lied |
| Histogram shows peak level, not the clipped fraction | `228bd4e` + `ab408b6` |
| Full-sensor frame rate — P4.4 diagnosis corrected | `bc88296` — the preview was never slow |
| Preview stops re-deriving pixels it already has | `bc88296` — 27.1 ms → 2.0 ms at the full sensor |
| Emulator defocus blur, 556 ms → 190 ms (P4.4a) | `ecd165c` — proved pixel-identical |
| AI chat text scales with the window (P3.3) | `179f8aa` |
| GoTo panel scales; object names fixed (P3.3) | `dbc4832` — the catalogue had shown first letters only |
| Repaint and rescue find every window (D3) | `a4b50a9` — 14 windows, 12 roles |
| Assistant reads the project's notes and its own past (P3.6 B) | `85b9d51` — 16 documents, 6 session logs, 8.3 KB prompt |
| Variable-rate slewing (P3.6 list item 1) | `eef6c25` — gated by `tests/slew_variable.cpp` |
| An empty NOTES box can no longer erase a profile's note | `202822f` — the guard saturn.ini needed in `f2f2edc` |
| Apparent size for the planets (list item 3) | `f4f4bda` — computed from the ephemeris, gated by `tests/planet_apparent_size.cpp` |
| Connect / disconnect all hardware (phase 46) | `[HW]` button + `MountProxy`, gated by `tests/hardware_link.cpp` — **built and gated, not wired: the button has never been pressed in the running app** |
| Click to recentre (phase 47, list item 4) | `Ctrl`+click, through the phase 51 calibration, gated by `tests/recentre.cpp` |
| West and south jogs did nothing on the emulator | `b0015dc` (merged as #21) — a signed rate looked up as preset 0, "stopped"; gated by `tests/mount_jog.cpp` |
| The mount panel: a clipped plot, and a D-pad that never existed | `9db7cd7` (merged as #22) |
| Lower the CMake floor (P5.5) | `48e53a9` — 3.21, found by building |
| Real sky in the emulator, 94.1-94.3 | Point sources, live planet sizes, a Moon with a terminator |
| Single-star HFD and FWHM (31/32 part) | `82a9588` |
| Visual system that survives the dark (96.1-96.5) | `0014d8b` to `b3e5996`; 96.4b still needs eyes on a screen |
| Solar and lunar framing, mosaic execution (34, as 97-97.5) | `c3b35bc` to `d00ec7e` |
| Camera panel review, dead code sweep, docking deleted (98-100) | `8e98465`, `284f811`, `7b45026` |
| Panel state restored, dead buttons wired (101-102) | `40e99d2`, `c2ed80b`, `2fce14a` |
| Object panel and share view text fit their windows (103-104) | `e454f72`, `857592b` |
| The recording timer counts (105) | `3b3b40a` |
| The gate builds all its tests | `faa3585` (#66): four tests had never compiled under `run-tests.ps1` |
| FITS output (phase 106, row 18) | Cube, FRAMES table, `SER`/`FITS` selector, `[STACK]`, `Shift+K`. AutoStakkert opens a cube by hand, not headless, so `[STACK]` shows its window. **Siril has not opened a file**: checklist 29 |
| Fuzz the WebSocket parser, token on every connection (P5.6) | `137dc5c` — gated by `tests/ws_protocol.cpp`, `ws_fuzz.cpp`, `ws_server_loopback.cpp`; the real dashboard connected and jogged the mount 2026-10-25, **owes one remote stop seen to work** |
| AppCore and the headless harness (153.0) | #157 (3.3.10) |
| Autofocus, recording and Autorun controllers (153.1 to 153.3) | #158, #159, #161 (3.3.11 to 3.3.13) |
| Focuser safety, stop wins, threads, overshoot (161.0a to 161.2) | #160 (3.3.14) |
| CALIBRATE FOCUS, the routine (161.3), and AE between autofocus's stages | #160 (3.3.14); its run on the sky is clear-night item 59 |
| Focus temperature model fits within a night (the 2,947-step ask of 2026-12-12) | #346 |
| Gallery of captured images | #349 |
| Focus and temperature window text follows the window | #350 |
| SER record database (203 A.0, A.1) and SER file management with a golden archive (203.3) | #351, #355; not yet sky tested |
| Dash shows only what the app sends (C.0, C.1) | #352; not yet sky tested |
| `autofocus_saturn` runs its 22 runs at once | #353 |
| Mount safety S3 to S5 | #354; clear-night items 99 to 101 |
| Autofocus run history in `Shift+T` (174.6) | #357; clear-night item 102 |
| Moon map footprints, yellow and green (162h) | #359; clear-night item 103 |
| Autofocus maths: review fixes, Monte Carlo harness, wiki rewrite | #360; bench only |
| Writers and shutdown survive close, crash and STOP | #356; clear-night item 104 |
| SER record written at every run's end, best-frames clips, the safe-to-delete guard (203.1, 203.4, 203.5) | #365, #361, #366 |

---

<a name="next-in-order"></a>
<a name="open-pull-requests"></a>
### Open pull requests

**Checked 2026-12-15: two open, both drafts**, #389 (release 3.4's
version and notes, held by the owner, who deferred the cut on
2026-12-15) and #391 (debt C4, closing waits for side jobs). #362, #363
and #367 merged on 2026-12-14, and #333 on 2026-12-12; see [Next, in
order](#next-in-order).

**Checked again 2026-12-14: three open**, #362 (draft), #363 and #367.
#356, #357, #359 to #361, #365 and #366 merged since the last check; see [Next, in
order](#next-in-order) for both lists.

**Checked 2026-12-13: two open**, #356 (draft) and #357. #349 to #355
merged the same day.

**Checked 2026-12-10: none open.** All three of 2026-11-29's were
resolved, and the forty or so pull requests of 2026-12-05 to 2026-12-07
(#276 to #315) are merged, the last being #315 (phase 198) at `c97643a`.

**Checked 2026-11-29.** Two drafts had sat unmerged since mid-November;
both were brought up to date with `master` and queued rather than closed.

| PR | What it is | State | Resolution |
|---|---|---|---|
| [#269](https://github.com/RadukIRL/RadukCapture/pull/269) | The sky map zooms on the picked object; `tests/ui-tour.bat` | Draft, CI running | Merge first (3.3.122) |
| [#142](https://github.com/RadukIRL/RadukCapture/pull/142) | 132.10c: the dashboard's panels follow the roles and night vision (opened 2026-11-12) | Draft, revived 2026-11-29: `master` merged in, one style conflict resolved, version and Help row added | Merge second (3.3.123). Its 6.27% to 0.29% figure was measured on the 2026-11-12 page |
| [#162](https://github.com/RadukIRL/RadukCapture/pull/162) | 161.4a and 161.5b: the fine pass refitted, with an error bar (opened 2026-11-14) | Draft, revived 2026-11-29: `master` merged in, the fine pass keeps 155.4b's records | Merge third (3.3.124), on a green `autofocus_saturn` |

Earlier, checked against `master` at `2fb9c5e` on 2026-11-11:
Checked against `master` at `efa41ff` on 2026-11-15.

| PR | What it is | State |
|---|---|---|
| [#162](https://github.com/RadukIRL/RadukCapture/pull/162) | Phase 161.4a and 161.5b: the fine pass refitted, its region from focus, `AutofocusChannel=green` (3.3.15) | Draft; CI green on 161.4a's final commit, running on 161.5b |

Merged since the last check (2026-11-13 to 2026-11-14): #157 (153.0, AppCore and the headless harness), #158 (153.1, `AutofocusController`), #159 (153.2, `RecordingController`), #161 (153.3, `AutorunController`), #160 (phase 161's plan, 161.0a to 161.3, and AE between autofocus's stages). The table this replaces, of 2026-11-11 (#129 to #131, #91, #95), was all resolved that week.

Checked against `master` at `efa41ff` on 2026-11-15 (#162 has since been revived; see the 2026-11-29 table):

| PR | What it is | State |
|---|---|---|
| [#162](https://github.com/RadukIRL/RadukCapture/pull/162) | Phase 161.4a and 161.5b: the fine pass refitted, its region from focus, `AutofocusChannel=green` (3.3.15) | Draft; CI green on 161.4a's final commit, running on 161.5b |

Merged since the last check (2026-11-13 to 2026-11-14): #157 (153.0, AppCore and the headless harness), #158 (153.1, `AutofocusController`), #159 (153.2, `RecordingController`), #161 (153.3, `AutorunController`), #160 (phase 161's plan, 161.0a to 161.3, and AE between autofocus's stages). The table this replaces, of 2026-11-11 (#129 to #131, #91, #95), was all resolved that week.

### Next, in order

**Adopted by the owner 2026-12-13; proposed 2026-12-10.** This is the live
order. The owner's words, 2026-12-13: "Indoors, no sky: the full-sensor
throughput test (Ctrl+Shift+T), the sky self-test's limits and park
position, measuring focuser slack, and pulling the Dec 5/6 log from
StarMachine. Fix that night's leftovers: the lost alignment and the startup
watchdog stopping falsely after 8 seconds. The drift readout is built but
not yet sky tested. One clear night, one build, by the checklist: items 78
to 82 plus today's new ones (mount safety 99 to 101), on Thursday at the
earliest. Then features: focusing a planet from far out, the stacking
harness against AutoStakkert, then release 3.4. Jupiter's mutual events
this season may need to jump the queue."

The order below was proposed 2026-12-10 and is kept as proposed, with the
owner's changes of 2026-12-13 marked. Background: the order before it was
last rewritten 2026-11-29 (items 0 to 0d added 2026-12-05); since then
#276 to #315 merged, and the night of 2026-12-05/06 produced 26 REPORT
hand-offs, triaged in `reports/Sky report triage
2026-12-06.md`. Most of
what merged after that night is waiting on a sky, so the order puts
evidence ahead of new features:

1. **Indoors, no sky needed.** Run 146.4's throughput test (`Ctrl+Shift+T`)
   at full sensor; fill the sky self-test's SET UP FIRST (LIMITS, PARK HERE,
   #313); measure the focuser's slack (clear-night item 78); pull the full
   2026-12-05/06 log from StarMachine (triage item 5).
2. **Fix what that night left open.** The lost alignment and the startup
   watchdog's false stop 8 s in (triage item 5); the live alt/az readout with
   drift since Quick Align (triage item 6). **Item 6 built 2026-12-12 as
   phase 201** ([plan](Phase201-Plan-Pointing-Drift.md)), not yet sky tested
   (clear-night item 93). **Item 5 built 2026-12-24 as phase 199.3**, bench
   only: the startup watchdog's false stop (armed at connect, fed only once
   the window's loop ran 14 s later) and a lost alignment from the site and
   clock pushed onto an aligned mount when the connect's one alignment read
   went unanswered; clear-night item 172. The night's full log was never
   needed: the report's own tail held both.
3. **One clear night, one build, by the list, Thursday 2026-12-17 at the
   earliest (the owner, 2026-12-13).** Clear-night items 78 to 82
   (focuser slack, PLANET LOCK at the meridian and with a lagging tube,
   LOCATE and the sky self-test, REFINE), plus **99 to 101**, the mount
   safety added 2026-12-13 with #354 (a satellite pass the Sun guard
   refuses, a solar session that ends, the mount's cable pulled). The
   other items added 2026-12-13 go on the same build: **102**, autofocus
   runs in the Focus and temperature window (#357); **103**, the Moon map's
   yellow and green footprints (#359, needs the Moon up); and **104**,
   closing and crashing mid-recording (#356; indoors is fine, so it need
   not wait for the night). Numbered in merge order on 2026-12-13 and 14.
   Run with
   `tools/sky_proof.ps1`; every result filed through REPORT's checklist
   so `docs/sky_confirmations.jsonl` fills itself.
4. **Then features:** 198's MVP2 (focus a planet from far out), 183.3's
   stacking harness against AutoStakkert, then release 3.4. **MVP2 built
   2026-12-14 as phase 198.5** (Shift+click AUTO FOCUS), bench and
   emulator only, not yet sky tested (clear-night item 108, which can go
   on item 3's night). The owner kept both of its choices on
   2026-12-14 ("Yes keep both"): exposure held at the focus preset, and
   LOCATE not run before it. **183.3's harness built 2026-12-14**, bench
   only: `--tool stack_harness` on the fixed test set needs StarMachine
   and AutoStakkert (clear-night item 109, indoors), and its result is
   Gate G1. Galilean mutual
   events (141) are bound to the 2026-27 season and may need to jump the
   queue. The 2026-12-10 proposal also listed 196's next stages here.
   **The owner queued 196.2 next on 2026-12-14** ("Queue 196.2 next"):
   pixel samples per run, a 300-frame clip, best and worst five frames
   and a stack thumbnail kept beside `telemetry.db`, so the stacking
   harness can test on real frames after the SERs are deleted. **Built
   2026-12-15**, bench only, not yet sky tested (clear-night item 110).
   196.3 and 196.4 are not queued until the owner places them.
5. **Phase 204: flights overhead (the owner, 2026-12-19).** "I want a phase
   to bring in FAA flight data so when a plane flies overhead we see it and
   know that it is a flight", fed "from a direct source never from
   Elminster", with "an indicator on the main view screen for flight data
   and color green if active and red if down". Plan:
   [Phase 204](Phase204-Plan-Flights-Overhead.md). **204.0 built
   2026-12-19** (the adsb.fi feed and the `FLIGHTS` indicator; clear-night
   item 137, indoors first). Next: 204.1 (where each aircraft is in the sky
   from the site), then 204.2 (the map and an on-field label, after #414),
   204.3 (the recording's tag, for the golden archive) and 204.4 (a warning
   before a crossing).

6. **Phase 207: the view layout contract (the owner, 2026-12-19).** "be
   intent driven with the redesign. We have lots of other features that
   overlap into the UI. Clip. Ghost. the Reticle. and eventually the other
   tabs too." **207.0 built 2026-12-19** for the main view (#429): the dock,
   the tool row, one home per reading, the clock under the telemetry, and
   [the contract](View-Layout-Contract.md) every feature follows. **Next,
   after release 3.4** (the owner, 2026-12-19: "Tabs after release"):
   **207.1**, the panel's tabs (CAMERA, FOCUS, MOUNT, OUTPUT) and the other
   windows under the same contract: classify every control and readout,
   give each one home, drop the repeats, and add each to `view-roi.scn` or a
   scenario of its own.

7. **Phase 215: Jupiter turning, from the owner's images, and the Red
   Spot's next event (the owner, 2026-12-20).** "Plan a phase that has the
   view panel show Jupiter rotating. We are going to use my images for
   this", "It needs to predict GRS events" and "So when Jupiter shows it's
   always telling the viewer when the next GRS event is". Plan:
   [Phase 215](Phase215-Plan-Jupiter-Globe.md). **215.0 built as phase
   225.0 (2026-12-25)**: the owner, "we need to source that Red Spot data
   then build our own database with it ... This should also line up with
   any moon events so that they are reported together". The longitude
   comes from JUPOS's measurement archive, kept on this PC, fitted and
   backtested for a ±; `J` and the assistant list the Red Spot, the moons
   and the mutual events as one timeline; the object panel and the main
   view's `GRS CM` line read the same transit. **215.0 finished
   2026-12-26**: each pass's five moments (into view, well placed,
   meridian, past its best, out of view), the next one the site sees on
   the main view's `GRS` line and under the panel's RED SPOT row, three
   days' look-ahead; clear-night item 187. The rest is planned, not
   built: 215.1 (the spot measured from his stacks), then the globe: 215.2 one
   stack, 215.3 the map from a window of nights (checked against WinJUPOS),
   215.4 lighting and speeds. The globe's layout waits for #442 (facts) to
   merge; its cost follows #438's `DeckBudget`. Season-bound: opposition
   about 2027-02-10.

8. **Phase 208: CHASE, LOCATE refined, GoTos aimed by the last lock (the
   owner, 2026-12-19).** After Saturn left the frame at 20:33: "we should
   build a feature that 'chases' the centoid down, upon request, after it
   leaves the frame. we should be able to predict the trajectory based on
   what cauised it to leave"; offered the lock's measured offset for GoTos,
   "Add it to CHASE"; then "CHASE and LOCATE should work together", LOCATE
   "is slewing FAR outside of the object location ... it should return home
   after each slew". Plan: [Phase 208](Phase208-Plan-Chase.md). **208.0 and
   208.1 built 2026-12-20**, bench and emulator scenarios only (clear-night
   items 145 and 146). **208.2 built 2026-12-23**: a planet found at the edge
   with no lock calibration this session is centred by two probe moves
   (emulator scenario `locate-edge`, clear-night item 174). The alt axis's own
   brake (anti-windup) is **219.0, built 2026-12-24**: the fast band once
   centred (RC2, clear-night item 175).

9. **Phase 220: one checklist before REC (2026-12-24).** Row 13 of the
   platform review, built when the owner asked on a night without the scope
   to "continue with development"; the item was Claude's choice, not his.
   **220.0 built 2026-12-24**: `E`, the Before REC window, and one notice
   when a hand-pressed run has something to put right (clear-night item
   181).

**Merged 2026-12-13, after the order was proposed.** None of these changes
the order above; the four marked as sky work add to item 3 or wait on it.

| PR | What it is |
|---|---|
| [#349](https://github.com/RadukIRL/RadukCapture/pull/349) | A gallery of images captured with RadukCapture |
| [#350](https://github.com/RadukIRL/RadukCapture/pull/350) | The Focus and temperature window: larger text that follows the window |
| [#351](https://github.com/RadukIRL/RadukCapture/pull/351) | Phase 203 (A.0, A.1): each SER keeps its record in `telemetry.db` after the file is deleted; `tools/ser_record.py`. The app-side hook waits for #356. Not yet sky tested |
| [#355](https://github.com/RadukIRL/RadukCapture/pull/355) | Phase 203.3: every SER on a drive recorded, golden SERs found and reviewed, and archived with a checked sha256 (`--archive S:\GoldenArchive`). Nothing deletes. Not yet sky tested |
| [#352](https://github.com/RadukIRL/RadukCapture/pull/352) | Dash cleanup (C.0, C.1): the made-up readouts removed, the rest wired to the app's telemetry. Not yet sky tested |
| [#353](https://github.com/RadukIRL/RadukCapture/pull/353) | The `autofocus_saturn` test runs its 22 focus runs at once, about as long as its longest run (86 s against 16 min 31 s on a Linux bench at the Windows motor pace). Test-only |
| [#354](https://github.com/RadukIRL/RadukCapture/pull/354) | Mount safety, debt S3 to S5: satellite passes obey the Sun guard, solar sessions end, a lost NexStar link locks moves. Clear-night items 99 to 101 |

**Merged 2026-12-13 and 14, later the same day.** None of these changes
the order above either.

| PR | What it is |
|---|---|
| [#357](https://github.com/RadukIRL/RadukCapture/pull/357) | Phase 174.6: every autofocus run kept, fitted and shown in `Shift+T`, and a poor run kept out of the temperature model. Clear-night item 102 |
| [#359](https://github.com/RadukIRL/RadukCapture/pull/359) | Phase 162h: the Moon map turns yellow where you focused and green where you recorded; every Moon recording's sidecar says where on the Moon it was; REBUILD remakes a map from them. Clear-night item 103 |
| [#360](https://github.com/RadukIRL/RadukCapture/pull/360) | Autofocus review fixes: one derived figure of 4.06 um a step, a fine pass of four batches with a confident asymmetric fit, the error in three parts, a Monte Carlo harness (`af_monte_carlo`), and the wiki's Autofocus page rewritten as the maths for collaborators. Bench only |
| [#356](https://github.com/RadukIRL/RadukCapture/pull/356) | Writers and shutdown survive close, crash and STOP mid-write (item 1 of the 2026-12-10 slate), with recovery at the next launch. Clear-night item 104, indoors |
| [#361](https://github.com/RadukIRL/RadukCapture/pull/361) | Phase 203.4: a best-frames clip of each SER (its 200 sharpest frames, cropped and stackable), kept when the SER goes; a SER is safe to delete only once its clip is on disk |
| [#365](https://github.com/RadukIRL/RadukCapture/pull/365) | Phase 203.1: every SER run writes its record to `telemetry.db` when it ends, and so does a run finished at launch |
| [#366](https://github.com/RadukIRL/RadukCapture/pull/366) | Phase 203.5: the safe-to-delete guard in the app, and a re-checked delete to the Recycle Bin. No screen yet |

**Open or in progress, checked 2026-12-15 at 22:10 UTC.** The four
listed on 2026-12-14 are all merged; none needed further work:

- **[#367](https://github.com/RadukIRL/RadukCapture/pull/367), phase
  203.6: the SER delete screen (TOOLS, DELETE SERS).** Merged 2026-12-14
  at `80368be`. It lists only the SERs the 203.5 guard clears, re-checks
  each one, and deletes only to the Recycle Bin.
- **[#362](https://github.com/RadukIRL/RadukCapture/pull/362), autofocus at
  real frame rates, no frame scored twice, a calibrated 68% and 95% error
  bar.** Merged 2026-12-14 at `1939802`.
- **[#363](https://github.com/RadukIRL/RadukCapture/pull/363), phase
  174.7: the last autofocus run, focus and temperatures at the top left of
  the main view.** Merged 2026-12-14 at `432e3ae`, as clear-night item
  105 (not 104).
- **The focal length measured from Jupiter's disc.** Merged as
  [#369](https://github.com/RadukIRL/RadukCapture/pull/369), clear-night
  item 107.
- **[#333](https://github.com/RadukIRL/RadukCapture/pull/333), the
  sharper preview feed.** Merged 2026-12-12 at `ef9b218`.

**Versioning, from 2026-11-12 (the owner's rule), changed 2026-12-05
(#297).** No pull request writes a version any more:

- **PATCH is counted from git**, one per merge to `master` (`src/Version.h`,
  `tools/app_version.py`). A pull request adds one file,
  `docs/phase-history/<phase>-<slug>.md`, holding its Phase History row with
  `next` for the version, and `tools/phase_history.py --fold` writes the rows
  into `RadukCapture-Help.md` later. Until 2026-12-05 every pull request
  bumped PATCH in `src/Version.h` and added its numbered row by hand; every
  merge then conflicted every other open pull request.
- **MINOR marks a release milestone (from 2026-11-13)**: 3.4 reliability,
  3.5 planetary, 3.6 hardware, 3.7 science, then 4.0. A milestone is cut
  only when its acceptance (below) holds, after a feature freeze and a
  regression run. Completing a phase no longer bumps MINOR; where a phase
  plan's Versioning section says it does, read PATCH.
- **MAJOR and a git tag** are the owner's call, at a release.

**Checked by CI.** Since #297 the `windows` check refuses a pull request
that writes a version the old way (`phase_history.py --pr-guard`). Before
it, a pull request that did not raise the version above `master`'s failed.

**Why it is enforced.** The header of `Version.h` had said "bumped on every
push" since October, yet the number stayed at 3.0.0 through about seventy
merges, #73 to #144. 3.1.0 is the catch-up.

**Two pull requests at once.** No longer a conflict: each adds its own
file in `docs/phase-history/`. (Until #297 the second to merge resolved to
the higher number plus one PATCH.)

**Older plans.** The plans for phases before 130 are finished history and
are not edited. Every plan with open stages now carries a Versioning
section.

**Added 2026-12-05: the new-feature phases (the owner: "plan phases to add
the 'New features worth adding'", then "start implementing").** From the
competitive rescore (`reports/Competitive rescore 2026-12-05.md`, PR #276)
and the best-in-class feature review. 183 stays with the stacking plan.
Session counts are estimates.

0. **184, the Sun guard (category 2, ahead of everything below).** Manual
   GoTo had no Sun check. **184.0 written (3.3.132)**: one check at the mount
   for every GoTo, the end and the route; a solar session (filter confirmed at
   the GoTo panel) lifts it until the app closes. **184.1 written (same PR)**: jog
   warnings, Dash refusals, park refused across the Sun. [Plan](Phase184-Plan-Sun-Guard.md). 2 sessions.
0b. **146.4, the throughput self-test button** (release 3.4; numbered 146.4
   because 146.3 is already "write it down"): 146.2's indoor procedure as a
   button that writes `QUALIFICATION.md` rows. **Written (3.3.133)**:
   `Ctrl+Shift+T`, press twice.
0c. **Release 3.5, planetary:** 185 the Detail meter (finest detail per run in
   arcseconds against the 0.57" limit; 3 sessions plus 3 to 5 calibration
   nights; **185.0, the measure, written (3.3.134)**; [plan](Phase185-Plan-Detail-Meter.md)), 186 retro-record (the last minutes kept in RAM, committed on a key
   or an event; 3; **186.0, the ring, written (3.3.135)**; [plan](Phase186-Plan-Retro-Record.md)), 187 the collimation coach (4; **187.0, the measure and the solve, written (3.3.136)**; [plan](Phase187-Plan-Collimation-Coach.md)), 188 seeing in arcseconds
   with a shake detector (3; **188.0, the measure, written (3.3.137)**; [plan](Phase188-Plan-Seeing-Arcsec.md)), 189 thermal readiness (2; **189.0, the model, written (3.3.138)**; [plan](Phase189-Plan-Thermal-Readiness.md)), 190 the transit
   planner (3; **190.0, the search, written (3.3.139)**; [plan](Phase190-Plan-Transit-Planner.md)).
0d. **Release 3.7, science:** 191 TIMING CHECK (a GPS PPS LED measures the
   stamp's true offset; 3 plus hardware; **191.0, the analysis, written (3.3.140)**; [plan](Phase191-Plan-Timing-Check.md)), 192 WinJUPOS-ready packaging (2; **192.0, names and sidecar, written (3.3.141)**; [plan](Phase192-Plan-WinJUPOS-Packaging.md)),
   193 the apparition ledger (2; **193.0, the ledger and its analysis, written (3.3.142)**; [plan](Phase193-Plan-Apparition-Ledger.md)). Any time: 194 focus by ear (1; **194.0, the mapping, written (3.3.143)**; [plan](Phase194-Plan-Focus-By-Ear.md)).
   Parked, unnumbered: a performance-gap alarm, a wavefront readout, a frame
   scorer trained on the owner's own stacks, tip-tilt correction.

**Updated 2026-11-29. This is the live order; the 2026-11-12 list below is
kept as the record of how it got here.** Master is 3.3.121 alpha. Since
the last update: 175 (PLANET LOCK through the meridian, built, 3.3.88 to
3.3.90, plus the emulator transit test, 3.3.120), 176 (pointing over time
and LOCATE, built), 177 (the tools inside RadukCapture.exe), 178.0 to
178.3b (the UI tour, the text-fit check, MOUNT CONTROL sized, one control
style), 179 A1 and A2 (old releases removed, the version says alpha), 180
(the feature table by evidence, REPORT confirmations) and 181 (a tooltip on
every control, from the Help, with a CI ratchet) are merged. The order:

1. **The open pull requests, in this order:** #269 (the sky map zooms on
   the picked object, 3.3.122), #142 (132.10c, the dashboard's night
   colours, revived, 3.3.123), #162 (161.4a and 161.5b, the fine pass
   refitted with an error bar, revived, 3.3.124). See [Open pull
   requests](#open-pull-requests).
2. **The owner's Alpha launch on StarMachine (no code).** Build master, run
   the UI tour, and look over 181's tooltips, the alpha title and the map
   zoom. Its results gate 3 and 4.
3. **182, RUNS from GoTo (the owner, 2026-11-30): 182.0 and 182.1 written
   (3.3.128).** GOTO + RUNS with a stop rule (N runs, minutes, a clock time,
   or until the sky window falls, optionally on poor seeing). 182.2 written
   (3.3.149, the owner, 2026-12-05): tonight's plan edited from the Tonight
   tab and Dash, runs as long as asked. 182.3: a visit that ends when its
   window falls, and the GoTo row's controls in Dash.
3b. **178.4, the tour's leftovers.** Works from the tour's `fit.txt` and
   contact sheet; waits on 2.
4. **179 A3 (tag the Alpha) and the README and Wiki rewritten by evidence**
   (sky-proven, emulator-only, new), from the generated feature table. On
   the owner's go, after 2.
5. **153.4 onward: Jupiter, then tracking, out of `main.cpp`.** Bench work,
   but behaviour has to be shown identical by the scenarios, which CI cannot
   run (the exe stalls on the runner), so each stage waits for the owner's
   scenario run on StarMachine before it merges.
6. **141, Galilean mutual events: the reduction of one real event.** The
   season runs to August 2027 and most eclipses fall from October to
   January, so a recorded event this winter outranks any bench item when
   a night allows it.
7. **The clear-night list**, for whatever night comes: item 67 (a lock held
   through a transit, 175), the pointing model's first night (176: three
   or four ALIGNs spread around the sky, then a GoTo an hour later), the
   sky run's groups (156), and the focus and exposure figures still marked
   UNVERIFIED (155, 161, 167, 170, 172, 174).
8. **Then the milestones:** 3.4 reliability (135, 153, 155, 157), 3.5
   planetary (139, 140, 158, 164), 3.6 hardware (149, 159, 160), 3.7
   science (142, 143), then 4.0. 150 (deep sky) stays after 4.0 and 152
   (the assistant) last, both by the owner's word. Unscheduled: 134's
   remaining stages, 147 (AVI), 148 (TIFF), 166's Dash parity.

**Updated 2026-11-12.** #134 to #137 are merged (exposure, focus
backlash, tracking, 135.1). The tracking fixes of 2026-11-12 (#136):
the emulator now runs the measured 8SE mount model, every LOCK
calibrates afresh, and every GoTo, the tracking toggle, align, a remote
stop and a profile load hand the mount back from the guider first. The
bench order, top first:

1. **No open pull requests.** #91 and #95 are closed, #95's remaining
   behaviour going into 132.10b.
2. **141.0 and 141.1, Galilean mutual events (row 41), size S-M.**
   **141.0 written 2026-11-11 (predictions from IMCCE's Opale service,
   `J` and reminders). 141.1 written 2026-11-11: `Shift+J` records the
   next event with the PC clock checked by SNTP before and after,
   settings locked, and IMCCE's observation sheet written beside the SER.
   Owes: one SNTP reply on the owner's network, and one event recorded.
   141.2 written 2026-11-11: `phemu_lightcurve` turns an event's SER into
   IMCCE's `.dat`, dates corrected to UTC from the sheet's clock checks.
   Owes: one real event reduced. UDP 123 confirmed open on the owner's
   network 2026-11-11 (w32tm); the PC clock was about 0.12 s off.**
   Time-critical science: IMCCE's PHEMU season runs to August 2027 with
   the equinox on 2026-12-16 and most eclipses from October to January,
   and the next season is about six years off. Event predictions on
   screen, and a recording mode with settings locked and the clock
   checked. It does not wait for Phase 140, because an event recording
   locks exposure by hand. Placed first by its deadline, raised by the
   owner's question of 2026-11-11 about contributing to science.
3. **140.0, the capture audit (row 40): DONE 2026-11-11.** The owner ran
   it on 41 files from 2026-11-07. Only two Uranus files clipped (48%
   and 4% of the disc); Saturn mostly peaked at 19-42% of full scale at
   0.1-2 ms. The metering fault is confirmed on small targets; the files
   are thin, not blown.
4. **140.1 and 140.2 (row 40), size S-M.** Category 1. **140.1 written
   2026-11-11: AE meters the target, not the frame. 140.2 written
   2026-11-11: per-planet exposure bands; the starting values wait on
   clear-night item 55.** Auto-exposure
   measures a percentile of the whole frame, which on a small planet
   lands on the sky, and its clip guard measures the frame too. 140.2
   becomes a per-planet exposure band with a floor, because the audit
   found exposures far too short, not too long.
5. **139.0 to 139.2 (row 39), size S-M.** Autofocus redesigned now,
   **approved by the owner 2026-11-11** without waiting for a night's
   measurement: measure and apply the backlash once, and manual moves
   that approach from one side. **Merged 2026-11-12.** Autofocus fits the
   out-and-back average (which cancels a fade) and adds half the backlash
   for the outward approach; fitting one direction alone was tried first
   and failed CI with a fading target. Owes the first clear night's
   backlash figure (item 47) and the owner's return-to-the-number test.
6. **135.1 and 135.2 (row 35), size S.** Category 1: a failed disk write
   leaves the run "recording" into RAM, and a crash leaves a SER whose
   header says it holds no frames. Both silent, both on `master` today.
   **135.1 merged 2026-11-12** (the run stops and says why, and a disk
   running low stops it while every captured frame still fits). **135.2
   written 2026-11-12**: the SER and FITS headers count their frames on
   disk once a second, so a crash no longer leaves a file that says it
   holds none.
   Phases 140, 139 and 135 all go ahead of the owner's 2026-11-07
   placing of Phase 132 first: 140 and 139 at the owner's word of
   2026-11-11, 135 by the ranking rule at the top of this file, which
   the owner can reverse.
7. **140.3 and 139.3 (rows 40, 39), size S-M each.** **140.3 written
   2026-11-11** (Shift+L, on by default): a live view stretched for the
   eye on the target, display only and labelled, so short exposures are
   easy to see. **139.3 written 2026-11-12**: the AUTO FOCUS button says
   NOT NOW and why, and asks for a second press.
8. **132.10b to 132.10d (row 32)**, the dashboard restyle and its live
   night mode, with #95's behaviour ported into 132.10b. **132.10b and
   132.10d written 2026-11-12**, and **132.10c on 2026-11-12** (the
   panels: night now leaves 0.29% of the page not red, from 6.27%).
9. **Phases 136, 137, 142 and 143 (rows 36, 37, 42, 43): written
   2026-11-12, built together at the owner's word.** Satellite elements
   as OMM (six-digit catalog numbers); Jupiter's central meridians, Red
   Spot transits and moon and shadow events on `J`; a nightly DeTeCt
   list with the Jupiter minutes covered; central meridians, filter and
   clock in the records and FITS, and a nightly submission sheet. 141.2
   was already written. Not done, for want of a reachable source: the
   supplemental ISS elements (CelesTrak), launching DeTeCt directly
   (its command line), and PVOL's own field list. Owes: one live
   CelesTrak fetch, DeTeCt run over the capture folder (142.0), and the
   Red Spot longitude set from a recent measurement.
12. **134.4b and 134.5 (row 34)**, drop zones on the dock and saving
    the layout. 134.4a, the dock window itself, is merged.
13. **135.3 to 135.5 (row 35).** Wedge recovery in seconds rather than
   ten, empty files removed, thread names.
14. **Phase 138, the seeing forecast logged against the measured sky
   (row 38), size S.** **The RadukCapture half was written on 2026-11-12, as
   3.1.1:** an hourly `SEEING` line in the session log. The Leoben half is
   Leoben's work, in its own repository: the plan names the three keys it
   must send. After that come about ten clear nights.
15. **Phase 144, Jupiter's events put to work (row 44), size S.** Chosen by
   the owner 2026-11-12 when the order above was used up. **Written
   2026-11-12, as 3.2.0:** Autorun on Jupiter puts a due sweep off through
   a Red Spot or moon spell, the run list notes what was on the disc, and
   the assistant's snapshot carries the next 8 hours. Merged as #146.
   **144.1 written 2026-11-12, as 3.2.1:** the same line in the
   observation record and FITS. Owes clear-night item 57.
16. **Phase 145, autofocus in two stages (row 45), size M.** From the
   owner's advice on focus measures and EAF backlash, 2026-11-12, the
   two-stage design chosen by the owner. **Written 2026-11-12, as 3.3.0:**
   a fine pass on edge contrast after the coarse HFD sweep, the Moon
   focused on its surface, and `FocuserFinalDirection`. Owes clear-night
   item 58.
   **Merged as #148 (3.3.0), with 145.5.**
**From 2026-11-13 every phase follows [Phase 149's rules](Phase149-Plan-Any-ZWO-Camera.md#rules-for-every-phase-from-146-on)**:
no camera model, resolution, bit depth or plate scale in code; mono
and colour alike; frames that may take minutes; and **nothing ever
needs the internet** (airplane mode, rule 7, [Phase 151](Phase151-Plan-Airplane-Mode.md)).
The owner's direction: deep sky and stars too, in the ZWO family, and
the app works with no connection at all.

**Where the order stands, 2026-11-15.** Release 3.4's code is written up
to row 24a; what is left there is 151.1, 155.3 to 155.5, 157 and 156, and the
owner's indoor throughput runs (146.2). Release 3.5's bench work is mostly
done for phase 161; what most of the rest waits on is a clear night
(clear-night items 3 and 59 first).

**Re-ordered 2026-11-13 after the owner's review, by leverage; grouped
into release milestones the same day** (the strategic review, adopted by
the owner: see [the mapping](#strategic-review-2026-11-13)). Items keep
their numbers; a milestone is cut only when its acceptance holds.

#### Release 3.4: reliability and validation

Acceptance: no unexplained drops in the qualification runs, the safety
paths pass fault injection, and one unattended sky run completes.

**Where it stands, 2026-12-15:** [Release-3.4-Readiness.md](Release-3.4-Readiness.md).
The code is written and every fault in 157's table has a check (#384, 157.0f).
Not cut: the full-sensor throughput run (146.2, StarMachine indoors) and the
first unattended sky run (156) are owed, and the owner put the regression
soak off on 2026-12-14.

16b. **Phase 165 (row 65), the weather without Leoben**: 165.0 and
    165.1 take a second PC out of the night; 165.2's parity nights
    decide when Leoben stops being needed.

17. **Phase 146 (row 46), size S**, with **155.1, 155.2 and 155.5's clip
   tool**: the real camera's throughput indoors, and the first real clips
   cut from the 2026-11-07 recordings. **146.0 and 146.1 written
   2026-11-13 (3.3.3)**: the drop ledger and `ser_drop_audit`. Next: the
   owner's indoor runs (146.2). **155.1 and 155.2 written 2026-11-13
   (3.3.6)**: 20 `UNVERIFIED(item N)` tags and `docs/UNVERIFIED.md`, kept
   in step by CI. The clip tool waits for the real recordings. **155's
   hygiene written 2026-11-13 (3.3.7)**: core `printf` to `CoreLog`, and
   three dead tracker entry points removed.
18. **149.0 and 149.0b (row 49), size S-M**: one description of the imaging
   train, and the app's own `PixelFormat` with versioned profiles, while
   there is one backend. **149.0b written 2026-11-13 (3.3.4). 149.0 written
   2026-11-13 (3.3.5).**
19. **153.0 (row 53), size M**: `AppCore` and the headless harness. From
   here, new wiring goes into controllers. **Written 2026-11-13 (3.3.10)**:
   the core owns the devices and pipeline, the autofocus feeds moved, and
   `app_headless` runs connect, focus and record in groups.
20. **Phase 151.0 and 151.1 (row 51)**: airplane mode proven. **151.0 written
   2026-11-13 (3.3.8)**: `Offline=1`, the automatic back-off, and "offline"
   in place of fetch errors. **151.1 done as phase 223.0 (2026-12-25)**:
   each cache's age on every screen that shows it (`core/DataAge.h`), and
   the `offline-night` scenario runs a whole night plan with `Offline=1`
   and no fetch error anywhere.
21. **155.3 to 155.5 (row 55)**: the plate scale from solves, the validation
   mode, the replay camera with real clips in CI.
22. **153.1 and 153.2 (row 53)**: the autofocus and recording controllers,
   ahead of AVI and TIFF, which add recording wiring. **153.1 written
   2026-11-14 (3.3.11)**: `AutofocusController`. **153.2 written 2026-11-14
   (3.3.12)**: `RecordingController`. **153.3 merged 2026-11-14 (3.3.13, #161)**:
   `AutorunController`. Next in row 53: 153.4 onward (Jupiter, tracking).
23. **Phase 157 (row 57), reliability qualification**: fault injection, a
   soak, SER and FITS read back by independent readers in CI, and the
   qualification report. 157.0 can start once 153.0's harness exists.
   **157.0's first part written 2026-11-14 (3.3.15)**: the emulator's
   faults and their test, and a camera dying mid-run now ends the run.
   **157.0b written (3.3.16)**: the GoTo panel's slew timeout. **157.1 and
   157.2 written 2026-11-15 (3.3.19)**: the soak script and the independent
   SER/FITS checks on CI. The trial soaks found LOCK refused at Polaris and
   no recentring after a GoTo's pointing error (both in the plan, owed).
   **Next, first: 157.0c, set by the owner 2026-11-15 while watching the
   soak.** Acquisition and calibration switch from the small ROI to a
   large frame, lock and centre there, then return to the ROI. On
   640x480 a recalibration left the star almost off screen with tracking
   unable to centre it. Then a full 4-hour soak on the imaging PC, then
   157.3, the report.
   **157.0c written 2026-11-16 (3.3.20)**: `WideAcquire`, its scenario and
   Dash spec; a 30-minute soak made 4 locks in 4 cycles, none refused. Also
   fixed: RESET left an auto-acquire marked running, and Dash's telemetry
   strip never showed. Owed: Dash's profile picker never reaches the app;
   the soak rerun alone with astropy installed, then the 4-hour one.
   **Emulator targets, 2026-11-15 (3.3.19), asked for by the owner while
   watching the soak:** an unnamed star draws as a white star, not Jupiter;
   Mars has markings and a cap; Mercury, Venus and Mars show tonight's phase.
   **Owed, phase 2 (the owner's words): each star coloured by its spectral
   type** from the catalog, and Mars's real sub-Earth latitude and central
   meridian.
   **Dash tests with Playwright written 2026-11-15 (3.3.17)**: `docs/TESTING.md`
   and `tests/web`. The owner's rules: every control at the telescope is
   reachable from Dash and tested through it; the suites run themselves
   and Claude reviews the results. Found 151.4 (Dash's weather fetch).
24. **Phase 156 (row 56), the unattended live-sky test run**, after the
   validation mode (155.4) it consumes and the controllers (153.1-153.2)
   it drives. Its CI dress rehearsal (156.5) can start once 153.0's
   harness exists. Added by the owner 2026-11-13.
   **156.1 to 156.3b's rules merged 2026-11-21 (3.3.38). 156.2a merged
   2026-11-21 (3.3.39)**: the run in the app, the tracking group, park
   (`SkyParkAltAz`) and Dash's SKY RUN card. **156.2b written (3.3.40)**:
   the planet group, and a status per checklist item. **156.4 written
   (3.3.45)**: the bundle and the hand-off to Claude Code. Next: the
   remaining groups (156.2d the star field, 156.2e Jupiter and the Moon).
24d. **166.0, then 156.2c (rows 66, 56), the app first: both written
   2026-11-21 (3.3.45)** (the owner,
   2026-11-21): the rule enforced on CI (every remote command has a native
   control), then **SKY RUN in the app**, ahead of 156.4, so the first real
   sky run is started from the app. Then 166.1 (the weather view and ↻ in
   the app; written 3.3.45), 166.2 (park state in the mount window; written 3.3.45),
   166.3 (Dash's invented content removed; written 3.3.45), 166.4
   (nothing the app needs is computed only while Dash is connected;
   audited), 166.5 (the rest of what Dash computes for itself, after
   165.3 and the hourly forecast parser). Plan in [`Phase166-Plan-App-First.md`](Phase166-Plan-App-First.md).
   The remaining 156 groups (the star field, then Jupiter and the Moon) are
   renumbered 156.2d and 156.2e.

24a. **161.0 to 161.2 (row 61), focuser safety, threads and overshoot**:
   a failed position read can no longer start a move, every move is
   checked and stoppable, and the overshoot stops depending on the
   backlash figure. Bench only, and ahead of any sweep on the sky.
   Planned 2026-11-14 from the first-principles review. **All four merged
   2026-11-14 as #160 (3.3.14).** **161.0a written
   2026-11-14 (3.3.14)**: `FocuserGuard.h`, gated by `focuser_safety`. **161.0b
   written 2026-11-14 (3.3.14)**: the command lock and the stop generation.
   **161.1 written 2026-11-14 (3.3.14)**: completion on the loop's thread,
   the forward-only ring, samples tied to their frames. **161.2 written
   2026-11-14 (3.3.14)**: `FocuserOvershootSteps`.
   Model: **Fable** for 161.0b (stop wins: the command lock and abort
   generation) and 161.1 (threads, the ring); **Opus** for 161.0a (reads,
   guards, arrival checks, the emulator's faults) and 161.2. The table
   and the rule are in the plan.

24b. **154.0a (row 54), the hardware-command token, size S**: moved into
   3.4 by the owner 2026-11-17 (the ChatGPT review, mapped above), and
   built next at the owner's word. **Written 2026-11-17 (3.3.26)**: a
   tokenless `WsLanOpen` client watches and stops; a browser page from an
   internet origin is refused; Dash says why a command was refused.
24c. **157.0d and 157.0e (row 57)**: a slow disk and quitting mid-run in
   the fault harness; the focuser re-opened after an unplug, with its
   position distrusted when it comes back different. **157.0d written
   2026-11-18 (3.3.27)**: `disk-slow`, quitting through `AppCore`, and a
   live warning on the first overrun, which the test found was said only
   at the end and blamed USB. **157.0e written 2026-11-18 (3.3.31)**: the
   focuser's position saved and checked on every open, absolute moves
   refused while it disagrees until the owner answers, and a re-open by
   serial after an unplug, with Dash's POSITION IN DOUBT card. Owes: a run
   on the real EAF.

#### Release 3.5: planetary excellence

Acceptance: autofocus repeatable across sessions, and the seeing figure
checked against the eye (clear-night items 1, 37, 55, 57 and 58).

25b. **Phase 164 (row 64), exploratory**: whether the best exposure moves
    with the seeing. 164.0 is clear-night item 55 on three nights, and no
    code; it decides whether 164.1 or 164.2 is built.

25. **Phase 158 (row 58), focus through the night**: the focus history,
    and a refocus when focus drifts.
25a. **161.3 to 161.6 (row 61)**: the focuser calibrated on the sky
    (um per step, slack, repeatability, settle), the sweep in units of
    the critical focus zone, and a result with an error bar. 158 builds
    on its figures. **161.3's routine written 2026-11-14 (3.3.14)**:
    CALIBRATE FOCUS; its run on the sky is clear-night item 59. **161.4a
    written 2026-11-14 (3.3.15)**: the fine pass visited centre-out, fitted
    over all its points, with an error bar. **161.5b written 2026-11-15
    (3.3.15)**: the region from focus, `AutofocusChannel=green`. 161.3
    merged as #160; 161.4a and 161.5b are in #162. Left: 161.4b (needs a
    CALIBRATE FOCUS run on the sky, item 59), 161.5a (the noise gate, needs
    real frames), 161.6 (the operator's view).
    Model: **Fable** for 161.3, 161.4 and 161.5a (the noise gate);
    **Opus** for 161.5b (the region, the green option) and 161.6.
25c. **162c to 162g (row 62), the Moon map as a project of many months**
    (the owner, 2026-11-18). Opening the map resumes the active project
    until it is complete, and only a confirmed NEW PROJECT starts another;
    the LRO WAC imagery and the IAU gazetteer kept in `data/`; tonight's
    lit Moon under the grid, with the owner's own captures as its tiles;
    tonight's suggestion, a journal, milestones and a card per section;
    the Sky map's Moon tied to the map both ways. Plan in
    [`Phase162-Plan-Moon-Map-Long-Project.md`](Phase162-Plan-Moon-Map-Long-Project.md).
    Placed in 3.5 for now; the owner may move it. **162c written
    2026-11-18 (3.3.29)**: the map resumes the active project, NEW asks
    first, the archive is looked at only. **162d written (3.3.30)**:
    the IAU gazetteer and the LRO map kept in `data/`, names on the map.
    **162e written 2026-11-19 (3.3.32)**: tonight's lit Moon under the
    grid, the owner's own tiles in captured cells, zoom and pan. 162f is
    next.
25d. **Phase 183.0 to 183.3 (row 183), stacking begins** (the owner,
    2026-12-04: stacking is a goal). Phase 74's live stack checked on a
    real SER, then finished (16-bit, sub-pixel, wavelets, SAVE); QUICK
    STACK of a recording from PLAY; a harness that scores it against
    AutoStakkert on the same file; and 183.7, recordings moved from the
    fast drive to the slow one, verified, never during REC (the owner,
    2026-12-05: "the pipeline should be D to S"). About 9 sessions. Gate G1 after 183.3
    sets when multi-point (183.4) comes, not whether. Plan in
    [`Phase183-Plan-Stacking.md`](Phase183-Plan-Stacking.md).
26. **Phases 147 and 148 (rows 47, 48)**: AVI, then TIFF.
27. **149.5 and 149.6 (row 49)**: the ZWO filter wheel, then RGB sequencing
    on a mono camera.

#### Release 3.6: hardware

Acceptance: each new backend connects, recovers from a disconnect and
records, with nothing lost on ZWO.

28. **149.1 and 149.4 (row 49)**: capabilities, not models, then more than
    one camera.
29. **Phases 159 and 160 (rows 59, 60)**: QHY, then Player One, each
    `BUILT, NOT VALIDATED` until a camera of that make is run.

#### Release 3.7: science

Acceptance: predictions checked against reference data, and a saved
record reproduces its observation.

30. **The owed items of 137, 141, 143 and 144**: a live CelesTrak fetch,
    one mutual event recorded and reduced, DeTeCt over a night's folder,
    the Red Spot's longitude from a recent measurement.
31. **The science backlog**: a cross-session export of every observation
    record as CSV and JSON (rows below).

#### Release 4.0: the platform

32. **The rest of 153 and Phase 154 (rows 53, 54).**
33. **Phase 152 (row 52), last before 4.0, by the owner's word.**
    Lowest priority of the planned work. The installer stays parked
    (owner, 2026-11-01) unless the owner unparks it.

#### Stacking, the long project (from 2026-12-04)

Not tied to one release: the owner expects years, and other people.
183.4 (multi-point alignment, about 5 sessions, then tuning against real
recordings), 183.5 (deconvolution) and 183.6 (speed, and a `siril-cli`
route beside AutoStakkert's). Past matching AutoStakkert: a shared corpus
of recordings from other rigs, an outside reviewer for the method, and
contributors, whose terms have to fit P5.7's license. No GPL code
(PlanetarySystemStacker, Siril) is copied in. Drizzle is not planned:
0.203"/px is already finer than Nyquist for 203 mm. Details in
[`Phase183-Plan-Stacking.md`](Phase183-Plan-Stacking.md).

#### After 4.0 (P3): deep sky

34. **Phase 150 (row 50)**, with **149.2 (cooling) and 149.3 (long
    exposures)**. Moved here by the owner 2026-11-13: deep sky waits
    until the planetary product has proven itself.

155's hygiene list (printf, dead entry points) was written 2026-11-13
(3.3.7).

A clear night still goes first, to 133.3 and 133.4, and the plate scale
needs D80 installed before that night (see [Blocked on
weather](#blocked-on-weather)).

**Earlier in the day (2026-11-11).** Phase 132 is written through 132.9,
and 132.10a is in PR #126. Next on the bench: 132.10b to 132.10d (the
dashboard restyle and its live night mode), then **Phase 134, panels
that dock together (row 34)**, which the owner asked for on 2026-11-11
with the plan's defaults approved.

**Prioritized by the owner 2026-11-07: Phase 132, the instrument UI
(row 32), is the next bench work, ahead of row 7.** It starts with
132.0, the screenshot baseline, which changes no pixels. Clear-night
items still come first whenever there is sky.

**Reviewed 2026-10-17 (second pass).** Phase 92 and the SIMBAD work
have moved above the line. The knowledge-database rebuild is demoted
to a footnote, because checking it showed it would not do what the
entry claimed.

**Re-read 2026-10-18.** Items 1, 2 and 3 were all already shipped and
the list had not been told, so the first four rows are history and the
queue really starts at the unscheduled features.

**And this list being stale cost an afternoon.** Item 3 was
implemented twice: once on `master` in `f4f4bda`, and again on a branch
cut from `f2f2edc`, an hour older, whose copy of this file still had it
queued. Both arrived at the same design -- the distance was already in
`PlanetRADec`, Saturn needs the ring span -- which is some comfort
about the design and none at all about the process. The branch's copy
was dropped in favour of the one on `master`, which is better sourced
(IAU radii and an exact arctangent, against doubled Meeus
semidiameters and the small-angle form).

The lesson is cheap to apply: **this file is only true of the branch
you are reading it on.** Check `git log master` for the item you are
about to start, not just the table.

**Reviewed 2026-10-19, after the competitive comparison.** The P5
items are inserted rather than appended, and the placement follows
[How this is ranked](#how-this-is-ranked) at the top of this file
rather than the comparison's own scoring, which weights for a market
and not for this telescope. Most of P5 is category 6, things that
cost nothing now and pay later: a seam, a build floor, a tag, a
license decision. A couple are category 4, in that they cost time or
possibility every session.

**P5.6 is the exception and goes in above everything else here**,
because an unauthenticated command path that slews the mount is
category 2 the moment `RADUK_WS_LAN` is set, and the hand-rolled
parser underneath it is the only attacker-reachable C++ in the
project. P5.5 and P5.1 come next on size: both are small and both
finish, which is what category 6 work has to be to be worth queueing
at all. P5.4, P5.3 and P5.2 are category 6 at medium size and sit
below phase 46, which is category 4 and pays back every session.
**P5.7 is not in this list**, because it is a decision rather than
work; it sits with the other owner decisions further down.

**The item that outranks all of it is not here, because it needs
sky.** Clear-night item 3, the plate scale, is category 1 territory:
every arcsecond figure the application reports derives from it, and by
the comparison's own weighting it is the highest-value unticked item
in the project. It costs no code at all. See [Live-sky debt,
consolidated](#live-sky-debt-consolidated).

| # | Item | Where | Size | Why here |
|---|---|---|---|---|
| ~~1~~ | **`SlewVariable()` — DONE 2026-10-17** (`eef6c25`) | Bench | — | Above the line |
| ~~2~~ | **Assistant: retrieval over the real corpus** — DONE 2026-10-17 (`85b9d51`) | Bench | — | Above the line. 16 documents and the six most recent session logs, matched by line and bounded at 8.3 KB |
| ~~3~~ | **Apparent size for the planets** — DONE 2026-10-17 (`f4f4bda`) | Bench | — | Decided for the ephemeris, and it cost almost nothing: `PlanetRADec` was already computing the Earth-planet distance for the declination and throwing it away. IAU 2015 equatorial radii and `2*atan(R/d)`. Saturn is reported twice over, because the 41" ring span is what has to fit the frame and the 18" globe is what "apparent size" means. Swept 16 years against published ranges — `tests/planet_apparent_size.cpp` |
| ~~4~~ | **Phase 47, click to recentre** — DONE 2026-10-18 | Bench | — | `Ctrl`+click an object and it goes to the middle. No new orientation config: the phase 51 guide calibration already MEASURED how the image responds to a pulse, so it contains the camera angle, the mirror flip and the axis signs. The 2x2 solve moved into `src/core/GuideSolve.h` and the guide loop now calls the same one — two copies would be two sign conventions. Gated by `tests/recentre.cpp`, including a round trip that pushes the solved pulses back through the measured matrix |
| ~~5~~ | **Phase 46, connect/disconnect hardware** — BUILT and GATED 2026-10-18; owes one press in the running app | Bench | — | One `[HW]` button, and `MountProxy` so a reconnect can pick a different transport or port without stranding the tracker and the panels that hold the mount pointer. The crash it caused on the way is worth reading: `main.cpp` was static_cast-ing the mount pointer to `MountEmulator` |
| 6 | **P5.6: fuzz the WebSocket frame parser, and authenticate the command path** — WIRED (emu) 2026-10-25: the real dashboard connects with the token and jogs the mount; owes one remote stop seen to work, and `apex_bridge.py` | Bench | S-M | The only safety-flavored item left on the bench. An unauthenticated RFC 6455 parser in C++ that accepts mount commands; loopback-by-default is a good default and is not a control. Raised in the July 2026 security review and hardened in Phase 57 without the auth gap being closed |
| 7 | **Pick again from the unscheduled list** | Bench | varies | Two unstarted features left: 43 and 33 (19 shipped as phase 124). **Phase 30 and 47b are both built**: 30 owes one session pushing a real scope by it, 47b owes a solve to settle its row-order flag (clear-night item 15). Both are bench-gated under MSVC as of 2026-10-30, and neither has run in the app, so the next useful hour is a clear night, not another feature. The one exception needing no sky is P5.3's indoor ASCOM run, whose blocker was removed on 2026-10-30: see [`ASCOM-SIMULATOR-RUN.md`](ASCOM-SIMULATOR-RUN.md). What state any of them is in is [`PHASE-STATUS.md`](PHASE-STATUS.md)'s question, not this row's |
| ~~8~~ | **P5.5: lower the CMake floor** — DONE 2026-10-25, floor 3.21 by test | Bench | S | The cheapest item on the list. One line, once the oldest workable version has been established by trying it |
| ~~9~~ | **P5.1: exposure-midpoint SER timestamps** - WRITTEN, NOT BUILT 2026-10-26 (#32) | Bench | S | Off the queue, not finished. The stamp is the midpoint now, gated by `tests/ser_timestamp_midpoint.cpp`, and nothing has been through MSVC. What it owes is in [`PHASE-STATUS.md`](PHASE-STATUS.md) |
| ~~10~~ | **P5.4: no hardcoded `D:` paths** - WRITTEN, NOT BUILT 2026-10-26 (#33) | Bench | M | The paths half only. One root in `src/core/Paths.h`, 15 sites through it, and the roadmap had said six. **The installer and release halves are untouched and still owed** |
| ~~11~~ | **P5.3: ASCOM reconsidered** - WRITTEN, NOT BUILT 2026-10-26 | Bench | M | The premise was wrong: ASCOM is tried first, not superseded, and the wiki said otherwise. The refusal list is a default now, `AscomProgId` pins a driver past it, and the policy is gateable. What it was for, driving the generic path indoors against the simulator, is still owed |
| ~~12~~ | **P5.2: `ICamera` and `IFocuser`** - WRITTEN 2026-10-30 | Bench | M | The seam exists and both implementations of each pair inherit it; `ICamera` is brand-neutral rather than ASI-typed, because an interface only ZWO can implement is not one. Writing it immediately found the emulator stub calling a field `IsColor` where the SDK calls it `IsColorCam`. **Not load-bearing yet**: the 43 ASI-typed call sites and the static `Enumerate`/`GetCount` still stand between this and an actual second brand |
| ~~13~~ | **Phase 113: Autorun** - WRITTEN 2026-11-01 | Bench | M | Not on this list before: chosen from the owner's direction, because surface detail comes from many clean runs. [`Phase113-Plan-Autorun.md`](Phase113-Plan-Autorun.md). **Next for fast targets: satellite pass prediction and high-rate mount control**, for which phase 107 is the prerequisite |
| ~~14~~ | **Phase 114: seeing-aware runs** - WRITTEN 2026-11-01 | Bench | M | A sequence waits for the sky and ranks its runs. [`Phase114-Plan-Seeing-Runs.md`](Phase114-Plan-Seeing-Runs.md) |
| ~~15~~ | **Phase 115: lunar feature targeting** - WRITTEN 2026-11-01 | Bench | M | Chosen by the owner. Found that no lunar slew had ever applied parallax. [`Phase115-Plan-Lunar-Features.md`](Phase115-Plan-Lunar-Features.md) |
| ~~16~~ | **Phase 116: satellite passes and high-rate mount control** - WRITTEN 2026-11-01 | Bench | L | Chosen by the owner. Prediction checked against Vallado and JPL. Flown only on simulated and emulated mounts. [`Phase116-Plan-Satellite-Passes.md`](Phase116-Plan-Satellite-Passes.md) |
| ~~17~~ | **Phase 117: satellite image lock** - WRITTEN 2026-11-01 | Bench | M | The obvious next piece of 116. [`Phase117-Plan-Satellite-Image-Lock.md`](Phase117-Plan-Satellite-Image-Lock.md). **Fast targets now owe the sky more than they owe code: rockets are the next new work** |
| ~~18~~ | **Phase 118: satellite night plan** - WRITTEN 2026-11-01 | Bench | M | Raised by the owner: an imaging plan from now on, not a target to stay on. [`Phase118-Plan-Satellite-Night.md`](Phase118-Plan-Satellite-Night.md) |
| ~~21~~ | **Phase 121: Horizons targets** - WRITTEN 2026-11-03 | Bench | M | The top of "next in direction": near-Earth objects, comets and spacecraft, flown from JPL's tables. Rockets with no trajectory need tracking from the image alone. [`Phase121-Plan-Horizons-Targets.md`](Phase121-Plan-Horizons-Targets.md) |
| ~~22~~ | **Phase 122: image-only tracking** - WRITTEN 2026-11-03 | Bench | M | What 121 left: rockets with no trajectory, and anything whose prediction fails. Found phase 116 aiming 0.1 s ahead. [`Phase122-Plan-Image-Only-Tracking.md`](Phase122-Plan-Image-Only-Tracking.md) |
| ~~23~~ | **Phase 123: the pointing map, measured** - WRITTEN 2026-11-03 | Bench | M | The correcting half of 6.6. Each solve grades the map before it is kept; applying is a setting, off until the verdict. [`Phase123-Plan-Pointing-Map.md`](Phase123-Plan-Pointing-Map.md) |
| ~~24~~ | **Phase 124: session statistics** - WRITTEN 2026-11-03 | Bench | M | Feature 19, chosen by the owner. `[STATS]` opens every session at once, rig and emulator apart. [`Phase124-Plan-Session-Stats.md`](Phase124-Plan-Session-Stats.md) |
| ~~25~~ | **Phase 125: the app tests itself** - WRITTEN 2026-11-06 | Bench | M | Asked for by the owner: Claude tests the app, not the owner. Scenarios run inside the emulator build; the first six found three real defects. [`Phase125-Plan-Scenario-Runner.md`](Phase125-Plan-Scenario-Runner.md) |
| ~~26~~ | **Phase 126: lock on a full-frame Moon** - WRITTEN 2026-11-06 | Bench | M | Found by phase 125. Guides on the surface itself when the frame is full; the emulated Moon gained the fine detail it lacked. [`Phase126-Plan-Moon-Lock.md`](Phase126-Plan-Moon-Lock.md) |
| ~~27~~ | **Phase 127: fast targets, end to end** - WRITTEN 2026-11-06 | Bench | M | Chosen by the owner. Scenarios for satellites, the night plan, JPL targets, image-only tracking and the survey; five defects fixed, one of them in the emulator. [`Phase127-Plan-Fast-Target-Scenarios.md`](Phase127-Plan-Fast-Target-Scenarios.md) |
| ~~28~~ | **Phase 128: NEOs on the sky map** - WRITTEN 2026-11-06 | Bench | M | Asked for by the owner. Close approaches from JPL, positioned from Horizons at the site, drawn with their motion, followed on a click. [`Phase128-Plan-NEO-Map.md`](Phase128-Plan-NEO-Map.md) |
| ~~29~~ | **Phase 129: more scenarios** - WRITTEN 2026-11-06 | Bench | M | The rest of the indoor checks that can be scripted. Found snapshots saving red and blue swapped. [`Phase129-Plan-More-Scenarios.md`](Phase129-Plan-More-Scenarios.md) |
| ~~30~~ | **Phase 130: satellites on the sky map** - WRITTEN 2026-11-07 | Bench | S | Satellites and rocket bodies drawn live; a count line explains the NEO magnitude limit. [`Phase130-Plan-Satellite-Map.md`](Phase130-Plan-Satellite-Map.md) |
| ~~31~~ | **Phase 131: FOLLOW a satellite from the map** - WRITTEN 2026-11-07 | Bench | S | Chosen by the owner. Found a late-starting pass failed as a reversed axis, and every slew aimed at a point the satellite had already left. [`Phase131-Plan-Map-Satellite-Follow.md`](Phase131-Plan-Map-Satellite-Follow.md) |
| 35 | **Phase 135: recording that survives the disk and the process** - PLANNED 2026-11-07 in PR #91 as "133", renumbered and **QUEUED 2026-11-11** | Bench | S-M, in 5 stages | Category 1. Found by the comparison against seeing-things/zwo. 135.1: a failed write ends the writer thread and leaves the run recording into a buffer nobody drains; a disk check stops cleanly before the volume fills. 135.2: the SER header's frame count is written once a second, not only at close. 135.3: the wedge restart the code calls ~500 ms is at least 10 s. 135.4: zero-frame files removed. 135.5: thread names. 135.1 and 135.2 lead the bench; the rest follows 134. [`Phase135-Plan-Recording-Hardening.md`](Phase135-Plan-Recording-Hardening.md) |
| 36 | **Phase 136: satellite elements as OMM, and more of them** - QUEUED 2026-11-11, plan to write | Bench | S | Category 3. CelesTrak's five-digit catalog numbers ran out on 2026-07-11 and TLE cannot carry six. `SatDesk.h:356` fetches `FORMAT=tle` and `Sgp4.h:132` reads a five-digit field, so the newest rocket bodies, the primary targets, never arrive and nothing says so. Fetch OMM JSON (same mean elements, SGP4 unchanged), widen from `visual` to `stations` and recent launches, and take the ISS from CelesTrak's supplemental elements, fitted forward from NASA's own ephemeris. Gate: an OMM fixture with a six-digit catalog number propagates and appears on the map. Owes: one live fetch, since this review could not reach CelesTrak. [`Data-Sources-2026-11-11.md`](../research_notes/Data-Sources-2026-11-11.md) finding 1 |
| 37 | **Phase 137: Jupiter events, the moons and the Red Spot** - QUEUED 2026-11-11, plan to write | Bench, then one clear night | M | Category 4, season-bound (opposition about 2027-02-10). Nothing outside the emulator knows when a moon or its shadow crosses the disc, or when the Red Spot is on the meridian, and those decide which hour of a Jupiter night is worth the derotation window. Moon events from Horizons' per-moon visibility codes (tested live 2026-11-11); shadow transits from the Sun-moon line against the disc, using the Horizons vectors `Ephemeris.h` already fetches, cached at dusk; Red Spot transits from the System II meridian and a `rig.ini` longitude with an epoch, a drift rate and a staleness warning, because published longitudes disagree and each degree is 1.65 minutes. Into the imaging windows, Autorun and the assistant's snapshot. Later: measure the spot's longitude from our own SER captures. [`Data-Sources-2026-11-11.md`](../research_notes/Data-Sources-2026-11-11.md) finding 3 |
| 38 | **Phase 138: seeing forecast against the measured sky** - QUEUED 2026-11-11; **RadukCapture half WRITTEN 2026-11-12 (3.1.1)**, plan in [`Phase138-Plan-Seeing-Forecast.md`](Phase138-Plan-Seeing-Forecast.md), with the three keys Leoben must send | Bench (RadukCapture), and Leoben | S | Category 4, slowly. Leoben passes through 7Timer's seeing field (it must follow 7Timer's new 302 redirect) and Open-Meteo's 200 and 250 hPa winds (km/h; 126 km/h is the bad-seeing line); `LeobenConditions` gains the fields; the session log writes each night's forecast beside `SeeingMonitor`'s median. After about ten nights the log says which source, if any, predicts this site. meteoblue's paid seeing waits for that answer. Pairs with Phase 114. [`Data-Sources-2026-11-11.md`](../research_notes/Data-Sources-2026-11-11.md) finding 4 |
| 44 | **Phase 144: Jupiter's events put to work** - chosen by the owner 2026-11-12; **WRITTEN 2026-11-12 (3.2.0)**, plan in [`Phase144-Plan-Jupiter-Events-At-Work.md`](Phase144-Plan-Jupiter-Events-At-Work.md) | Bench, then one clear night | S | Category 4, season-bound (opposition about 2027-02-10). Phase 137 listed the Red Spot and moon events but nothing used them. Autorun on Jupiter no longer spends a Red Spot or shadow transit on a focus sweep (30 min at most), the run list says what each run shows, and the assistant can answer when the Red Spot is up. Owes clear-night item 57 |
| 41 | **Phase 141: Galilean mutual events, the 2026-27 season** - PLANNED 2026-11-11 | Bench, then clear nights through January | S-M, in 3 stages | The owner asked how the app can contribute to science. Around each Jupiter equinox the Galilean moons eclipse and occult each other, and IMCCE's PHEMU campaign collects amateur light curves to refine their orbits. This season runs May 2026 to August 2027, equinox 2026-12-16, most eclipses October to January. **141.0** the season's predictions filtered to the site; **141.1** an event recording with settings locked, ROI-following off and the clock checked (B4 promoted); **141.2** the light curve from the SERs, which can follow the season. [`Science-Contributions-Plan.md`](Science-Contributions-Plan.md) |
| 42 | **Phase 142: Jupiter impact flashes through DeTeCt** - PLANNED 2026-11-11 | Bench | S | Hand every Jupiter recording to DeTeCt, the open-source amateur flash detector, as the app already hands recordings to AutoStakkert, and keep the result with the capture so coverage can be reported; empty hours count toward the impact rate. No detector of our own. First check DeTeCt reads this app's SER files. [`Science-Contributions-Plan.md`](Science-Contributions-Plan.md) |
| 43 | **Phase 143: records good enough to submit** - PLANNED 2026-11-11 | Bench | S | Central meridian longitudes, the filter and whether the clock was confirmed, in the observation record and FITS header, and a per-session sheet of what PVOL asks for. This is the visible-light version of the long Saturn baseline the owner raised, which amateurs largely keep. [`Science-Contributions-Plan.md`](Science-Contributions-Plan.md) |
| 40 | **Phase 140: exposure set by the planet, and a view bright enough to use** - PLANNED 2026-11-11 from the owner's report | Bench, then the sky | S-M, in 4 stages | Raised by the owner: AE keeps pushing exposure far too high, every SER in the capture folder is overexposed, and short high-gain exposures are hard to see. Found in the code: AE steers on the 99.9th percentile of the **whole frame**, which on Saturn at the full sensor (about 0.07% of the frame) lands on the sky, and its clip guard needs 1.5% of the frame clipped, more than any planet covers here. **140.0** audits the captures: **done 2026-11-11**, 39 of 41 files unclipped, Saturn mostly at 19-42% of full scale and 0.1-2 ms, two Uranus files clipped where AE metered the sky. **140.1** meters the target and counts clipping on the target. **140.2** a per-planet exposure band, floor and ceiling, so exposure is lengthened before gain is raised past the HCG floor. **140.3** stretches the live view for the eye on the target, display only and labelled. [`Phase140-Plan-Planet-Exposure.md`](Phase140-Plan-Planet-Exposure.md) |
| 39 | **Phase 139: focus that respects backlash, and says when it can work** - PLANNED 2026-11-11 from the owner's report | Bench, then one clear night | S-M, in 4 stages | Raised by the owner: returning to the step number where focus was sharp gives a blur, and going away and coming back sometimes restores it. The EAF counts motor steps, not mirror position, so outward and inward arrivals at one number are a backlash apart. Two consequences in the code: the out-and-back sweep (F9) averages two V-curves shifted against each other, and the 200-step final overshoot is a guess while the EAF firmware's own backlash is never read. **139.0** logs the firmware backlash and both sweep directions. **139.1** fits one direction and applies the measured backlash once. **139.2** makes manual moves approach from one side, which is the owner's fix. **139.3** is the owner's request: an AUTO FOCUS indicator, READY or NOT NOW with one reason, judged from what is in the frame. **This reverses Phase 133's "no autofocus redesign"; the owner approved the redesign on 2026-11-11 without waiting for a night's measurement.** [`Phase139-Plan-Focus-Backlash-And-Readiness.md`](Phase139-Plan-Focus-Backlash-And-Readiness.md) |
| 45 | **Phase 145: autofocus in two stages** - from the owner's advice 2026-11-12, design chosen by the owner; **WRITTEN 2026-11-12 (3.3.0)**, plan in [`Phase145-Plan-Two-Stage-Focus.md`](Phase145-Plan-Two-Stage-Focus.md) | Bench, then one clear night | M | Category 1. HFD barely moves near focus on a big disc and has nothing to measure on a full-frame Moon; an edge-contrast fine pass, many frames a point, fixes both, and the final focuser direction becomes a setting so the last travel can push the mirror against gravity. Owes clear-night item 58 |
| 46 | **Phase 146: the real camera's throughput, measured indoors** - chosen by the owner 2026-11-13 from the comparison | Bench, then the owner indoors (no sky) | S | Throughput carries 25% of the comparison's weight and its score rests on emulator figures. A drop ledger and a SER audit tool, then about 30 minutes with a capped camera. [`Phase146-Plan-Real-Camera-Throughput.md`](Phase146-Plan-Real-Camera-Throughput.md) |
| 47 | **Phase 147: uncompressed AVI recording** - asked for by the owner 2026-11-13 | Bench | M | Compatibility with tools that want AVI. 8-bit only, timestamps in the sidecar, OpenDML for full-sensor runs. [`Phase147-Plan-AVI-Recording.md`](Phase147-Plan-AVI-Recording.md) |
| 48 | **Phase 148: TIFF** - asked for by the owner 2026-11-13 | Bench | M | A 16-bit snapshot of the data, TIFF-sequence recording, and SER to TIFF. [`Phase148-Plan-TIFF.md`](Phase148-Plan-TIFF.md) |
| 49 | **Phase 149: ready for any ZWO camera** - the owner's direction 2026-11-13 | Bench | M, in 6 stages | Deep sky and stars, with this camera and its successors. Removes the ASI678MC assumptions, adds capabilities, cooling, single long exposures, more than one camera, and the filter wheel. Its rules bind every phase from 146 on. [`Phase149-Plan-Any-ZWO-Camera.md`](Phase149-Plan-Any-ZWO-Camera.md) |
| 50 | **Phase 150: deep sky and stars** - outlined 2026-11-13 | Bench, then the sky | L | Sequences, calibration, star focus, star guiding, dithering. The alt-az mount limits subs; planned after 149.3. [`Phase150-Plan-Deep-Sky-Outline.md`](Phase150-Plan-Deep-Sky-Outline.md) |
| 51 | **Phase 151: airplane mode** - the owner's requirement 2026-11-13 | Bench | S | An internet connection is never required. Four services are used today (JPL Horizons, CelesTrak, IMCCE, pool.ntp.org), all as enrichments with caches; this proves offline start-up and every flow, shows each cache's age, and adds a prefetch before a trip. Rule 7 for every phase. [`Phase151-Plan-Airplane-Mode.md`](Phase151-Plan-Airplane-Mode.md) |
| 52 | **Phase 152: the AI assistant, solved rather than benched** - the owner 2026-11-13, **lowest priority** | Bench, then the owner's two machines | M | The model never changed since it was boxed in, and the check that would widen the box was never written. Preferred model where the hardware allows (benchmarked on the RTX 4090 PC), StarMachine's model as the fallback, both tested. Supersedes P3.6 option A. [`Phase152-Plan-AI-Assistant-Revisited.md`](Phase152-Plan-AI-Assistant-Revisited.md) |
| 53 | **Phase 153: taking the wiring out of main.cpp** - the owner's review 2026-11-13 | Bench | L, about 6 PRs | The largest untested surface becomes the most tested: an `AppCore` driven headless, then a controller per subsystem. [`Phase153-Plan-Main-Decomposition.md`](Phase153-Plan-Main-Decomposition.md) |
| 54 | **Phase 154: the hand-written network code** - the owner's review 2026-11-13 | Bench | M | Coverage-guided fuzzing first, then a decision with evidence. [`Phase154-Plan-Network-Surface.md`](Phase154-Plan-Network-Surface.md) |
| 55 | **Phase 155: turning "unproven" into a number, and hygiene** - the owner's review 2026-11-13 | Bench, then real nights | M | A register of unverified constants, a validation mode, real recordings replayed in CI; printf, dead code. [`Phase155-Plan-Constants-And-Hygiene.md`](Phase155-Plan-Constants-And-Hygiene.md) |
| 56 | **Phase 156: an unattended live-sky test run, handed to Claude Code** - the owner 2026-11-13 | The sky, then Claude Code on the imaging PC | L | The automated tests run under a real sky on the hardware build: targets outside the horizon limits skipped, failures recorded and passed over, a stop on clouds, a lost target or a stalled device, a park at the end. The checklist is updated with what passed, failed or was skipped, and the night's results go to Claude Code, which writes findings and opens a draft PR. [`Phase156-Plan-Live-Sky-Test-Run.md`](Phase156-Plan-Live-Sky-Test-Run.md) |
| 57 | **Phase 157: reliability qualification** - the strategic review, 2026-11-13 | Bench (emulator), CI | M | Fault injection with the safe outcome asserted, a multi-hour soak, SER and FITS read back by independent readers in CI, and a qualification report of what was actually measured. Release 3.4. [`Phase157-Plan-Reliability-Qualification.md`](Phase157-Plan-Reliability-Qualification.md) |
| 58 | **Phase 158: focus through the night** - the strategic review, 2026-11-13 | Bench, then nights | S-M | A focus history with the EAF's temperature, a refocus when focus drifts rather than only every N runs, then temperature compensation. Release 3.5. [`Phase158-Plan-Focus-Through-The-Night.md`](Phase158-Plan-Focus-Through-The-Night.md) |
| 59 | **Phase 159: QHY cameras** - reopened by the owner 2026-11-13 | Bench, then a QHY camera | M | An `ICamera` backend behind 149.1's capabilities. Release 3.6. [`Phase159-160-Plan-QHY-And-Player-One.md`](Phase159-160-Plan-QHY-And-Player-One.md) |
| 60 | **Phase 160: Player One cameras** - reopened by the owner 2026-11-13 | Bench, then a Player One camera | M | The same shape on Player One's SDK. Release 3.6 |
| 65 | **Phase 165: the sky's weather without Leoben** - the owner 2026-11-19 | Bench, CI, then nights | M | Leoben's astroweather ported into RadukCapture under `NetPolicy` (Rule 7), with site and rig from `rig.ini` (Phase 149): parsers and tables, a fetcher with a cache, a source switch with parity nights, a planetary verdict, and Dash reading the app's weather (closes 151.4). [`Phase165-Plan-Sky-Weather-Without-Leoben.md`](Phase165-Plan-Sky-Weather-Without-Leoben.md). Release 3.4 (suggested) |
| — | **Backlog, unscheduled** - the strategic review, 2026-11-13 | Bench | S each | A cross-session export of every observation record (CSV, JSON), planned for release 3.7. Unplaced: a Stellarium target handoff (its plugin on this PC), lunar feature measurement, and a mosaic quality check |
| 34 | **Phase 134: panels that dock together** - PLANNED 2026-11-11, defaults approved by the owner 2026-11-11 | Bench, then eyes on a screen | L, in 6 stages | Asked for by the owner: the operator panels (Histogram, Status, Sharpness, Temperature, ADC, both sky maps, GoTo, the player) snap together like Lego. Groups are derived from geometry, move as one and resize along shared edges, and F11 fills a monitor with the group. **134.0 to 134.4a merged (#126 to #129, #131). 134.4b (drag onto the dock, drop zones) and 134.5 (persistence) wait at row 34's place in the order (2026-11-11).** A dock window holds panels in a split tree and can go fullscreen. Panels are positioned, not reparented. Shift+drag pulls one out; the snap distance is 12 px. 134.0 is pure geometry and tests, with no pixel changes. [`Phase134-Plan-Panel-Docking.md`](Phase134-Plan-Panel-Docking.md) |
| 33 | **Phase 133: field proof for the 2026-11-07 night** - PLANNED 2026-11-08, **ahead of 132.3e at the owner's word** | Bench, then one clear night | M | The night's fixes are merged (#105), but only guiding and the target finder are proven on the sky. Autofocus has not run a sweep on the sky, four guiding fixes are bench-only, and the ~8° pointing error is open. Category 1 and 3 by the ranking above. The emulated mount learns the NexStar behaviours measured that night, and the scenarios gate the guiding fixes indoors. [`Phase133-Plan-Field-Proof.md`](Phase133-Plan-Field-Proof.md) |
| 32 | **Phase 132: the instrument UI** - PLANNED 2026-11-07, **PRIORITIZED by the owner 2026-11-07: first on the bench** | Bench, then eyes on a screen | L, in 11 stages | Asked for by the owner: away from the generic neon-cyan look toward a precision instrument (warm graphite, one muted accent, engraved hairlines, small-caps labels, tabular readouts). It also covers the HTML pages, which the app will write itself from its own tokens and embedded fonts. By the categories above it is category 5, but the owner has put it ahead of every other bench item, including row 7. It still ranks below the clear-night items, which need sky rather than bench time. Next stage: 132.10b, the dashboard restyle (132.0 to 132.9 and 132.10a are written). **132.10b also takes in PR #95's behaviour that `master` lacks** (listed under [Open pull requests](#open-pull-requests)), and comes after 135.1 and 135.2. It is built to be paused: one PR per stage, `master` field-ready between them, and a visual baseline diff (132.0) ahead of any pixel change. 132.1 drops the 10% green from night vision, which sits near the rods' peak and is the one stage that changes what the eye receives. It finishes 96.4b and 119.5 rather than restarting them. [`Phase132-Plan-Instrument-UI.md`](Phase132-Plan-Instrument-UI.md) |
| — | **Xbox controller** (P4.1) | **HELD** | M | No controller, no receiver, no Bluetooth in this machine. Feasibility proven (`8fed05a`); item 1 removes its software prerequisite. Phase 47's click-to-recentre is the other half of the same idea and is in |
| — | **Rebuild the knowledge database** | Needs network | S | **Demoted: it would not do what was claimed.** `Allen's Star Names` is listed as the mythology source in the builder's docstring and there is **no loader for it**, so a rebuild recovers no mythology for the 670 non-solar objects — that code was never written. The distances it was really wanted for are already in. What is left is Wikipedia summaries for objects that lack one: a 20–30 minute rate-limited fetch for marginal gain |
| — | **Mythology for the deep sky** | Content | M | The honest version of the item above. 670 narratives have no cultural context and no source is wired up to give them one. This is a content-sourcing decision, not a coding task |
| — | **Assistant: a larger model** (P3.6 option A) | — | M | Behind D4. An 8B at 4-bit fits the 2060's 6 GB |
| — | **Emulator blur, further** (P4.4a tail) | Bench | S | Only if full-sensor bench work becomes routine. Focusing the emulated EAF skips it entirely today |
| — | **AI runs on CPU** (D4) | — | — | Not actionable in code. Driver 546.01 caps at CUDA 12.3 |

### Found by the owner in the emulator, 2026-11-11: a failed calibration left the axes slewing

**Fixed in the PR that carries this entry; owes one look in the emulator.**
Slewed to Venus, pressed PLANET LOCK, the calibration failed, and Venus
ran off the screen; from then on lock never worked. `CentroidTracker::_HandBack`
switched the hand control's tracking back on but never stopped the two
variable-rate commands the calibration had sent (tracking plus the guide
offset, about 26 and 15 "/s). The real NexStar's hand control overwrites a
guide-scale rate, which hid this on the rig; the default emulator keeps it,
so the planet left at about 75 px/s and no later search could find it. The
hand-back now stops both axes first. `tests/rate_guide.cpp` section 5 failed
before the fix (both axes still commanded) and passes after. The
notification that said "Calibration refused - mount stopped" said neither
true thing; it now gives the reason and says tracking was handed back.
**Still open:** why the calibration failed on Venus in the first place.
The `[CAL]` lines in that session's log will say.

<a name="found-2026-10-25"></a>
### Found by the 2026-10-25 review

Every item here is a claim this file made that `git` or `grep` could
have refuted in a second, and nothing did.

- **"No tags, 58 commits"** (P5.4, P5.7). 13 tags and 220 commits.
  Corrected in both entries.
- **Three version numbers.** `src/Version.h` was `1.2.3` from
  `a1a64f6` on, though its own header says it is bumped on every push;
  the help file labelled features up to v1.2.7; the newest tag is
  `v2.0`, from 2026-10-12. **Settled by the owner the same day: the
  version is 2.0.** `Version.h` read `2.0.0` (CMake requires
  three parts), and the help file, the architecture note and the wiki
  say v2.0. The v1.2.4 to v1.2.7 labels stay, as dates of change.
- **Phase 46 was "DONE" here and `BUILT` in `PHASE-STATUS.md`.** The
  status file is the one that counts, and the button has never been
  pressed in the running app. This file now says built and gated.
- **P5.5 and P5.6 had status asserted only here.** This file ranks and
  does not assert status, so `PHASE-STATUS.md` now carries a row for
  every P5 item, and P5.6's outstanding connection test is tracked
  there.
- **The jog fix never reached the Done table**, and with it the note
  that the emulator had been blind to two of four jog directions.
  Added, and cross-referenced from clear-night item 14.
- **The `D:` path list was about half the real one.** Expanded, with
  the grep that produced it, because a fixed list is the thing that
  goes stale.
- Two rows were in the Done table twice, a section repeated the one
  above it, and two cited line numbers had drifted. Removed or fixed.

### Found 2026-10-18 — SAVE could erase a profile's note

**The NOTES box is not part of the rig, and SAVE treated it as if it
were.** Every other field SAVE writes is read back off the camera, the
focuser or the panel, where the live value is the true one. The note is
not like that: the box holds a note for ONE profile, and it holds
nothing at all until a profile is loaded into it. So SAVE aimed at a
profile that had not been loaded handed it an empty string. That is how
`saturn.ini` lost

> Longer exposure than Jupiter. Rings add contrast challenge.

during a night on Jupiter; it was typed back in by hand in `f2f2edc`
without the cause being found.

The box was emptier than it looked, too. Every panel section starts
collapsed, so `m_editNotes` is null until NOTES has been opened at all,
and the getter answered `""` for a missing control — which made the
loss unconditional on a fresh run, including for the profile just
loaded, because its note went into the cache that survives a rebuild
and nothing read it back.

Fixed in `202822f`: the accessors go through that cache, the box
records which profile its text came from, and
`NotesBoxMayReplaceStored` decides whether a SAVE may overwrite — keyed
by name, so a rename through EDIT fails safe. Emptying a profile's own
note still clears it. `tests/profile_notes.cpp` pins the rule,
including the `saturn.ini` case.

Same shape as D1 and the DLL below: nothing failed, nothing was logged,
and the loss was discoverable only by going to look for a note that was
no longer there. A kept note is now announced on the notification bar.

### Found by the 2026-10-17 review

**The test suite was passing on a file copied by hand.** `tests/_build`
is gitignored and `run-tests.ps1` never copied `sqlite3.dll`, so
`object_knowledge` passed only on this machine, in this working
directory, because the DLL had been put there during development. On
a clean checkout the gate failed. Reproduced by deleting the file,
then fixed: the suite copies it as part of the run and warns loudly
if the source is missing.

That is the same shape as the defect the test exists to catch —
`ObjectKnowledgeDB` fails *gracefully* without the DLL, so nothing
announces itself; it just quietly reports an empty knowledge base. A
gate that depends on an untracked file is not a gate.

### A decision for the owner, raised 2026-10-19

**P5.7, the license.** PolyForm Noncommercial 1.0.0 is source-available
and is not an OSI open-source license, so it is GPL-incompatible, it
will not be packaged by a distribution, and it is closed to anyone
whose employer runs a legal review. Against a stated bus factor of 1,
that costs more than the commit count does: N.I.N.A. is 79%
one author and survives anyway on MPL-2.0 and 78 contributors. Keep,
relicense or dual-license, with the trade-offs set out in P5.7. Not a
task, and not a recommendation already accepted.

### Both questions answered by the owner, 2026-10-17

**Phase 16, polar alignment: backlogged, not deferred.** The 8SE is
alt-az and there is no wedge, so the procedure does not apply. It
comes back only with a wedge and most likely a new mount, which makes
it a different project rather than a queued feature.

**Phase 77, the AutoStakkert launch: it works. Closed 2026-10-18.**
It had been struck off as "proven not to be ours" because the identical
command failed from a bare prompt, which pointed at AutoStakkert's own
state being wedged on this machine. The owner reported that AS
functions correctly here, so the premise was gone — and re-measuring
closed the question rather than reopening it.

Three runs, same 158 MB Jupiter recording, no reinstall or reboot:

| Route | Time | Result |
|---|---|---|
| Standalone, PowerShell | 51.4 s | stacked |
| Via `StackAsync`, the app's own path | 50.4 s | `ok=1`, 8 files |
| Via `StackAsync`, AS already open | 57.0 s | `ok=1`, 8 files |

All three log `Processing started` 0.45 s after `started...`, which is
the working signature. **There was never anything wrong with the app's
code**, and the third run kills the best remaining theory: a second AS
instance holding a single-instance lock. `StackAsync` does not check
for a running AutoStakkert, and one *was* running during the original
investigation, which made it look like the answer. It is not, so no
guard is needed.

What broke it originally is unexplained and not reproducible —
something about that day's machine state. Recorded as unexplained
rather than given a theory it does not deserve.

One trap found on the way, worth more than the bug: launched from Git
Bash or another MSYS shell, `/switches` are rewritten into paths
before AS sees them, and the symptom is identical. The log tells them
apart — a mangled launch shows **no `command line ...` lines at all**,
a genuine failure-to-begin shows every switch and then stops.

`AutoStackOnStop` stays off, now for its own reason: stacking is
minutes of CPU and should be opted into.
`tests\manual-autostakkert-launch.cpp` re-runs the measurement.

### Still open, carried from before

- **6.6 GoTo map learning** — phase 123 built the correcting half:
  every solve grades the map, and `PointingMapApply` applies it. Owes
  the sky (checklist 44) before anyone turns it on.
- **Clear-night items 1–12.** Item 13 is discharged (see below).
  Items 1 (`SHARP_CEIL`) and 3 (plate scale) are the two that other
  numbers depend on, and plate scale now matters more than it did:
  the assistant quotes it, the ADC tool derives from it, and the
  emulator's field of view is built on it.

### P4.3 · Emulator frame rate — DONE 2026-10-17

`RADUK_EMU_FPS=N` lifts the 20 fps cap. Measured in the app, not just
on the bench: **1280×960 at 120.3 fps, 147.5 MB/s, zero drops** —
which is the rate and the throughput clear-night item 13 exists to
de-risk, and which had never once been reached indoors.

Three things were wrong, not one:

1. `TARGET_MS = 50` was a hard 20 fps ceiling.
2. `sleep_for(TARGET_MS - renderMs)` sleeps for a DURATION measured
   after the work, so each frame's error fed the next, and at the
   default timer granularity it rounded 50 ms up to 62.4. That is the
   whole of the long-reported "16 fps". It is `sleep_until` a running
   deadline now.
3. Lifting the cap alone left every format pinned at exactly 64 fps —
   15.6 ms, the timer tick again. `Window::Run` raises the resolution
   for the app's own loop, which is why the app saw 19.6 where a bench
   harness saw 15.9; depending on that is depending on a side effect
   of the GUI. The generator raises it for the life of a capture now.

A frame is also never delivered faster than it is exposed. An emulator
that beat its own exposure would validate the pipeline against a
regime that cannot occur live, which is the trap the Phase 52 note
describes for `GetVideoFrame`.

**The one thing to know when using it:** the defocus blur dominates at
high rates. Measured at 1280×960 asking 120 —

| | delivered | render |
|---|---|---|
| no focuser | 120.2 fps | 4.0 ms |
| focuser **at** true focus | 120.0 fps | 4.0 ms |
| focuser 1500 steps out | **41.8 fps** | 22.0 ms |

So set `RADUK_EMU_TRUE_FOCUS` to wherever the emulated EAF actually
is, or `RADUK_EMU_BLUR_PX_STEP=0`, for a high-rate bench run. Leave it
defocused for autofocus work, where the blur is the point.

**Still unproven: the WRITE path at 120 fps.** The run above exercises
camera to capture thread to ring, which is most of the pipeline and
all of what was previously impossible. Driving an actual recording at
that rate needs the record button pressed — the WM_COMMAND id did not
reach the panel from outside — so the run-sized write buffer and the
SER writer have still not been seen at 147 MB/s. That is now a
five-minute manual check rather than a blocked one: launch with
`RADUK_EMU_FPS=120`, set 1280×960, press record, watch BUF and DROPS.

`tests/manual-emulator-delivery-rate.cpp` reproduces the table.

#### P4.3 — the original entry, kept for the record

> **The diagnosis below was wrong, and the correction is worth more
> than the plan was.** Driven directly, with no app around it, the
> renderer costs 63 ms at *every* format:
>
> | Format | Mean gap | fps | Throughput |
> |---|---|---|---|
> | 640×480 | 63.50 ms | 15.7 | 5 MB/s |
> | 1280×960 | 63.44 ms | 15.8 | 19 MB/s |
> | 1920×1080 | 63.43 ms | 15.8 | 33 MB/s |
> | 3840×2160 | 62.97 ms | 15.9 | **132 MB/s** |
>
> Flat across a 27× range of pixel counts. Whatever that 63 ms is, it
> is not per-pixel rendering. It is `sleep_for(TARGET_MS - renderMs)`
> rounding up to the 15.6 ms Windows timer granularity — 63 ms is
> four ticks — which is the **third** time that granularity has
> turned up as a ceiling in this codebase, after `Window::Run()` and
> the recording path.
>
> So `timeBeginPeriod(1)` or a precise wait is most of the fix, and
> the pre-rendered replay buffer this entry was written to justify may
> not be needed at all. Measure again after the sleep is fixed before
> building it.
>
> It also means the emulator's old 1280×960 cap had no performance
> justification even before phase 91 lifted it: 3840×2160 already
> delivered 132 MB/s, which is most of the way to the 147 MB/s clear-
> night item 13 wants to exercise.

The original entry follows, for the record.

The emulator delivers 16.1 fps measured directly, with no app around
it — not because of a frame-rate cap but because it *renders* a
limb-darkened banded planet with moons and seeing wander every frame,
at 62 ms a go. It overruns its own 50 ms `TARGET_MS` cap.

That is the only reason the capture pipeline has never been exercised
above 20 fps, and it is why clear-night item 13 exists at all.

Optimising the renderer is the wrong fix. Render a few dozen frames
once, keep them in memory, and serve them round-robin at a configured
rate. Then 120 fps and 147 MB/s are reachable on the bench, and the
decoupled recording path, the run-sized write buffer and the SER
writer can all be tested at the rate they were built for — indoors,
repeatably, and in a form `tests/` could eventually gate.

The frames need not be interesting. Nothing being measured at that
rate cares what the planet looks like; it cares about bytes per second
and whether any go missing.

### P4.4 · Full-sensor frame rate — **diagnosis was wrong, 2026-10-17**

> This entry claimed the display pipeline costs about 65 ns per sensor
> pixel per frame, that the full-sensor preview therefore runs at 1.7
> fps, and that this is true of the real rig. **All three are wrong**,
> and the error was the same one that produced the first P4.3
> diagnosis: a number was read off the screen and reasoned about
> instead of being measured at its source.
>
> **The 1.7 fps was the CAPTURE rate, not the preview's.** The preview
> and the camera rate are two different numbers and the LIVE line
> shows the camera's. Instrumented, the render loop was making **31
> passes a second** at 3840×2160 and 60 at 1920×1080 — it was never
> slow.
>
> | | pass | render | panels | present | capture |
> |---|---|---|---|---|---|
> | 1920×1080 | 16.7 ms | 7.0 | 0.8 | 0.5 | 10.4 fps |
> | 3840×2160 | 32.0 ms | 27.1 | 1.1 | 0.5 | 1.9 fps |
>
> **The slow capture is the emulator's defocus blur, and nothing
> else.** It had been measured at a flat 63 ms per frame at every
> format — but that benchmark never set a focus provider, so the whole
> defocus block was skipped, while in the app the focuser is connected
> and the emulated EAF sits 1500 steps off true focus. Measured both
> ways:
>
> | Format | no focuser | defocused |
> |---|---|---|
> | 640×480 | 62.3 ms | 62.1 ms |
> | 1280×960 | 61.9 ms | 63.5 ms |
> | 1920×1080 | 62.0 ms | **95.9 ms** |
> | 3840×2160 | 62.1 ms | **556.4 ms** |
>
> 556 ms is 1.8 fps, which is exactly what the app reports. 95.9 ms is
> 10.4 fps, likewise. The app accounts for none of it.
>
> **So there is nothing here for the real rig.** A real ASI678MC has no
> software blur; it delivers what USB and the sensor allow. Nothing in
> this entry describes a limitation in the field, and the help's
> warning that "full sensor is slow to preview" was wrong and has been
> removed.

### P4.4a · The emulator's defocus blur — DONE 2026-10-17

The blur cost 494 ms of the 556 ms a defocused full-sensor frame took.
Two causes, and the one in the title turned out to be the smaller.

**The stride.** The vertical pass walked each column with a step of
2*W bytes — 7680 at the full sensor — so every element was its own
cache line and the walk evicted what the next column needed. It is
done in tiles of 256 adjacent columns now, with the running sums for
the whole tile in a small hot array, so each row touch is contiguous
and every line fetched gets used. **556 → 348 ms.**

**The division, which was bigger.** The box filter divides once per
output element, and there are six full-frame separable passes per
rendered frame: fifty million integer divisions at 3840x2160. A
running sum over uint8 is bounded by 255*win, so a table of every
value it can take is a few hundred bytes and lives in L1. It is built
*by dividing*, so it is exact rather than approximately exact.
**348 → 190 ms.**

| | before | after |
|---|---|---|
| 1920×1080, defocused | 95.9 ms | 63.5 ms (at the floor) |
| 3840×2160, defocused | 556.4 ms | **190.3 ms** |
| app capture rate, full sensor | 1.8 fps | **5.8 fps** |

**Proved equivalent, not assumed.** `tests/manual-emulator-blur-
equivalence.cpp` grabs a defocused frame with the surface frozen and
the noise off and prints a checksum. Before and after match exactly at
both formats — `937f6ad165b01a5c` and `935a387ea2ff8f76` — so the
rewrite changed the speed and nothing else. That mattered: a blur that
is merely *close* would quietly move every sharpness measurement the
autofocus work depends on.

Still worth knowing: focusing the emulated EAF to 168000 skips the
blur entirely and gives ~16 fps at the full sensor, because
`TARGET_MS` is 50 and the app's `timeBeginPeriod(1)` lets the sleep
hit it. Further gains would need SIMD or fewer passes, and the
remaining 128 ms is honest work rather than waste.

### P4.5 · Preview no longer re-derives pixels it already has — DONE
**Shipped 2026-10-17.**

Found while measuring the above and kept, because it is a real saving
on the real rig and not just the bench. The render loop ran at 31
passes a second against a camera delivering 1.9, so **94% of passes
were re-debayering, re-stretching and re-uploading a frame already on
screen** — roughly 100 MB of memory traffic a pass at the full sensor,
near 3 GB a second, for a picture identical to the one already there.

The pixel work is now gated on the frame number and on a key covering
everything that changes what the pixels look like; the bitmap is drawn
again regardless, so every overlay stays live and interactive.

| | before | after |
|---|---|---|
| render, 3840×2160 | 27.1 ms | **2.0 ms** |
| loop | 31 passes/s | **57 passes/s** |

It did **not** raise the capture rate, which is how the bandwidth-
starvation theory got ruled out and the defocus blur found. Kept on its
own merits.

### Blocked on weather

`CLEAR-NIGHT-CHECKLIST.md` items 1–13. Nothing here can be advanced
indoors, and the list exists to keep that distinction honest.

Three worth doing first on the first clear night, because other numbers
depend on them:

- ~~**Item 13 — the capture pipeline at real frame rates.**~~
  **Settled on the bench 2026-10-17** and no longer a reason to spend
  a clear night. The emulator's 20 fps cap came off (P4.3) and a real
  recording ran at **293 MB/s with zero dropped frames** at
  3840×2160 — 556 frames, every one in the file, sitting on the disk's
  own measured ceiling. The decoupled recording path and the run-sized
  write buffer both held. What a real night still settles is whether a
  real ASI678MC over real USB behaves the same, which is a question
  about the camera rather than about our side of it.
- **Item 14 — click to recentre, on the sky.** Added 2026-10-18. The
  arithmetic is gated on the bench and the round trip is exact against
  the measured matrix, but the matrix itself comes from a real
  calibration on a real star, and no bench test can produce one. What a
  night settles: that a click lands the planet in the middle first
  time, and that the ten-second pulse ceiling is the right place to
  stop and slew instead. Until `b0015dc` (2026-10-18) the emulator
  ignored west and south jogs, so any recentring checked against it
  before then saw only two of four directions.
- **Item 1 — `SHARP_CEIL`**, which biases the capture gate and
  autofocus.
- **Item 3 — plate scale**, never once checked against the sky, and
  every arcsecond figure in the app derives from it, the ADC tool's
  included. **Before that night: install ASTAP's D80 database** (about
  1 GB). The full-sensor field is about 0.12° high and D80's rated floor
  is 0.15°, D50's 0.2°; H18, which the README still offers, is the older
  database D80 replaced. Solve a star-rich field (an open cluster in the
  Milky Way), not a bright star, and if it fails, run that frame through
  ASTAP by hand without the app's `-z 2` downsample before concluding the
  scale is wrong. [`Data-Sources-2026-11-11.md`](../research_notes/Data-Sources-2026-11-11.md)
  finding 2.

### Backlog — raised, not yet scheduled

#### B1 · The object panel clips its text, and bleeds it over the diagram — DONE 2026-11-12

**Closed 2026-11-12 (3.2.1), from the owner's report that a star's panel bled over the rest of the window.** The star case was still open: with no mythology column, the summary took the full width from beside the scale diagram and painted across it. It now goes beside the diagram, the derived lines' width, or below it at full width, whichever fits at the larger size (`objectpanel::PlaceSoloColumn`). Each derived line gets the height its wrap needs (`DerivedLineHeight`), so a wrapped line keeps its second row. Gated by `tests/object_panel_fit.cpp`. Still an estimate from an average advance, not a DirectWrite measurement; the clip stays as the backstop. Not yet seen on a screen.


**Phase 103 closed the clipping and the bleed.** The third instance is
only half closed: `Text` now clips to its rect, so a wrapped derived line
no longer overprints the next one, but the loop still gives each line a
1.3em box. A line long enough to wrap loses its second row. Rather than
overprinting it now disappears. The rest of this entry is the original.

Raised 2026-10-18 from a screenshot. Two defects in one section, and the
diagnosis is recorded here so it is not derived a second time.

**It clips.** The long prose description runs off the bottom of the
panel and stops mid-sentence. `ObjectPanel.h`'s one text helper calls
D2D `DrawText` with a *layout* rect and no
`D2D1_DRAW_TEXT_OPTIONS_CLIP`, so the height argument is advisory:
DirectWrite lays the whole string out and every line is drawn, with the
window edge — not the layout — doing the truncating. Nothing measures
first. `EstimateHeight` exists for that job, has **no call sites**, and
its own comment asserts the text "is clipped to the rect either way",
which is false.

**It bleeds.** For a star the prose runs straight across the scale
diagram. The width is `cw2 = aside.empty() ? colW : (colW - gut) * 0.5f`
— `aside` is mythology or discovery notes, which exist only for the nine
solar-system rows. So every star takes the full-width branch, and
because the left column deliberately does not clear the diagram
(correct at half width), the prose paints over it.

A third, smaller instance sits in the derived-lines loop: each line gets
a 1.3em rect while `y` advances 1.15em, so a wrapped derived line
overprints the next.

The fix wants measuring and fitting, not just a smaller font — though
the font should shrink too, since it is derived from window **height**
alone and never from how much there is to say. Two things in this
codebase already do the work: `SkyMapWindow::TextWidth` uses
`CreateTextLayout` + `GetMetrics`, which is exactly the measurement
needed, and `HelpWindow::FontPxFor` is the existing shrink-to-fit loop.
`ObjectPanel` already holds `m_dwrite`.

#### B3 · The dashboard's preview canvas has never shown an image — DONE 2026-10-25

**Fed, not labelled** (the owner's call). The app sends a small JPEG of
the preview, about twice a second, to dashboards that ask for one:

- **Render loop:** every 500 ms, and only while a client is subscribed,
  `DecimateFrame` (`src/net/PreviewFrame.h`) reads one Bayer cell per
  output pixel into a picture at most 640 wide, auto-levelled at the
  99.9th percentile. About 230 thousand cell reads at the full sensor.
- **Its own thread:** `PreviewStreamer` encodes with WIC and keeps only
  the newest picture; a slow consumer replaces, never queues.
- **Server:** binary messages, only to clients that sent
  `{"cmd":"preview","arg":"on"}` (so `apex_bridge.py` is never sent
  one), skipping a client whose socket is full. Every client socket now
  has a 500 ms send timeout, and a short send drops the client -- before
  this, a client that stopped reading could block `Broadcast()` and the
  render loop with it indefinitely.

Gated by `tests/preview_frame.cpp` (Bayer order, RAW16, sizes, the
auto-level, the subscription message, a WIC round trip, newest-wins)
and a new section of `tests/ws_server_loopback.cpp` (only a subscriber
receives it, as one binary frame, and "off" stops it).

Measured 2026-10-25 on the emulator, full sensor (3840x2160), blur
off, `RADUK_EMU_FPS=120`, 15 s per leg, read from the app's own
telemetry by a separate WebSocket client:

| | capture fps | dropped | previews |
|---|---|---|---|
| preview off | 36.5 | 0 | — |
| preview on | 36.7 | 0 | 1.94/s, 5.6 KB each, 11 KB/s |
| off again | 37.0 | 0 | — |

A subscriber that never reads: the healthy client's telemetry kept
coming (60 messages in 30 s), with one 1 s gap when a send to the
stalled client hit the 500 ms timeout and the server dropped it. That
is the designed worst case, and the most a stalled browser can delay
a command, STOP included -- the mount's own watchdog allows 8 s.
Not measured: the same while RECORDING. Recording runs on the capture
thread (`37b8c50`) and the preview touches only the render loop and
its own thread, but that is an argument, not a number.

The entry as raised:

Found 2026-10-25, testing P5.6 with the real dashboard. The RC tab's
centre column is a black `rcPreview` canvas under a HUD, and nothing
has ever drawn into it: no code in the dashboard calls `getContext` on
it, and RadukCapture sends no image over the WebSocket at all —
telemetry and a histogram only. It has been this way since the first
public release (`9bc0036`). The thing meant to feed it was the RTSP
stream, phase 7, which is `DROPPED`.

Category 3 in [How this is ranked](#how-this-is-ranked): a feature
that is on screen and does nothing. Two honest fixes were offered:

- **Say so.** Replace the canvas with a "telemetry only — no image
  feed" panel. Minutes.
- **Feed it.** A small downscaled JPEG of the current preview — a few
  hundred pixels wide, one or two a second — sent as its own message
  type over the existing socket. WIC is already in the tree for the
  `S` snapshot. Medium, because it must never cost the capture loop a
  frame, and the frame-rate sink it would add has to be measured, not
  assumed. The rule in the wiki still holds: raw frames never cross the
  network.

Found in the same test and already fixed: the dashboard could start a
recording and never stop one, because `rcIsCapturing`, the flag its
capture button reads, was declared and never assigned.

#### B2 · Product comparison against other astronomy imaging software

Raised 2026-10-18, **for a separate session to carry out.** Not research
to be done here.

**Precondition:** the documents must be true first. A capability
comparison run against documents that misstate what is built is worse
than none, because it produces a confident gap list with the wrong gaps
in it. That is what the 2026-10-18 truth pass was for; check
[`PHASE-STATUS.md`](PHASE-STATUS.md) is current before starting.

Compare against three groups:

- **Planetary capture peers** — FireCapture, SharpCap, ASICAP, AstroDMx
  Capture. The direct competitors for what this rig actually does:
  high-frame-rate planetary capture with ROI control and SER output.
- **DSO and automation suites** — N.I.N.A., SGP, Ekos/KStars. Where the
  expectations about sequencing, equipment profiles, plate-solve-and-
  centre and scripting come from.
- **Guiding and precision** — PHD2, as the reference for the
  measured-not-assumed calibration this app's tracker already follows,
  and the benchmark for any pointing-accuracy claim.

Dimensions worth judging: capture pipeline and sustained throughput;
sensor and ROI control; autofocus; tracking and guiding accuracy; plate
solving and pointing; **metadata and file-format obligations**, which is
where phase 48's observation record and FITS output get judged;
automation and scripting; ergonomics for night use; hardware breadth;
and data integrity — what each application actually guarantees about
frames reaching the disk.

The deliverable is a document ranking gaps **by value to this rig**, and
separating "genuinely missing" from "deliberately out of scope". ~~Full
stacking is the obvious second case: it is a stated non-goal, because
AutoStakkert does it better and nothing here would beat it.~~ **Reversed by
the owner 2026-12-04: stacking is a goal, however many years it takes and
whoever else it takes. [Phase 183](Phase183-Plan-Stacking.md).**

#### B4 · The PC clock is trusted and never checked

Raised 2026-11-11 by the data-source review, which considered pulling
IERS time corrections and found them unnecessary (finding 5): UT1 is
within 0.9 s of UTC by definition, no leap second is due, and TT minus
UT is a sound constant. The timing that is not checked is the Windows
clock itself, which stamps every SER frame and times every satellite
pass. A readiness line that warns when the clock is more than about 2 s
from a time server. Size S. **Promoted 2026-11-11 into 141.1**: a
mutual-event light curve is a timing measurement, so the clock is no
longer category 6.

#### B5 · Dash renamed Browser, for Browser mode

Raised 2026-12-24 by the owner, answering the PRD's decision OD-4: "rename
Dash to Browser for Browser mode". Dash keeps its role (the operator's
secondary mirror on an iPhone or iPad, and the automated-test surface; the
app first, Dash second), and the Public Observatory's guest viewers sit
beside it as a separate read-only role. The rename reaches the app's
labels and messages, the served page's title, `docs/TESTING.md` and
`tests/web`, the README, the Help and the wiki. Code identifiers and file
names can follow in the same change or later; the user-facing name comes
first. Size S. Not queued until it has a row in
[Next, in order](#next-in-order).

### Unstarted features, not yet scheduled

Ranked by value to this rig rather than by the original tier numbers.
Whether any of these is partly built is
[`PHASE-STATUS.md`](PHASE-STATUS.md)'s question, not this table's — this
one used to claim "nothing below is half-built", which stopped being
true the moment a phase was split in two.

| Phase | Feature | Effort | Note |
|---|---|---|---|
| ~~47~~ | ~~Pixel position / click to recentre~~ | — | **Done 2026-10-18.** `Ctrl`+click, on the measured guide calibration |
| ~~47b~~ | ~~Pixel position readout + directional rose~~, BUILT 2026-10-30 | M | Absolute RA/Dec under the cursor and a two-pair rose, in `src/sky/PixelWCS.h` with `tests/pixel_wcs.cpp` behind it. Two things came out of building it that the row did not anticipate: the ASTAP parser was discarding the sign of `CDELT1`, which is the parity of the optical train, so a mirrored train would have read east for west; and the solve needed an expiry, because an alt-az mount rotates the field while tracking and a stale WCS keeps naming coordinates with no outward sign of being wrong |
| ~~46~~ | ~~Connect / disconnect all hardware~~ | — | **Built and gated 2026-10-18; owes one press in the running app.** `[HW]` button; `MountProxy` keeps the mount pointer stable across a reconnect |
| ~~48~~ | ~~Go to previous image (framing recall)~~ | — | **Done 2026-10-25.** An observation record beside each capture and `Shift+G` to return to one. `WIRED (emu)`, `GATED (bench)` |
| ~~30~~ | ~~Push-to assistant~~ | — | **Built 2026-10-30.** Repeating solve, alt/az instruction, stops when centred. Owes a real session |
| ~~94~~ | ~~Real sky in the emulator~~ | **94.1-94.3 done, 94.4-94.5 backlogged, 2026-10-31** | Planned 2026-10-30: [`Phase94-Plan-Real-Sky-Emulator.md`](Phase94-Plan-Real-Sky-Emulator.md). The emulator is target-centric and has no stars: its background is a 1-in-4096 hash sprinkle of single pixels, so **no plate solve can ever succeed in the emulator** and every solve path is unexercisable indoors. Staged because the asks differ wildly in cost: a star as a target and live planet sizes are small, a solvable star field needs a catalog to about mag 14 (tens of millions of entries) because a full-sensor field is 6.4e-7 of the sky. The Moon is already the right size since phase 91; what it lacks is a terminator to focus on |
| ~~31/32~~ | ~~FWHM / Bahtinov focus~~ **single-star HFD+FWHM done 2026-10-31** | H | Star focus; autofocus is tuned for a planetary disc. **A visible gap in the comparison**: SharpCap ships multi-star FWHM, HFD and Bahtinov aids with Pro auto-scans, FireCapture has a third-party autofocus plugin, ASICap has coarse/fine EAF buttons. Nothing in this tree implements either measure (checked: no FWHM or Bahtinov code in `src/`), and the planetary-disc V-curve does not substitute for star focus. **Partly unblocked 2026-10-31**: 94.1 gives the emulator a real point source with an Airy pattern, so single-star FWHM and Bahtinov finally have something to be tested against, where before an implementation could only have been checked against a one-pixel hash sprinkle. **MULTI-star FWHM is still blocked** and now deliberately so: several stars in a 13 x 7 arcmin field needs a catalog to about mag 14, and 94.5 was backlogged with that cost on the table |
| 18 | AVI / ~~FITS~~ output | M | **FITS done as phase 106, 2026-11-01; AVI stays here until someone asks for it.** The original note: **FITS leads, AVI follows, and the comparison raises the value of both.** FITS is the interop format the post-processing chain consumes and is the one output that would let this project touch any photometric or deep-sky workflow; AVI is a legacy container that chain does not want. SharpCap and FireCapture both write FITS; ASICap does not, so "every competitor writes FITS" is too strong, but the two that matter do. Neither writer exists anywhere in `src/` |
| ~~19~~ | ~~Multi-session stats dashboard~~ | — | **Done 2026-11-03 as phase 124.** `[STATS]` on the rail |
| 34 | Solar / lunar framing | H | **Phase 97 + 97.4 + 97.5, 2026-10-31. Row complete at the bench.** Arithmetic, mount rate, operator report and mosaic EXECUTION all done; what is left is a clear night and lunar feature targeting. The app did not know how big the Moon was: `SkyObject.h` computes its longitude and latitude and **skips the distance term**, and `SunRADec` stops before the radius vector. Added in `src/sky/LunarSolarSize.h` (Meeus Ch.47 and Ch.25), checked against published extremes over a year — 356,819 / 406,501 km against 356,500 / 406,700. **The finding:** the full sensor sees 12.99′ × 7.31′ at 0.203″/px, so the Moon is 2.4 frames wide and 4.2 tall and needs eighteen panels; the Moon drifts 0.55″/s (2.71 px/s) against the stars, which is **0.05 px in a 20 ms exposure** (sidereal does NOT blur a lunar frame), 4% of the frame over a 60-second run, and **272″ against an 88″ overlap over an 8-minute mosaic — three times the whole overlap, so the mosaic does not close.** `ASCOMMount` was pinning `TrackingRate` to the literal 0 at two sites including every GoTo, with `1=Lunar, 2=Solar` in the comment beside it, and there was no rate abstraction at all (`IMount::TrackingMode` is the mount's frame, not its rate). Now `IMount::TrackingRate`, opt-in per backend, remembered so GoTo stops resetting it, set in the profile-apply funnel. Grid, serpentine ordering and the cos(dec) conversion in `src/sky/MosaicPlan.h`, gated by `tests/lunar_framing.cpp` (63 assertions) **97.4 found phase 97's diameters reached nothing: `PlanetApparentSizeAt` is the one path to the object panel's figure, its frame-fill sentence, its scale diagram and the emulator's disc, and the Moon and Sun were not in it — so the two largest objects the rig can point at had no apparent size anywhere. Routing them through it also fixed the emulator, which was rendering the Moon at a fixed 900-arcsec mean radius that cannot follow the 14% monthly swing.** It also surfaced a latent defect from #53: `LunarSolarSize.h` and `SkyObject.h` both defined `raduk::sky::AU_KM`, so any TU including both failed to compile, and nothing included both until 97.4 needed them together. `GoToPanel` now logs the framing report after a slew **97.5 drives the mount through the panels, and changed 97's own verdict: "does not close" was about FIXED offsets, and `MosaicRunner::Tick()` takes the target's position NOW every call, so the last panel is aimed where the Moon IS. Only the 54 px of drift within one panel is left, 7% of the overlap.** `Ctrl+Shift+M` starts and stops it. The runner is a pure state machine gated by `tests/mosaic_run.cpp`, which found two bugs in it: a slew timeout that could not fire on the one failure it existed for, and a default config that would have run · owes: lunar feature targeting (needs a crater catalogue with selenographic coordinates plus libration), mosaic execution, and a clear night — nothing here has seen the Moon. Plan in [`Phase97-Plan-Lunar-Framing.md`](Phase97-Plan-Lunar-Framing.md) |
| 43 | Deep sky image annotation | H | |
| 33 | Stellar photometry | VH | |
| 20 | Distribution / ASCOM support | VH | **Re-scoped 2026-10-19: split in two and neither half is VH.** Distribution is P5.4 (M, installer, tags, and removing the hardcoded `D:` paths). ASCOM is P5.3 (M, and the premise was wrong: it is live, not disabled). Carrying them as one VH item is most of why neither has been started |


### Partial, and known broken

| Item | State |
|---|---|
| 6.6 GoTo map learning | ◑ Built (phase 123): graded on every solve, applied by a setting that is off until the sky says it helps |

### Backlogged, not queued

| Item | Why it is not on the list |
|---|---|
| 16 Polar alignment assistant | Needs a wedge, and there is no wedge. Returns with a wedge and probably a new mount — a different project, not a queued feature |


---

<a name="live-sky-debt-consolidated"></a>
## Live-sky debt, consolidated

**Item 3, the plate scale, is the one to do first.** Added to this
list explicitly on 2026-10-19, because being carried inside "existing
items 1 to 10" had let it sit unweighted. By the comparison's own
weighting it is the single highest-value unticked item in the whole
project: `plateScaleArcsecPx = 0.203f` at `src/core/RigConfig.h:136` is
a calculated number that has never once been checked against the sky,
and **every arcsecond figure the application reports derives from it**,
the ADC advisor, the drift readout, the overlay scales, the emulator's
field of view and the figure the assistant quotes included. It also
costs no code: plate-solve one frame and read the comparison line the
app already prints. Nothing else on any list in this document returns
as much for as little.

Existing items 1–10 in `CLEAR-NIGHT-CHECKLIST.md`, plus two added by
this round:

- **11 · Histogram against a real sensor.** Do the bench half (P2.0)
  first, so the night is spent only on what the bench genuinely cannot
  answer.
- **12 · Sharpness readings on a real target.** Folds into item 1;
  listed so the owner's report is traceable to an answer.

- **13 · The capture pipeline at real frame rates.** Added
  2026-10-14, **largely discharged 2026-10-17.** The premise was
  wrong in an instructive way: the emulator's "16 fps" was
  `sleep_for` rounding to the Windows timer tick, not render cost.
  With the cap lifted, a real recording sustained 293 MB/s with no
  drops. Only the real camera over real USB is still untested.

## Tech debt

- **Prune telemetry.db after archive** (the owner, 2026-12-19: "we also
  need a phase to prune the databases when they are too big. So post
  archive we can prune. This is a later phase ... it could be years
  before we have to prune"). Not built, on purpose. Phase 206.0 (DB on
  the rail, PR #425) shows the sizes and warns past `WarnGb` (25 GB by
  default); that warning is this item's trigger. When it is picked up,
  the shape the owner asked for: prune only data whose SER is archived
  (or whose SER record and stack are kept, as `SerDeleteGuard.h` already
  decides for a delete), and only when a checked backup from the DB
  window is newer than the prune, so nothing pruned exists nowhere.
  Prune the bulk first (the pixel samples beside the database, then
  per-frame rows older than a cutoff), keep per-run and per-session
  summaries, record what was pruned in the database itself, then
  `VACUUM` with nothing recording. Show what a prune would free before
  it runs and prune only on his confirmation, like DELETE SERS.
  Measure first: which tables hold the bytes, once telemetry.db is
  large enough to matter (it was 1.2 GB with 73 sessions on 2026-12-19).

- **`autofocus_saturn` is too slow for a 10-minute limit** (raised
  2026-12-13: about 20 minutes on StarMachine). #353, merged the same
  day, runs its 22 runs at once (86 s against 16 min 31 s on a Linux
  bench at the Windows motor pace). **Owes one timing on StarMachine**
  before this is closed. #353 also found a data race in
  `EAFEmulator.h` (`m_isOpen`, a plain `bool` read by the motor thread
  and written by `Close`), left for a separate change.
- **The temperature focus model asked for a 2,947-step move on
  2026-12-12.** Fixed by #346 (merged 2026-12-13): the model pooled
  absolute focuser positions across nights; a slope now comes only from
  two sweeps of the same night at least 1 C apart. Kept here as the
  record; no clear-night item.
- **Slow memory growth over a long session** (the 6-hour emulator soak,
  2026-11-29; moved to tech debt by the owner the same day, since about
  70 MB a night is nothing on a 64 GB PC). The baseline between runs rose
  from 727 MB at one hour to 763 MB at six (about 7 MB an hour), and the
  recording peaks from about 1,396 to 1,459 MB; handles and threads were
  flat. Something accumulates rather than being freed (a list that only
  grows: the session log, focus history, the motion trail are the
  suspects). Also from that soak: the soak's memory check judges the slope
  of all samples, which the ~1.4 GB recording spikes dominate (it read
  -32 MB/h), so it cannot see a slow leak; it should judge the baseline
  (the lowest reading per window) instead. Once, from minute 192 to 201,
  memory stayed at the recording level for ten samples instead of one.
  Report: `reports\soak_20261129_115408.txt`.
- **Uranus has no ALIGN option** (the owner, 2026-11-24). **Done 3.3.129**:
  Uranus and Neptune are in the ALIGN list (Mercury is not; ask if wanted). The ALIGN list that feeds the pointing map offers bright stars
  and some planets but not Uranus, so a night spent on Uranus cannot add
  points to the map or improve its accuracy. Wanted: any solar-system
  target the app can compute (Uranus, Neptune, and the rest) offered for
  ALIGN like the planets already there, with its position computed for
  the moment of the align.
