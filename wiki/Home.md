# RadukCapture

**RadukCapture is a Windows planetary imaging application that puts
high-speed capture, telescope control, focusing, image-quality measurement
and an observing assistant in one program.** You point it at Jupiter,
Saturn, Mars, the Moon or the Sun, and it finds the planet, holds it on the
sensor, tells you when the seeing is good, and records lucky-imaging video
(SER or FITS) for stacking.

**Who it is for.** Planetary imagers with a ZWO camera and a Celestron
alt-az mount who want capture software that measures instead of guessing,
says when it failed, and can be read and changed.

**What makes it different.**
- **Evidence over claims.** Every feature is labelled by how it was shown:
  under the sky, on the rig, in the emulator, or not yet at all. The labels
  come from a script, never from prose. See [Feature Status](Feature-Status).
- **One program for the whole rig**: camera, focuser, mount, plate solving,
  planet tracking, seeing and dispersion advice, and Browser mode for a phone.
- **It runs without hardware.** Device emulators follow the real ZWO SDK and
  NexStar behaviour, so all of it can be tried, and tested, on a laptop.
- **No internet required, and no cloud.** Online data is an optional extra
  with a local cache, and the assistant runs locally on Ollama.

**What it runs on.** A ZWO ASI678MC, a ZWO EAF and a Celestron NexStar 8SE
are the reference rig. Other ZWO cameras and ASCOM mounts have code paths
but are untested. The full list, with what has been shown on each, is on
**[Hardware Compatibility](Hardware-Compatibility)**.

