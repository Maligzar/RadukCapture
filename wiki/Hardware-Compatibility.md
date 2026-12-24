# Hardware Compatibility

What RadukCapture runs with, and how much of that has actually been shown.
It was built around one rig, a Celestron NexStar 8SE with a ZWO ASI678MC and a
ZWO EAF, and most of what lies beyond that rig is written but untested. This
page draws that line plainly, so nobody finds it by accident.

**Labels used here**

| Label | Meaning |
|---|---|
| **Used under the sky** | Run on the reference rig on a real night. Three nights so far: 2026-11-07, 2026-11-21 and 2026-11-23/24. The owner's per-feature verdicts are still being filed through REPORT, so [Feature Status](Feature-Status) may not show them yet |
| **Rig, indoors** | Run on the real hardware on the bench, not under the sky |
| **Simulator only** | Run against an emulator or a vendor simulator, never real hardware |
| **Written, untested** | The code path exists. Nobody has run it on this hardware |
| **Planned** | Not built. The phase is linked |
| **Not supported** | No code for it and no plan |

---

## Cameras

| Hardware | Status | Notes |
|---|---|---|
| **ZWO ASI678MC** (IMX678, 3840x2160, 2.0 µm, RGGB, USB 3) | **Used under the sky** | SER and FITS recordings on all three nights. On 2026-11-21, 63,891 frames of Saturn with 0 dropped. Sustained throughput at full rate on the real camera is **not yet measured** (phase 146) |
| Other ZWO ASI colour cameras | Written, untested | Same SDK path. Since 149.0 the plate scale, field and sensor limits come from the camera's own description, not from 678 literals. Expect rough edges until 149.1 |
| ZWO ASI mono cameras | Written, untested | The camera describes itself as mono with no Bayer pattern. Whether every view handles that is untested; 149.1 adds a cooled-mono emulator. A filter wheel and RGB sequencing are planned (149.5, 149.6) |
| Cooled cameras, long single exposures | Planned | 149.2 and 149.3, after release 4.0 with [deep sky](Roadmap-and-Phase-History) |
| A second camera (a guide camera) | Planned | 149.4. Reconnect already refuses to pick up a different model or serial in place of the main camera |
| ZWO EFW filter wheel | Planned | 149.5 |
| QHY cameras | Planned | Phase 159 |
| Player One cameras | Planned | Phase 160 |
| Other brands (ToupTek, SVBONY, DirectShow webcams, DSLRs) | Not supported | |

### The owner's imaging train

