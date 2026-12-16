# Build parity: one UI, two builds

The owner, 2026-12-12: "I think that there is a UI gap between the Emulator
and the Hardware build. The panels in the emulator look more current ...
the emulator build is absolutely the one that I want."

## What the audit found

There is no UI gap in the code. Both configurations compile the same
sources (CMakeLists.txt adds only the three device `.cpp` files to the
hardware build), and no `RADUK_EMULATOR` region creates, hides or lays out a
panel. Every region below swaps a device, runs a test scenario, guards the
simulated sky, or writes a log line.

The gap was in the exes. `launch_emulator.bat` has rebuilt the emulator
before every launch since 2026-11-09; nothing rebuilt `build\Release` except
`build_all.bat` and `try_branch.bat`. The logs from 2026-12-11 show it:

| started | exe | built | commit |
|---|---|---|---|
| 17:44, 17:46, 17:47 | hardware | Dec 8 20:12 | `c97643a` (#315), 4 merges behind master |
| 00:05 (Dec 12) | hardware | Dec 11 22:36 | `52e0e99` (#319), master at the time |

Since `52e0e99`, master has gained RIG CHECK in the Sky self-test (#323),
the dragged box and FOLLOW (#330), saved layouts that swap the panel screens
whole (#331), the 16-bit notice (#341), STOP ending a GoTo (#321) and the
AUTO FOCUS presets (#324, #325). An emulator launched today has them; the
hardware exe from last night does not.

The left panel that stayed scrolled after a resize (report 05:28,
CLEAR-NIGHT item 94) ran on the current `52e0e99` exe, so it was a real
bug in the shared panel code, fixed in #343, not a build gap.

## What keeps it from happening again

- `launch_hardware.bat` builds `build\Release` before it starts the app and
  refuses to start an exe whose build failed, like `launch_emulator.bat`.
- At startup the app compares the commit it was built from with its
  checkout's HEAD (`src/core/BuildFreshness.h`). When they differ the
  title bar says `[OUT OF DATE - rebuild]`, the notification bar names both
  commits and the launcher to run, and the log has a `[BUILD]` line. Outside
  a git checkout, or when it cannot tell, it says nothing.
- `tools/build_parity_check.py` (CI) fails when a file gains or loses a
  `RADUK_EMULATOR` region without this table changing, when a region draws
  UI and is not listed under "Allowed to draw", or when a launcher can start
  its exe without building it.

## Regions

A region is one `#if`/`#ifdef`/`#ifndef` naming `RADUK_EMULATOR`, with its
`#else` and nested `#if`s, up to its `#endif`.

| file | regions | why |
|---|---|---|
| `src/main.cpp` | 31 | Device setup: the hardware scan and its startup device dialog, the SDK camera check, focuser open (twice), mount connect, optical vs. reported focus. Emulator sky: target size, profile rendering, closed tracking loop, the sun guard switch and each place it is read (the satellite desk's guard too, debt S3), lunar phase, no horizon for the simulated mount. Scenarios (phase 125): the sandbox, `--scenario`, satellite FOLLOW and arm-pass commands, the mutual-event scenario's stand-in event and loopback time server (`RADUK_EMU_PHEMU_IN`, `RADUK_EMU_SNTP`, and the `SntpStandIn.h` include), COLLIMATE's simulated screws and `RADUK_EMU_COLLIMATION` (187.1). The transit scenario's stand-in transit (`RADUK_EMU_TRANSIT_IN`, phase 190.1; the panel gets it outside the region). Logging: `[PERF]` synthetic camera rate, self-test and rig-check `emulator` flags, status `emulator` field, startup line, the `rig` tag on focus history sweeps (so the temperature model leaves emulator sweeps out). |
| `src/gui/GoToPanel.h` | 1 | `ScenarioArmFirstPass`: the satellite clock jump a scenario uses. No control is added; the panel is the same in both builds. |
| `src/app/AppCore.h` | 2 | `EmuFault.h` and the disk-slow fault injection (`RADUK_EMU_FAULT`). |
| `src/sky/PointingModel.h` | 1 | The emulator keeps its pointing model in its own CSV so it never grades the real mount. |
| `src/core/ASICamera.h` | 1 | SDK header or stub. |
| `src/core/ASICamera2Stub.h` | 1 | Stub SDK functions. |
| `src/core/ASITypeMap.h` | 1 | SDK header or stub. |
| `src/core/CameraEmulator.h` | 1 | SDK header or stub. |
| `src/core/EAFEmulator.h` | 1 | SDK header or stub. |
| `src/core/EAF_focuser_stub.h` | 1 | Stub SDK functions. |
| `src/core/EAFFocuser.h` | 1 | Real focuser class or the emulator's. |
| `src/core/DeviceFactory.h` | 1 | Which camera, focuser and mount classes are built. |

## Allowed to draw

Regions that may hold UI calls, each because it is about finding devices or
driving a test, not a panel the owner works in:

- `ShowStartupDialog` the hardware build's device scan dialog, shown only when the camera, focuser or mount is missing; it offers retry or emulator mode.
- `No cameras detected` the hardware build's error box when the SDK finds no camera.
- `ScenarioArmedName` a scenario command that follows the satellite a scenario armed.
- `ScenarioArmFirstPass` a scenario command that arms a satellite pass.

Anything else that differs between the builds belongs behind the device
layer (`DeviceFactory.h`, the emulators, `useEmulator` at run time), never in
a panel.