**Where it stands.** **Alpha**, not yet open to testers, no installer
(first tag [`v3.3.125-alpha.1`](https://github.com/RadukIRL/RadukCapture/releases/tag/v3.3.125-alpha.1),
a source pre-release). It has been out under the sky on five nights
(2026-11-07, 2026-11-21, 2026-11-23/24, 2026-12-05/06 and 2026-12-11/12),
on Saturn, Jupiter, Mars, Uranus and Venus. On 2026-12-11/12, RUNS recorded
55 Jupiter runs, 51 of them a full 191 s (640x480 16-bit, 215 fps), through a
complete Great Red Spot transit, with 0 dropped frames by the app's own count.
PLANET LOCK held a median of 1.2 to 2.5 arcseconds through run 32 of the last
sequence, then degraded as Jupiter neared 69 degrees, where it lost the planet. Locking through the meridian, LOCATE after a slew,
REFINE focus and the sky self-test failed at the scope and are being iterated.
Each verdict is on [Feature Status](Feature-Status), filed from the owner's
REPORTs. Nothing is fully sky-proven yet. The indoor measurement of the real
camera's throughput (phase 146) is still owed.

**See it.** [Screenshots](Screenshots) of every window, day and night,
and the [Gallery](Gallery) of images captured with it under the sky.
**Try it.** [Getting Started](Getting-Started) builds it from source, with or
without hardware, in a few minutes.

### Under the hood

Pure Win32 and Direct2D, no frameworks, about 81,500 lines of C++ across 202
source files (counted 2026-11-13). It talks to each device directly: the ASI
SDK for the camera, the EAF SDK for the focuser, and for the mount, ASCOM
through CPWI when it is installed, else the raw NexStar serial command set.
Planetary imaging comes first. Deep sky and stars, with the ASI678MC and the
ZWO cameras that follow it, are planned. See
[Roadmap and Phase History](Roadmap-and-Phase-History#planned-from-2026-11-13).

This wiki is the deep reference: what each subsystem does, why it is built
the way it is, and where in the source to look. It is derived from the
source tree, [`RadukCapture-Architecture.md`](https://github.com/RadukIRL/RadukCapture/blob/master/RadukCapture-Architecture.md)
and [`RadukCapture-Help.md`](https://github.com/RadukIRL/RadukCapture/blob/master/RadukCapture-Help.md).

---

## Start here

| If you want to | Read |
|----------------|------|
| Understand what this is and why it exists | **[Overview](Overview)** |
| See what it looks like | **[Screenshots](Screenshots)** |
| Know what has actually been shown to work, and how | **[Feature Status](Feature-Status)** |
| Check whether your camera, focuser and mount will work | **[Hardware Compatibility](Hardware-Compatibility)** |
| Know how this compares to SharpCap, FireCapture and the rest | **[Comparison With Other Software](Comparison-With-Other-Software)** |
| Build and run it tonight, with or without hardware | **[Getting Started](Getting-Started)** |
| See how the whole thing fits together | **[Architecture Overview](Architecture-Overview)** |
| Find the file that owns a behaviour | **[Code Map](Code-Map)** |
| Operate the rig on a real night | **[Operations Guide](Operations-Guide)** |
| Fix something that is not working | **[Troubleshooting](Troubleshooting)** |
| Know what happens when a cable is kicked or the disk fills | **[Failure Modes](Failure-Modes)** |
| Know what a remote client can make the telescope do, and what leaves the PC | **[Security and Privacy](Security-and-Privacy)** |

---

## The map

### Foundations
- **[Overview](Overview)** — purpose, design philosophy, target hardware, two-machine setup
- **[Screenshots](Screenshots)** — every window and panel tab, day and night
- **[Hardware Compatibility](Hardware-Compatibility)** — what runs with what, and what has been shown on each
- **[Comparison With Other Software](Comparison-With-Other-Software)** — where this sits against SharpCap, FireCapture, ASICap, N.I.N.A. and Sequence Generator Pro, and what the ranking says to build next
- **[Getting Started](Getting-Started)** — CMake, both build configurations, first launch
- **[Architecture Overview](Architecture-Overview)** — layer map, window architecture, data flow
- **[Threading Model](Threading-Model)** — six threads, who owns what, the handoff rules

### The capture path
- **[Capture Pipeline](Capture-Pipeline)** — ring buffer, write buffer, the lock-free state machines
- **[Recording and SER Format](Recording-and-SER-Format)** — SER v3 on disk, timestamp trailer, per-frame quality scores
- **[Image Analysis](Image-Analysis)** — histograms, sharpness, seeing score, the quality gate, quick-look stacking, dark/flat masters

### The hardware
- **[Device Layer](Device-Layer)** — `IMount`, camera and focuser wrappers, compile-time device selection, USB arbitration
- **[Mount Control](Mount-Control)** — NexStar serial, watchdog, cord-wrap tracking, keep-out sector
- **[Tracking and Guiding](Tracking-and-Guiding)** — three-stage acquisition and measured guide calibration
- **[Autofocus](Autofocus)** — V-curve scan, local parabola fit, and the revert that makes it honest

### Sky and intelligence
- **[Sky, GoTo and Plate Solving](Sky-GoTo-and-Plate-Solving)** — catalog, polar sky map, ASTAP, pointing model
- **[Advisors](Advisors)** — atmospheric dispersion, auto-exposure, readiness check, unprompted advice
- **[AI Assistant](AI-Assistant)** — local Ollama client, context assembly, object knowledge base

### Presentation and remote
- **[Rendering and UI](Rendering-and-UI)** — Direct2D preview, overlays, night vision, control panel
- **[Telemetry and Dashboard](Telemetry-and-Dashboard)** — RFC 6455 server, APEX JSON, remote commands
- **[Security and Privacy](Security-and-Privacy)** — who can connect, every remote command by what it moves, what leaves the PC

### Reference
- **[Configuration Reference](Configuration-Reference)** — `rig.ini`, target profiles, every key
- **[Emulator and Testing](Emulator-and-Testing)** — full device simulation and its environment switches
- **[Operations Guide](Operations-Guide)** — first night, keyboard map, file layout
- **[Troubleshooting](Troubleshooting)** — symptom to cause to fix
- **[Failure Modes](Failure-Modes)** — detection, notice, recovery and data kept when a device, the disk or the app fails
- **[Code Map](Code-Map)** — every source file and what owns it
- **[Roadmap and Phase History](Roadmap-and-Phase-History)** — what is built, what is not, in what order
- **[Glossary](Glossary)** — the domain vocabulary

---

## The shape of the thing in one diagram

```mermaid
flowchart LR
    subgraph HW[Hardware]
        CAM[ASI678MC<br/>USB3]
        EAF[ZWO EAF<br/>USB2]
        MNT[NexStar 8SE<br/>serial]
    end

    subgraph CORE[Capture core]
        CT[Capture thread<br/>RT priority]
        RB[(Preview ring<br/>64 slots)]
        WB[(Write buffer<br/>512 slots)]
        WT[Writer thread]
        SER[[SER v3 file]]
    end

    subgraph ANALYSIS[Analysis]
        FA[Frame analyzer<br/>below-normal]
        TRK[Centroid tracker<br/>correction thread]
        AF[Autofocus thread]
    end

    subgraph UI[Main / GUI thread]
        D2D[Direct2D preview<br/>+ overlays]
        PANEL[Win32 control panel]
    end

    CAM --> CT --> RB
    RB --> D2D
    RB --> FA
    RB --> WB --> WT --> SER
    FA --> TRK --> MNT
    FA --> AF --> EAF
    FA --> D2D
    UI --> WS[WebSocket telemetry<br/>500 ms]
```

---

## Conventions in this wiki

- Source references look like `src/core/RingBuffer.h:106`. In the published
  wiki they link to the exact commit it was published from, named in the
  footer of every page with the app version, so a line number points at the
  code it was written against. `tools/wiki_check.py` checks in CI that every
  linked file exists, every line number is inside its file, every internal
  link resolves, and the documented `rig.ini` keys and remote commands match
  the code.
- **Why it is this way** boxes carry design rationale lifted from the
  source comments. The codebase documents its own reasoning unusually
  well, and that reasoning is the most valuable thing in it.
- Numbers presented as constants (`S3_MAX_PULSE_MS = 500`) come from the
  source. Numbers describing the rig (plate scale, sensor specs) come from
  the hardware and are stated as such.