NexStar 8SE (8" SCT, 2032 mm nominal at f/10), then a **Celestron T-Adapter
for 8" SCT (part #93644)** in place of the stock visual back, then the
ASI678MC, focused by the ZWO EAF. The T-adapter puts the camera at a
different distance from the rear cell than the stock part did. An SCT reaches
focus by moving its primary mirror, so the working focal length shifts a
little with it. The size of that shift on this rig has not been measured: a
plate solve on a star field is the way to measure it (see
[Configuration Reference](Configuration-Reference#the-imaging-train-phase-1490)).

## Focusers

| Hardware | Status | Notes |
|---|---|---|
| **ZWO EAF** | **Used under the sky** | Connects, moves and reports position and temperature. **Autofocus and manual focus did not yet work under the sky** (owner's verdict, 2026-12-05). The focus phases since then are written, untested |
| No focuser | Supported | Every focuser call checks for an open focuser first. Focus controls do nothing, and the rest of the app runs |
| Other focusers, including ASCOM focusers | Not supported | `IFocuser` exists, with only the EAF behind it |

## Mounts

| Hardware | Status | Notes |
|---|---|---|
| **Celestron NexStar 8SE, StarSense hand control, direct serial** | **Used under the sky** | GoTo, tracking and PLANET LOCK held Saturn. Lock through the meridian and lock after ALIGN did not yet work (owner's verdict, 2026-12-05). The port is auto-detected |
| The same mount through CPWI (ASCOM) | Written, untested on this rig | Tried first when CPWI is installed. RELEASE hands the port back to CPWI |
| Other Celestron mounts that speak the NexStar hand-control protocol | Written, untested | Same command set. The safety machinery (cord wrap, keep-out sector, watchdog) assumes an alt-az fork |
| Other ASCOM telescopes | Simulator only | Name the driver with `AscomProgId`. Tested against the ASCOM telescope simulator |
| Equatorial mounts | Written, untested | Only through ASCOM, and nothing here handles a meridian flip. Long exposures [wait on an equatorial mount](Roadmap-and-Phase-History) (phase 150) |
| No mount | Supported | Capture, focus and analysis run. Mount features say "no mount connected" |

## Software the app works with

| Software | Status | Notes |
|---|---|---|
| ASTAP and a star catalogue (H18 or D80) | Emulator-tested | Plate solving and sync. The plate-scale check on every solve is emulator-tested (phase 110). A missing ASTAP gives a clear message |
| Ollama, `llama3.2:3b` | Optional | The assistant. The model name is fixed in `src/core/AIAssistant.h`. Runs on the capture PC at `localhost:11434` |
| AutoStakkert! 4 | **Rig, indoors** | `K` hands a finished recording to it |
| Leoben | Optional | Weather and seeing from a LAN service, with `LeobenUrl` |
| Windows | 64-bit only | Built with MSVC and the Windows SDK. The oldest Windows version that works has not been stated or tested |

## What this rig limits

The 2026-12-23 platform review was aligned with the roadmap
([the mapping](https://github.com/RadukIRL/RadukCapture/blob/master/docs/ROADMAP-Next.md#platform-review-2026-12-23)), and every item got a column saying whether the
hardware above limits it. 18 of its 63 items are limited by this rig. They are
listed here so anyone weighing similar hardware can see what it can and cannot
do, and so a later rig can show what changed.

| Limit | Hardware | Review items it limits |
|---|---|---|
| **Alt-az mount** | NexStar 8SE fork | The field rotates during a long exposure, so deep-sky subs stay short: exposure sequencing (47), guiding without a rotator (49), framing with rotation (52), multi-night projects (53), deep-sky processing (54). There is no meridian flip on an alt-az mount (50). The gear train shows altitude slack and azimuth drag, which shaped the December sky nights (1, 2, 3) |
| **Uncooled color sensor** | ASI678MC | No set-point cooling (47), darks that match only at the night's sensor temperature (48), RGB from the Bayer filter rather than a wheel (49), and a detail figure that cannot read below about 0.8" at 0.2"/px (14) |
| **Small field, fine scale** | 2032 mm at f/10, 2.0 µm pixels | 0.203"/px over 12.99' x 7.31': few reference stars for multi-star focus (46), moving-object detection (42) and astrometry (43, 44); the Moon needs 18 panels (52); drizzle gains nothing because the sampling is already finer than Nyquist (17) |
| **203 mm aperture** | 8" SCT | Whether a predicted close approach is bright enough to record (40) |
| **Focuser** | ZWO EAF | No position kept across a power loss, so the app distrusts it on reopen (4) |

**When hardware changes, the roadmap's table gets a new column, not an edit.**
Each row of the new column says *Lifted*, *Changed* or *Same* for the new rig,
beside this rig's entry. This page then gains a row for the new hardware.

---

## Before you try other hardware

- **There is no installer or binary yet.** You build from source. See [Getting Started](Getting-Started).
- **Run the emulator build first.** It exercises everything above without hardware, and it is how every untested path was written. See [Emulator and Testing](Emulator-and-Testing).
- **Set the imaging train.** `FocalLengthMm`, `FocalReducer` and the camera give the plate scale. A wrong focal length breaks guiding calibration and the plate-solve hint. See [Configuration Reference](Configuration-Reference#the-imaging-train-phase-1490).
- **Expect to read the log.** Device discovery says what it found and what it refused (`[ASCOMMount]`, `Mount: NOT FOUND (probed: …)`). See [Troubleshooting](Troubleshooting).

What happens when a device drops out mid-session is on [Failure Modes](Failure-Modes).

---

**Next:** [Device Layer](Device-Layer) · [Mount Control](Mount-Control) · [Failure Modes](Failure-Modes)
