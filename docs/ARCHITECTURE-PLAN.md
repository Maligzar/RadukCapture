# RadukCapture: technical architecture plan

Written 2026-12-24 against `master` `f5fa56d`. Deliverable 2 of the four
the owner asked for on 2026-12-23:

> "Technical Architecture Plan: How to evolve the existing C++ code without
> breaking the capture engine."

It serves [`PRD.md`](PRD.md), which says what RadukCapture becomes (three
disciplines as modes of one Operator Studio, and the Public Observatory as a
fourth pillar). This plan says how the code gets there. The backlog
deliverable turns its stages into roadmap rows with acceptance criteria; the
UI/UX specification lays out the screens these seams feed.

## How this document relates to the others

| Document | Says | Does not say |
|---|---|---|
| **This plan** | The capture engine's contract, the target module boundaries, the seams to cut, and the order to cut them in, with the test that proves each step changed nothing it should not | What to build next (the roadmap), or what state anything is in (the status file) |
| [`PRD.md`](PRD.md) | What the product becomes, by requirement ID | How it is built |
| [`../RadukCapture-Architecture.md`](../RadukCapture-Architecture.md) | How the app is built, in depth, through phase 153.3 | Anything after 2026-11-15 in its sections 12 and 13 (see [section 2.6](#26-documents-that-have-fallen-behind)) |
| [`Phase153-Plan-Main-Decomposition.md`](Phase153-Plan-Main-Decomposition.md), [`Phase154-Plan-Network-Surface.md`](Phase154-Plan-Network-Surface.md) | The two platform phases this plan builds on | The Public Observatory, modes, or the capture contract as one list |
| [`ROADMAP-Next.md`](ROADMAP-Next.md) | The only queue | |

Nothing here is queued by being written. A stage below becomes work when the
owner gives it a row in [Next, in order](ROADMAP-Next.md#next-in-order).

**Claim labels.** Unlabelled statements about the code were checked against
`master` `f5fa56d` while writing this. *(inferred)* marks this document's
reasoning. *(proposed)* marks a design or number the owner has not set.
*(recalled)* marks outside knowledge not checked here.

---

## 1. The short version

The capture engine is in good shape and is not what needs to change. Its
contract (section 3) is mostly enforced by code and bench tests already, and
the plan's first job is to write that contract down as one list and gate the
parts that are not yet gated.

What needs to change is the wiring around it. `src/main.cpp` is 18,686
lines, and almost all of it is one function, `RunApp`, from line 1046 to
about line 18,440: some 13,200 lines of locals and lambdas wiring
features together (main.cpp holds 609 lambda captures), then a render-loop
lambda of about 4,200 lines. At phase
153.3 (2026-11-14) main.cpp was 8,843 lines. It has more than doubled since,
while 13 more controllers landed in `src/app/`. The controllers took the
logic; their construction, hooks and the glue between features stayed in
`RunApp`. Every PRD pillar adds wiring, and the Public Observatory adds a
second audience for nearly every reading, so this is the change that
everything else depends on.

The plan, in five stages, each made of single-PR steps that keep behaviour
identical:

0. **Write the contract down and gate it** (docs and tests only).
1. **Take `RunApp` apart mechanically**: its locals become members of one
   `AppShell`, then feature blocks move to their own files, one per PR. No
   logic changes. Alongside: one frame-tap list for the capture thread, and
   one command table for remote commands.
2. **The Public Observatory's seams**: a presented-image bus carrying
   provenance, a night-state snapshot, the audience wall, the presenter
   strip, and a separate read-only guest listener. All of it reads; none of
   it touches the capture path.
3. **Release 4.0's platform**: discipline modes inside one shell (OS-1), the
   one target model (FD-5), and phase 154's network decisions.
4. **Deep Sky and hardware breadth**: a sequence runner, the calibration
   library, and capability flags on the device interfaces so a new camera or
   mount lifts a gate without touching the disciplines.

No rewrite, no new framework, no second process. Win32, Direct2D and C++20
stay (PRD NF-7).

---

## 2. The architecture as it is

### 2.1 Size and shape

Counted in phase 224.0 (A0.1), 2026-12-25.

| Area | Files | Notes |
|---|---|---|
| `src/core` | 260 headers and 13 `.cpp` | Devices, the capture engine, formats, analysis, focus, tracking, runners, telemetry. Mostly pure headers, which is why so much is bench tested |
| `src/sky` | 36 headers | Ephemeris, catalogue, SGP4, plate solving, WCS, lunar geometry, Jupiter events |
| `src/gui` | 64 headers, 3 `.cpp` | Win32 and Direct2D windows, layout, theme. `GoToPanel.h` (4,690 lines) and `ControlPanel.cpp` (3,869) are the largest |
| `src/net` | 16 files | The hand-written WebSocket server on port 8765, telemetry JSON, the preview JPEG streamer, Leoben, flights, SNTP |
| `src/app` | 27 headers | `AppCore`, the clock and UI-sink seams, the controllers, and their views |
| `src/main.cpp` | 1 | 19,025 lines; `RunApp` is lines 1,050 to 18,767 (17,720 lines) |
| All of `src` | | 167,660 lines |
| Tests | 291 bench suites in `tests/run-tests.ps1`, 71 scenarios, 10 Playwright specs | CI runs the bench suites and five scenarios as gates (mutual event, collimate, view layout, seeing, point solve), and two more that do not gate (retro record, transit) |

### 2.2 Threads and the frame path

The thread model is described in depth in the existing architecture file
(section 3.1) and [`wiki/Threading-Model.md`](../wiki/Threading-Model.md).
What matters for this plan is where frames go:

```
camera ── CaptureThread (time-critical)
            │
            ├─ frame sink, EVERY frame, on the capture thread
            │    ├─ CaptureManager::SubmitFromCaptureThread ─ WriteBuffer ─ writer thread ─ CaptureWriter (SER / FITS / AVI / TIFF)
            │    ├─ RetroRing::Push            (phase 186, only when retro-record is on)
            │    ├─ SatFrameTap::OnFrame       (phase 117)
            │    ├─ RoiFollowLink::OnFrame     (phase 107, moves the sensor window)
            │    └─ a frame counter            (phase 200.0)
            │
            └─ RingBuffer (64 slots, may skip)
                 ├─ GUI thread: PreviewRenderer (debayer, stretch, overlays)
                 │     ├─ present sink ─ ShareView::Present (rate-capped, phase 89)
                 │     └─ PreviewStreamer::SubmitRaw (raw frame, decimated and JPEG-encoded on its own thread) ─ WebSocket preview
                 └─ FrameAnalyzer (below normal) ─ CentroidTracker ─ MountProxy
```

The sink's five consumers are wired in one lambda in `main.cpp` (line 2,301),
two of them through file-scope globals (`g_retro`, `g_retroOn`).
`frame_sink_budget` (A0.3) runs the same five on full-sensor frames and
fails when the lambda calls anything it does not.

### 2.3 Composition

- **`AppCore`** (`src/app/AppCore.h`, phase 153.0) owns the devices, the
  ring, the capture thread, the analyzer, the tracker, the capture manager,
  the seeing monitor, and three controllers: autofocus, recording and
  Autorun. It also owns the clock and UI-sink seams and the exit stop
  (`StopForExit`).
- **The other controllers** (collimation, dark runs, home, Moon map, night
  plan, park, rig check, sky run, solve shot, throughput test, and the
  database, rig-model and SER-delete views) follow the same pattern: a class
  with a `Hooks` struct of `std::function`s, tested in `tests/` with fakes.
  But they are constructed in `RunApp`, and their hooks are lambdas
  capturing `RunApp`'s locals by reference.
- **`RunApp`** holds everything else: about 13,400 lines of construction and
  wiring, 16 file-scope static variables and some 15 helper functions above it, the remote-command queue and its
  26-branch dispatch, and the render-loop lambda (`window.Run([&]{ ... })`,
  line 14,481) that ticks every feature each pass.

### 2.4 The network surface

- One hand-written RFC 6455 server, port 8765, loopback by default; `WsLan`
  opens it to the network. A client with `WsToken` may send any command. A
  tokenless LAN client (`WsLanOpen`) gets telemetry and the preview and may
  send only the stops (`ws::CommandAllowedWithoutToken`, phase 154.0a). An
  internet `Origin` is refused.
- Commands arrive on the server thread, are parsed with `APEXCommand::Parse`,
  queued under a mutex, and run on the GUI thread.
- A client that falls behind on its send queue is dropped, so a slow phone
  cannot hold the server.
- **The app serves no web page.** Dash is `RadukCaptureDashboard.html`,
  opened as a file. A visitor's phone cannot open a file on StarMachine, so
  the PRD's guest viewer (PO-7) needs the app to serve a page over HTTP. That
  is a new network surface, and section 6.5 treats it as one.
- The telemetry JSON carries no protocol version field *(inferred from
  `APEXTelemetry::ToJSON`)*. Dash, the Playwright specs and the wiki's remote
  command list (checked by `tools/wiki_check.py`) all read it.

### 2.5 What already works in the plan's favour

- The device seams exist: `ICamera`, `IFocuser`, `IMount`, with `MountProxy`
  for run-time swaps. The hot path names no vendor type, and CI checks that
  ("Vendor names stay in the backend").
- Arithmetic lives in pure headers, and the rule "a phase that adds wiring
  adds it to a controller" (phase 153) is in force.
- Runners return actions and touch no hardware, so timing is tested on a fake
  clock.
- Two builds (emulator and hardware) compile on every push, and CI checks
  they present one UI ("Build parity").
- The share view already takes the finished image at its own capped rate
  (phase 89), which is the Public Observatory's founding rule (PRD PX2).

### 2.6 Documents that had fallen behind (refreshed in 224.0, A0.1)

- [`../RadukCapture-Architecture.md`](../RadukCapture-Architecture.md) said
  main.cpp was "about 8,950 lines". It now gives today's count and points
  here.
- [`../wiki/Architecture-Overview.md`](../wiki/Architecture-Overview.md)
  said `RunApp` was 4,305 lines, that the only file-scope state was the
  crash log and a mount pointer, and that nine translation units compile.
  It now gives today's figures and links this plan at the top.
- [`../wiki/Telemetry-and-Dashboard.md`](../wiki/Telemetry-and-Dashboard.md)
  called `telemetry.db` layout 7; it is 8.
- The phase 153 plan said CI cannot run the scenarios. It now notes that
  CI runs five of them as gates.

The figures in sections 2.1 to 2.3 were counted again at the same time.

---

## 3. The capture engine's contract

The capture engine is everything between the camera and a closed file:
`CaptureThread`, `RingBuffer`, `WriteBuffer`, `CaptureManager`,
`CaptureWriter` and the formats, `RecordingController`, the drop ledger,
`RetroRing`, and the frame sink's consumers. These invariants hold now and
must hold after every step of this plan. A change that weakens one needs the
owner's word, written into this table.

| # | Invariant | Enforced by | Gated by | Gap |
|---|---|---|---|---|
| CE-1 | **The capture thread never waits.** It takes only short locks that no other thread holds across I/O, a frame-sized allocation, a copy of more than one frame, or a wait. It never touches a disk, serial port, socket or window | Design; `SetFrameSink` swaps under the same lock the thread calls through (debt C3) | `capture_thread_submit`, `capture_wedge`, `frame_sink_budget` | Gated as a budget since 224.0 (A0.3): `frame_sink_budget` runs main.cpp's five consumers, all on, on 3840x2160 RAW8 and RAW16 frames with a recording taking each one, and fails past one frame interval at the sensor's top rate (p99) or four (worst). On StarMachine, 2026-12-25: worst 6.2 ms RAW8 and 8.7 ms RAW16, against 21 and 43 ms. It also fails when the sink lambda calls something it does not measure. The thread takes up to three uncontended locks a frame (the sink, `RetroRing`, the satellite tap). `RetroRing::Commit`, which copied the whole ring under its lock, was removed in 224.0 |
| CE-2 | **Recording never goes through the ring, and never drops silently.** While recording, every frame the sink sees enters `WriteBuffer` or is counted as an overrun. Every missing frame is classified in the drop ledger: SDK, buffer, skipped by choice, gap, implied missing, unexplained | `CaptureManager`, `WriteBuffer::Overruns`, `DropLedger.h`, `SerDropAudit.h` | `drop_ledger`, `ser_drop_audit`, `capture_write_fail`, `app_headless record` | Full-rate proof on the real camera is owed (146.2, PRD FD-1) |
| CE-3 | **The write buffer is sized to the run**, and a failed allocation refuses the start with a visible error | `WriteBuffer`, `DiskBudget.h` | `disk_budget`, `recording_cap` | |
| CE-4 | **Time only goes forward.** Frame stamps are QPC microseconds, SER stamps are exposure midpoints, and the preview never returns an older frame than it last returned (`ringSeq`, 161.1) | `CaptureThread`, `SERWriter`, `RingBuffer::GetLatestFrame` | `ser_timestamp_midpoint`, `ring_monotonic`, `timing_check` | |
| CE-5 | **One way to stop a recording.** Every stop goes through `RecordingController::End`, which restores USB polling; stops are checked when a frame arrives, so a dead camera cannot end a run on its own; exit flushes what is pending (`AppCore::StopForExit`) | `RecordingController`, `AppCore` | `rec_controller`, scenario `exit-while-flushing` | |
| CE-6 | **A wedge restarts, a fault retries.** No frame for max(1.5 s, 10 frame intervals) restarts capture; a USB fault retries once a second | `WedgeBudget.h`, `CameraRecovery.h` | `capture_wedge`, `camera_replug`, `fault_injection` | |
| CE-7 | **Recordings are finished even after a crash.** Unclosed recordings are repaired at the next start, with their records written | `CaptureRecovery.h` | `capture_recovery` | |
| CE-8 | **File formats are contracts with other programs.** SER as AutoStakkert's headless run reads it; FITS headers; AVI; TIFF; WinJUPOS names; the `_quality.txt` and `_observation.txt` sidecars (key = value, unknown keys ignored, so a newer app's record still reads) | The writers, `ObservationRecord.h` | `fits_format`, `avi_format`, `tiff_writer`, `observation_record`, `ser_reader` | AutoStakkert's acceptance of each format is a manual check (183.3's harness, clear-night item 109) |
| CE-9 | **Data files are contracts with the tools and with the future.** `telemetry.db` (schema version 8, migrated forward on open, never written by the emulator); `docs/sky_confirmations.jsonl`; `results.json`; `rig.ini` keys (checked against the wiki); profiles (versioned, migrated on load) | `Telemetry.h`, `TelemetrySqlite.h`, `ProfileManager.h` | `telemetry`, `database_vault_sqlite`, `wiki_check.py --check`, the tools' self-tests | Since 224.0 (A0.2) a change goes through [`src/core/SCHEMA-CHANGES.md`](../src/core/SCHEMA-CHANGES.md), beside `Telemetry.h`; `telemetry` fails when a version has no migration |
| CE-10 | **Hardware cannot be sent somewhere by accident.** `FocuserGuard` (no move from an unread position, none out of range or too long), the stop generation, the Sun guard, `Esc` as an unconditional stop, READY before anything moves, retired mount backends kept alive, hardware commands only with the token | `FocuserGuard.h`, `SunGuard.h`, `MountProxy.h`, `WsProtocol.h` | `focuser_safety`, `sun_guard`, `mount_stop_all`, `ws_protocol`, `ws_server_loopback` | |
| CE-11 | **The hot path names no vendor type, and core code does not print** | CI checks "Vendor names stay in the backend" and "No printf in core" | CI | |
| CE-12 | **Both builds compile and show one UI** | `build_all.bat`, CI "Build parity" | CI | |

**One rule that follows from all of them, for the Public Observatory and
everything after it:** nothing new joins the frame sink. A new consumer of
pixels takes them from the ring or from the presented image (section 6.1).
The sink is for work that must see every frame (recording, retro-record,
following the target on the sensor), and it stays at that.

---

## 4. Target architecture

### 4.1 Layers and the dependency rule

```
  Surfaces      gui/ (Operator Studio windows, audience wall, presenter strip)
                net/ (operator API on 8765, guest listener)         ── read the layers below
  ───────────────────────────────────────────────────────────────────────────
  Pillars       app/modes/ (Planetary, NEO, Deep Sky)   app/observatory/ (Public Observatory)
  ───────────────────────────────────────────────────────────────────────────
  Controllers   app/ (one per behaviour, Hooks, tested with fakes), owned by AppCore
  ───────────────────────────────────────────────────────────────────────────
  Services      sky/, core/ analysis, focus, tracking, telemetry store, session record
  ───────────────────────────────────────────────────────────────────────────
  Capture engine  core/: CaptureThread, rings, CaptureManager, writers, drop ledger   ── section 3
  ───────────────────────────────────────────────────────────────────────────
  Devices       core/: ICamera, IFocuser, IMount, backends, emulators, guards
```

**A layer includes only the layers below it.** The capture engine and the
devices include nothing from `gui/`, `net/` or `app/`. A new check in CI
(`tools/layer_check.py`, A0.4, built 2026-12-25 as phase 229.0) reads `#include` lines and fails a
pull request that adds an upward include. It starts as a ratchet over today's
exceptions, like `docs/control_style_baseline.txt`, so it never blocks work
already merged.

Directories stay where they are. `app/modes/` and `app/observatory/` are the
only new ones *(proposed)*. Moving files to match the diagram buys nothing
and conflicts every open pull request.

### 4.2 The composition root

`AppCore` becomes what phase 153 meant it to be: the owner of every
controller and service, built the same way by the window and by the headless
harness. `main.cpp` shrinks to its four jobs: read the config, build the
backends, build the core and the shell, run the loop. Phase 153's measure of
done (main.cpp under about 2,500 lines) stays the target.

Between them sits the **`AppShell`** *(proposed)*: the Operator Studio's
windows and the wiring that joins them to the core. It is where `RunApp`'s
locals go (stage 1). The core never sees the shell; the shell sees the core
through the controllers' public methods and the `IUiSink`.

### 4.3 The pillars

**Discipline modes (OS-1, PRD OD-2).** A mode is a small object, not a
program and not a window set:

```cpp
// app/modes/Discipline.h (proposed)
enum class Discipline { Planetary, Neo, DeepSky };
struct ModeSpec {
    Discipline  id;
    ToolSet     tools;        // which panel tabs and dock instruments show
    Defaults    defaults;     // profile family, format, exposure rails
    DockLayout  dock;         // per ViewLayout's regions
};
class ModeHost {              // owned by AppCore
    bool Switch(Discipline to, std::string* refusedWhy);  // refused while recording
    Discipline Active() const;
};
```

Switching changes the tools, defaults and dock. It never reconnects a device,
drops the target, closes a record, or moves a window. It is refused while a
recording or a runner is active, with the reason, in the way READY already
refuses. The modes share one `AppCore`, so the cost of OS-1 is mostly the
shell's work of hiding and showing panels by `ToolSet` *(inferred)*; the
UI/UX specification decides which tools belong to which mode.

**The Public Observatory** is orthogonal to the mode: on or off during any
discipline. It lives in `app/observatory/` and is built only from reads:

| Part | Reads | Writes | Thread |
|---|---|---|---|
| `AudienceService` *(proposed)* | the presented-image bus, the night-state snapshot | nothing outside itself | GUI |
| Audience wall windows (from `ShareView`) | `AudienceService` | pixels on their own screens | GUI, rate-capped |
| Presenter strip (in Operator Studio) | `AudienceService` | presenter actions, through the command table at Presenter role | GUI |
| Guest listener (`net/`) | the snapshot, JPEGs of the presented image | nothing; no command channel | its own thread |

A presenter action that would move hardware (a tour slew, PO-11) does not
move it: it asks the operator, and the operator's confirm goes through the
same controller and the same READY gate as any other slew.

---

## 5. The seams to cut

Each seam is a narrow interface introduced where the code today passes a
lambda or a local. In order of the stage that cuts it.

### 5.1 `AppShell`: `RunApp`'s locals as members (stage 1)

**Why this way.** `RunApp` cannot be split into functions as it stands:
every lambda captures locals by reference, so a block cannot move without its
captures moving too. Turning the locals into members of one heap-allocated
`AppShell`, with the same names and the same declaration order, lets a block
move to a function `WireX(AppShell&)` with its body unchanged except
`name` becoming `s.name`. That edit is mechanical, reviewable and, done one
block at a time, provable.

**Invariants of the move.**

- **Destruction order is behaviour.** Locals die in reverse order of
  declaration; members die in reverse order of declaration too, so the
  members must be declared in exactly the order the locals were. The exit
  path today depends on it (for example, `previewStreamer.Stop()` before the
  WebSocket server it sends through, line 18,376). A test in the headless
  harness constructs and destroys a shell on the emulators, under
  AddressSanitizer where the bench build allows *(proposed)*.
- **No behaviour change per PR.** The PR moves code, renames captures, and
  nothing else. A reviewer diff with whitespace and `s.` ignored should be
  empty *(proposed check: `tools/move_check.py`)*.
- **The render loop keeps its order.** Its passes move into a `TickList`
  (5.4), in the same order as today.

### 5.2 Frame taps: the sink as a list (stage 1)

Today: one lambda, five consumers, two globals. Target:

```cpp
// core/FrameTaps.h (proposed)
struct FrameTap {
    const char* name;
    void (*onFrame)(void* self, const FrameSlot*);  // no std::function: one call, no allocation
    void* self;
};
class FrameTaps {      // owned by AppCore; set only while capture is stopped, or through the sink swap
    void Add(FrameTap);            // at most kMaxTaps (8), fixed array
    void Run(const FrameSlot*);    // times each tap; keeps the worst per tap
    TapTimes Worst() const;        // into [STATS] and the drop ledger's run row
};
```

The recording submit is always tap 0. Retro-record, the satellite tap and the
ROI follower become taps 1 to 3, and the globals go into `AppCore`. Each tap's
worst time per run is logged, so a slow tap is seen in the record rather than
inferred from a drop. A bench test runs the taps on full-sensor RAW16 frames
and fails above a budget *(proposed: 1 ms total at the IMX678's full frame,
to be set from a measurement on StarMachine first)*.

### 5.3 The command table (stage 1, roles in stage 2)

Today: `WsProtocol.h` lists the commands a tokenless client may send, and the
render loop has a 26-branch `if` over command names. Two lists of the same
commands can disagree. Target: one table, each command declared once with its
name, its handler and the least role that may send it:

```cpp
// app/Commands.h (proposed)
enum class Role { Guest, Presenter, Operator };
struct CommandSpec {
    std::string_view name;
    Role             minRole;
    bool             movesHardware;   // logged with its source, rate-limited (154.3)
    bool             isStop;          // always allowed to a tokenless operator client (154.0a)
    void (*run)(AppShell&, std::string_view arg);
};
```

`ws::CommandAllowedWithoutToken` becomes a function of the table, so the gate
and the dispatcher cannot disagree (the property 154.0a bought by parsing with
the app's own parser, kept). `wiki_check.py` reads the same table for the
wiki's remote command list. Presenter actions (PO-10) are commands at
`Presenter`, sent from inside the app by the presenter strip; no network
client holds that role until the owner wants a second presenter (OD-8).

### 5.4 The tick list (stage 1)

The render-loop lambda becomes an ordered list of named ticks, each a
function on the shell, timed like the frame taps. The loop's own pulse
(`loopBeat`, phase 195.2) already measures the longest pass; the list says
which tick took it. Order is preserved exactly; reordering is a separate,
deliberate change.

### 5.5 The presented-image bus (stage 2)

Today `PreviewRenderer`'s present sink hands the finished RGBA to the share
view, valid only during the call, and the Dash preview is made from the raw
frame instead (`PreviewStreamer::SubmitRaw`, with its own auto-level
stretch in `PreviewFrame.h`), so Dash shows neither the operator's stretch
nor the live stack. Target:

```cpp
// core/PresentedImage.h (proposed)
enum class Provenance { Live, LiveStack, Captured, Reference };
struct PresentedImage {
    std::shared_ptr<const std::vector<uint8_t>> rgba;  // immutable once published
    int w, h;
    Provenance provenance;     // required: no constructor without it (PO-3)
    int stackFrames;           // for LIVE STACK (n)
    int64_t capturedUtcMs;     // for CAPTURED hh:mm
    std::string target;
};
class PresentedImageBus {      // one slot, newest wins, like PreviewStreamer's pending image
    void Publish(PresentedImage);           // GUI thread, at most kPublishHz
    std::shared_ptr<const PresentedImage> Latest() const;
};
```

- Published from the GUI thread at a capped rate *(proposed: 10 Hz)*, scaled
  to at most the largest audience screen, so a full-sensor frame never costs a
  33 MB copy per pass. Nothing is published while no consumer is registered,
  so with the Public Observatory off the cost is one branch, as phase 89's
  sink is today.
- Consumers: the audience walls (each rate-capped, as `ShareView` is), the
  guest listener's JPEG (encoded on its own thread, every 10 to 30 s, PO-8),
  the gallery's saved stills (PO-9), and Dash/Browser's preview once it moves
  over (which then shows what the operator sees).
- **Provenance is part of the type.** An image cannot reach the wall without
  a label, so PX1 is enforced by the compiler, not by remembering. A scenario
  checks every wall frame carries one (PRD 11.6).

### 5.6 The night-state snapshot (stage 2)

Today `APEXTelemetry` is filled field by field in the render loop and
serialized for Dash. Target: one immutable `NightState` *(proposed)*,
published once a pass by the GUI thread: target and its facts, discipline,
mount state (still, slewing, slew pending confirmation), recording, stack
count, seeing, tonight's events, the active tour stop. `APEXTelemetry`
becomes one serializer of it; the audience wall, the presenter strip and the
guest listener read the same snapshot. Readers on other threads take a
`shared_ptr` to the last one, so no reader holds the GUI thread.

The motion warning (PO-12) is a field of the snapshot set **before** a slew
command is sent, by the controller that sends it, with a minimum lead time
*(proposed: 3 s for a tour slew)*; the wall reads it like anything else.

### 5.7 Device capabilities (stage 4)

The device interfaces already use `Supports...()` for optional features
(`SupportsTrackingRate`, `SupportsVariableRate`). Hardware gates (PRD section
5) become the same kind of query *(proposed)*: `ICamera::Caps()` with
`hasSetPointCooler`, `isMono`, `maxSubSeconds`; `IMount::Caps()` with
`equatorial`, `canFlip`, `canGuidePulse`. A Deep Sky requirement marked
`Needs: cooled camera` checks the capability, not the build or the model
name, so adding hardware lifts the gate with no change to the discipline.

---

## 6. The Public Observatory in the architecture

This section collects what the PRD's P0 Public Observatory requirements need
from the code, so the UI/UX specification can design against real seams.

### 6.1 Cost to the capture (PO-2, PX2)

The wall, the strip and the guests read the presented image and the
snapshot. None of them is a frame tap, none takes the ring, none runs on the
capture thread. Their cost lands on the GUI thread (bitmap uploads per wall,
rate-capped) and on their own threads (JPEG). The proof is the throughput
test (146.4, `Ctrl+Shift+T`) and the drop ledger run with two audience walls
and a phone attached, against the same test with them closed: no unexplained
drop, and the GUI pass time within budget *(proposed: the wall adds under 2
ms to the longest pass at 1080p, set after measuring)*.

### 6.2 No errors on the wall (PO-14, PX4)

The wall never receives a toast or a dialog. `IUiSink` gets a second
implementation, the audience sink, that ignores everything; faults reach the
wall only as snapshot fields (camera lost, slewing, clouds) that the wall
turns into its own calm captions from a fixed table. With no fresh image for
a set time *(proposed: 5 s)*, the wall shows the last good image with its
CAPTURED time, or tonight's gallery. A scenario injects each emulator fault
(157's table) with a wall open and checks the wall's text against the table.

### 6.3 The presenter strip (OS-10, PO-10)

A shell panel, placed by the layout contract, that sends presenter commands
through the command table at `Presenter`. It owns no state of its own beyond
what `AudienceService` holds (the explanation level, the hold, the blank).

### 6.4 Screens

`WorkspaceLayout` places windows by role and remembers them per monitor set.
The audience wall becomes a role with an index *(proposed)*, so more than
one wall is placed and remembered like any other window (PO-1).

### 6.5 The guest listener (PO-7, PO-17, NF-3)

**A separate listener, not a role on port 8765** *(proposed; AD-2 and AD-3
below)*:

- Bound only while the Public Observatory is on, on its own port
  *(proposed: 8766)*, LAN only, never an internet origin.
- Answers `GET` for a fixed, compiled-in set of files (the guest page, its
  script, its fonts) and nothing else; no path from a request reaches the
  file system.
- After the page loads, a read-only WebSocket push of the snapshot fields a
  guest needs and the JPEG. **No command channel at all.** The only message a
  guest may send, once visitor questions are built (PO-13, P2), is one
  short text, size-capped and rate-limited, that lands in the presenter
  strip's queue.
- Holds nothing about a guest: no cookies, no names, no logs beyond counts
  (PX6).
- Reuses the server's hardened framing and the slow-client drop, and is in
  phase 154.1's fuzzing from its first commit.

The QR code on the wall encodes `http://<StarMachine's LAN address>:8766/`.
That needs a QR encoder (AD-6).

### 6.6 What waits for the owner's decisions already taken

- Visitor images to take home (PO-9's route) are deferred (OD-5): the
  gallery keeps stills on StarMachine, and the guest listener does not serve
  downloads until the owner decides.
- No hardware is added (OD-7) and no second presenter (OD-8): the Presenter
  role exists in the table and has no network client.

---

## 7. Migration, stage by stage

Each step is one pull request. "Proves it" names what must pass for the
step to merge, beyond the standing gates (the Windows build and bench tests).
**Scenario parity** means `tests\run-scenarios.ps1` run on StarMachine before
and after, with the same results, as phase 153 required of each extraction.
**Throughput** means 146.4's test and the drop ledger at full sensor, on the
real camera, with no unexplained drop.

### Stage 0: the contract, written and gated (docs and tests only)

| Step | Change | Proves it | Risk |
|---|---|---|---|
| A0.1 | Refresh the stale figures (section 2.6) and point the architecture file and the wiki at this plan. **Done in 224.0** | `wiki_check.py --check` | None |
| A0.2 | A schema and format change checklist beside `Telemetry.h`: bump `kSchemaVersion`, write the migration, add a migration test from the previous version, update the importer and the wiki. **Done in 224.0**: [`src/core/SCHEMA-CHANGES.md`](../src/core/SCHEMA-CHANGES.md), and `telemetry` checks every version has its migration | Review; `telemetry` | None |
| A0.3 | A bench test for CE-1's budget: run the frame sink's consumers on full-sensor RAW16 and RAW8 frames and record the worst time; retire `RetroRing::Commit` (or move its copy outside the lock). **Done in 224.0**: `frame_sink_budget`; `Commit` removed | The test, and `retro_ring` | Low: a measurement, and one unused method |
| A0.4 | `tools/layer_check.py` as a ratchet over today's includes | Its self-test, in CI | None at first; it only stops new upward includes. **Built 2026-12-25 (229.0):** three exceptions in `docs/layer_baseline.txt`, all `core/` including `net/` (`Sntp.h`, `LeobenWeather.h`, `LaunchFeed.h`) |

### Stage 1: `RunApp` taken apart (alongside release 3.5; no behaviour change)

| Step | Change | Proves it | Risk |
|---|---|---|---|
| A1.1 | `AppShell` declared with every `RunApp` local as a member, in the same order; `RunApp` builds one and binds references under the old names (the move 153.0 made for `AppCore`) | Scenario parity; a headless construct-and-destroy test | Medium: lifetimes. Mitigated by identical order and the destroy test **Staged, 2026-12-25:** each member is a `core::Slot` built on the local's old line (`core/Slot.h`), so construction order is unchanged as well as destruction; A1.1a (230.0) moves the 12 locals before `AppCore`; A1.1b (230.1) `AppCore` to the Moon anchor, with `RunApp`'s local types `MoonRec` and `MoonFp` named in `AppShell.h`; A1.1c (230.2) the camera's format, the ROI follow and the focuser's state; A1.1d (230.3) the mount's state and HOME's controller, stopping before `HomeRunner`, whose destructor joins a thread that calls lambdas still local to `RunApp` (a joiner never moves ahead of what its thread uses). A1.1e (230.4) moves `HomeRunner`'s state with its join left on the old line by a local `JoinHere`, then the rig check to the USB traffic manager. A1.1f (230.5) the WebSocket server to the preview streamer, each threaded one stopped on its old line by a local `StopHere`. Lambdas, references and function statics stay in `RunApp` |
| A1.2 to A1.n | One feature block per PR moves to `src/wiring/Wire<Feature>.h` as `Wire<Feature>(AppShell& s)`, called where the block stood, its body unchanged: the members it uses are bound under their old names at the top (`T& name = s.name.get();`). **As built (2026-12-26, 231.0):** `src/wiring/`, not `app/wiring/`, because a block includes `net/` and `gui/`, which `app/` may not (`layer_check.py` now ranks `wiring/` as the composition root, above every layer, so nothing else may include it). Each file is included by `main.cpp` and compiles in its translation unit, for two reasons: the blocks call `Log` and read `g_scenario`, statics of `main.cpp`; and a second unit that includes `AppShell.h` would compile most of the app's headers twice, on a machine that has already run out of compiler heap once (C1060). Separate `.cpp` files can follow once `Log` has a home outside `main.cpp`. A block whose top level declares a local that a lambda keeps does not move as it is: the local would die with the function. A1.2a (231.0) the WebSocket server's token and start, A1.2b (231.0) the preview streamer's sink. The share view, the command wiring and the object panel wait for A1.1 to reach their locals (`window`, `remoteCmdQueue`, `shareView`, `objectPanel`) | Scenario parity for the feature's scenarios; `tools/move_check.py` in CI (the block word for word in the base's `main.cpp` and gone from this one; only binds above it) | Low per PR; the count is large *(inferred: 30 to 40 PRs)* |
| A1.x | Controllers move from the shell to `AppCore` as their hooks stop capturing shell locals | That controller's bench test; `app_headless` | Low |
| A1.t | `FrameTaps` replaces the sink lambda; the retro globals move into `AppCore` | A0.3's budget test; throughput | **The one stage-1 step on the capture path.** Its own PR, nothing else in it, and throughput on StarMachine before merge (a code PR waits for fresh CI as always) |
| A1.c | The command table replaces the 26 branches and derives the tokenless list | `ws_protocol`, `ws_server_loopback`, Dash specs, `wiki_check.py` | Low: the gate's behaviour is tested both ways already |
| A1.k | The tick list replaces the loop lambda, same order | Scenario parity; the loop pulse unchanged within noise | Low |

**Order inside stage 1** *(proposed)*: A1.1, then the blocks that the Public
Observatory will touch first (the share view, the WebSocket wiring, the
preview streamer, the object panel), so stage 2 lands in files rather than
in `RunApp`. A1.t can go any time after A0.3.

**What to measure** (into `PHASE-STATUS.md`, as 153 did): `RunApp`'s line
count and the shell's member count at each step.

### Stage 2: the Public Observatory's seams (Public Observatory 1, after 3.5 and before 4.0)

| Step | Change | Serves | Proves it |
|---|---|---|---|
| A2.1 | `PresentedImageBus` with provenance; the share view moves onto it | PO-2, PO-3 | Throughput with the share view open, against before; a bench test that no image publishes without provenance |
| A2.2 | `NightState` snapshot; `APEXTelemetry` serializes it | PO-6, PO-12 | Dash specs unchanged; a bench test of the snapshot's fields |
| A2.3 | Audience wall windows by role, the audience `IUiSink`, the caption table | PO-1, PO-14 | The fault-injection scenario on the wall (6.2) |
| A2.4 | Roles in the command table; the presenter strip | OS-10, PO-10 | Bench test: a Presenter command cannot reach a hardware handler |
| A2.5 | Motion warning in the snapshot, set by the slewing controllers before the command | PO-12 | A scenario: the warning precedes every slew by the lead time |
| A2.6 | The guest listener, behind phase 154.1's fuzzing | PO-7, PO-17 | Fuzz targets for its request parser; a test that it has no command path; the owner's phone on the LAN |

### Stage 3: release 4.0's platform

| Step | Change | Serves |
|---|---|---|
| A3.1 | `ModeHost` and `ModeSpec`; the shell shows tools by `ToolSet` | OS-1 (PRD OD-2) |
| A3.2 | One target model: satellites and Horizons targets become `SkyObject` kinds, with adapters so `Sgp4.h` and the Horizons code keep their own maths | FD-5 |
| A3.3 | Phase 154.2's decision on the server (keep, vendored JSON, or `http.sys`), made with 154.1's fuzzing in hand, applied to both listeners | NF-3, FD-10 |
| A3.4 | The remaining phase 153 controllers (153.4 Jupiter services, 153.5 tracking) | FD-4 |

### Stage 4: Deep Sky A and hardware breadth

| Step | Change | Serves |
|---|---|---|
| A4.1 | A light-sequence runner, pure, returning actions like `AutorunRunner`, with the field-rotation budget as an input | DS-1, DS-6 |
| A4.2 | The calibration library keyed by exposure, gain and temperature | DS-5 |
| A4.3 | `ICamera::Caps()` and `IMount::Caps()`; gated requirements check capabilities | FD-9, DS-10 to DS-13 |
| A4.4 | Hand-off to Siril and PixInsight as `AutoStakkertRunner` hands off planets | DS-8 |

### Dependencies, in one line each

- Stage 2 needs A1.1 and the stage-1 blocks it touches; it does not need all
  of stage 1.
- A2.6 needs 154.1's fuzzing on the server's framing (it reuses it).
- A3.1 needs most of stage 1: modes hide and show panels the shell owns.
- Stage 4 needs A3.2 (one target model) for DS-3's framing assistant.

---

## 8. Risks

| Risk | Where | Mitigation |
|---|---|---|
| A mechanical move changes behaviour (a capture by value where it was by reference, a changed destruction order) | Stage 1 | Same declaration order; one block per PR; `move_check.py`; scenario parity on StarMachine; the headless destroy test |
| Thirty-plus small PRs conflict with feature PRs, each waiting two hours on Windows CI | Stage 1 | Order the blocks by what features touch next; take a block while no open PR touches it; rebase before merge, as the owner's rule already asks |
| A frame tap or the audience costs frames | A1.t, stage 2 | The budget test; throughput before and after; audience never a tap (section 3) |
| The guest listener becomes a way in | A2.6 | No command channel, GET of compiled-in files only, LAN only, bound only while on, fuzzed from the first commit |
| The flaky `focus_refine_routine` test (open, the owner chose not to fix it yet) fails a refactor PR and hides a real failure | All code stages | A refactor PR that fails only there is re-run once, as the PRD thread did; a second failure stops the merge |
| The scenarios cannot all run in CI | All stages | Five run as gates now; scenario parity for the rest stays a StarMachine step, named in each PR |
| Audience work pulls ahead of planetary work (PRD D1) | Stage 2 | Stage 2 is placed by the PRD's milestone (after 3.5); stage 1 is behaviour-neutral, so it helps 3.5 rather than competing with it *(inferred)* |
| Designing for hardware that is not coming | Stage 4 | Capabilities are queries with today's answers; nothing is built for a gated goal until the owner adds the hardware (OD-7) |

---

## 9. Open architecture decisions

Each with this document's pick. None blocks stage 0.

| # | Decision | Options | Pick |
|---|---|---|---|
| AD-1 | How to take `RunApp` apart | (a) `AppShell` and mechanical moves, one block per PR; (b) keep adding controllers and let `RunApp` shrink as they take wiring; (c) rewrite the wiring | **(a).** (b) is what happened since 153.3, and `RunApp` doubled; (c) is the riskiest change this project could make (153's own words) |
| AD-2 | Where guests connect | (a) a separate read-only listener, own port, bound only while the Public Observatory is on; (b) a guest role on port 8765; (c) `http.sys` now | **(a).** A port with no command code cannot be talked into a command. (c) waits for 154.2's prototype |
| AD-3 | Whether a tokenless client keeps STOP | (a) keep it on 8765 for the operator's own phone, and give guests (a separate listener) no STOP; (b) take STOP from every tokenless client | **(a).** It meets the PRD (a guest cannot stop anything) and keeps 154.0a's safety rule (stopping is never the dangerous direction) |
| AD-4 | Where the audience wall renders | (a) the GUI thread, rate-capped, as the share view does; (b) its own render thread | **(a)**, measured in A2.3. Direct2D is bound to the GUI thread's windows; a second render thread adds a device and a lock for a cost that a rate cap already bounds |
| AD-5 | When `ModeHost` lands | (a) at 4.0 with OS-1, carrying the discipline in the snapshot from stage 2; (b) earlier, before Public Observatory 1 | **(a).** Follows the PRD's milestones; the audience only needs to know the discipline, not switch it |
| AD-6 | The QR encoder for the guest link | (a) vendor a small single-header encoder under a permissive licence, pinned in `external/`; (b) write one | **(a)**, with the licence checked when it is vendored (an MIT-licensed one exists, *recalled*, not checked here). No GPL code (PRD section 13) |
| AD-7 | The layer check | (a) a CI ratchet from day one; (b) advisory until stage 1 ends | **(a). Decided by the owner 2026-12-26** ("Go with your pick"). It costs nothing on existing code and stops the next upward include. Built as 229.0 (A0.4) |
| AD-8 | The existing architecture file | (a) keep it as the as-built reference, refreshed in A0.1, with this plan beside it; (b) fold it into this plan | **(a).** They answer different questions: how it is built, and how it changes |

---

## 10. Glossary

- **AppCore**: the composition root; owns devices, the capture engine,
  services and controllers. Built the same way by the window and the
  headless harness.
- **AppShell**: the Operator Studio's windows and their wiring to the core;
  where `RunApp`'s locals go *(proposed)*.
- **Capture engine**: everything between the camera and a closed file
  (section 3).
- **Frame tap**: a consumer that runs on the capture thread for every frame.
- **Night-state snapshot**: the immutable picture of the night that every
  surface reads *(proposed)*.
- **Presented image**: the finished, displayed image, with its provenance
  *(proposed)*.
- **Scenario parity**: the same scenario results before and after a change,
  run on StarMachine.
