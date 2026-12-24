# Failure Modes

What happens when something goes wrong mid-session: how the app notices, what
it tells you, what it does on its own, and what is left on disk. Normal
operation is on the subsystem pages. This page is for the night when the cable
gets kicked.

**How sure each row is.** These are what the code does, read from source. Few
of them have been provoked on the real rig. The last column names the test that
exercises each one, or says plainly that none does. The emulator can unplug its
camera on cue (`RADUK_EMU_REMOVE_AFTER_S`, see
[Emulator and Testing](Emulator-and-Testing#scene-and-faults)).

---

## Recording and disk

| Failure | Detected by | You see | Automatic recovery | Data kept | Tested by |
|---|---|---|---|---|---|
| **Disk nearly full** | Free space on the output volume, checked once a second against a floor: the larger of 256 MB and what is still in memory | The run stops, with "disk nearly full" as the reason | None. Nothing more is accepted | **Every frame already captured reaches the file.** The writer keeps draining | `tests/capture_write_fail.cpp` |
| **A disk write fails** | The writer's write call returns an error | The run stops, with "disk write failed" | None | Frames on disk are kept. **Frames still in RAM are lost** | `tests/capture_write_fail.cpp` |
| **Disk too slow** (write buffer filling) | The write buffer reaching the recording cache safety stop (`CacheStopPct`, 95% by default, set in Settings), checked on the capture thread after every frame (phase 210.0) | The run stops, with "recording cache full" as the reason, and the bar says the percent; the RAM line counted down to it beforehand | None. Nothing more is accepted | **Every frame already captured reaches the file**, none dropped; `cache_stop_pct` in the observation record | `tests/cache_guard.cpp`, `tests/fault_injection.cpp cache-full` |
| **Disk too slow, safety stop off** (tests only: nothing in `rig.ini` can turn it off) | The write buffer refuses a frame | The write-overrun count rises | None. Recording continues | Each refused frame is missing from the file and counted | `tests/fault_injection.cpp disk-slow-overflow` |
| **App crashes while recording** | | The app is gone | The crash handler stops the mount | The SER `FrameCount` (FITS `NAXIS3`) is patched on disk once a second, so the file opens and counts its frames up to the last patch. **The timestamp trailer is lost**, since it is written at close | `tests/capture_header_live.cpp`, `tests/fault_injection.cpp` |
| **Power fails** | | Everything is off | None | At best as for a crash. Anything still in the Windows write cache is lost too. Not tested | Not tested |
| **A run that records nothing** | Zero frames at close | Nothing is left behind | Leaves no file, sidecar, record or list entry | | `tests/capture_thread_submit.cpp` |

**Acquired, submitted, written.** The app keeps these apart. The camera
driver's own drop count covers frames lost before they reached the app (USB,
bandwidth). The write-buffer overrun count covers frames that arrived but
could not be queued for disk. Frames the quality gate or a pause turned away
are counted as **skipped by choice**, never as drops. See
[Capture Pipeline](Capture-Pipeline) and [Recording and SER Format](Recording-and-SER-Format).

**Checking a recording afterwards.** `python tools/check_recordings.py --scan <folder>`
reads every SER and FITS with a reader written from the SER v3 specification,
not from the app's code, and checks structure and timestamps. It exits 1 on
any file that fails.

---

## Camera

| Failure | Detected by | You see | Automatic recovery | Data kept | Tested by |
|---|---|---|---|---|---|
| **USB drop or unplug** | The SDK returns "camera removed" or "closed" | `*** CAMERA FAULT ... attempting recovery every 1s ***` in the log, a camera FAULT line in the session log, then `Recovered` with the restart and re-open counts | Every second: restart on the same handle, else close, find the **same model and serial**, re-open, and restore the settings. A different camera, such as a guide camera, is never taken in its place | Frames written before the drop stay in the file. None arrive during the fault. Whether a recording carries on into the same file after a re-open has not been tried on hardware | `RADUK_EMU_REMOVE_AFTER_S` in the emulator |
| **Camera stalls** (no frame, no error) | No frame for max(1.5 s, 10 frame intervals) (`WedgeBudget.h`) | `Pipeline wedge (no frame for N ms) — RestartCapture` | Restarts capture. If that fails, it becomes a camera fault, above | As above | `tests/capture_wedge.cpp` |
| **Frames dropped on USB** | The SDK's dropped-frame count | `LOST` rises on the HUD | None. Lower USB bandwidth or the data rate ([Troubleshooting](Troubleshooting#frames-dropping-lost--0)) | Dropped frames never reach the app | Seen on the real camera |

---

## Mount

| Failure | Detected by | You see | Automatic recovery | Data kept | Tested by |
|---|---|---|---|---|---|
| **The app freezes** | The watchdog thread sees no heartbeat from the render loop for 8 s | `EmergencyStop` in the log | Stops both axes and cancels any GoTo | | No automated test |
| **A guide pulse's stop does not send** | The stop command fails | Logged | Three attempts 20 ms apart, then `EmergencyStop()`. A pulse that starts and does not stop is a runaway | | No automated test |
| **The app crashes or exits abnormally** | `UnhandledExceptionFilter` and `atexit` | Crash diagnostics name the exception and stack | Both stop the mount | | `tests/crash_diag.cpp` covers the diagnostics, not the stop |
| **No mount at start** | The serial scan finds nothing that answers the NexStar echo | `Mount: NOT FOUND (probed: COM3, COM4)` | None. A pinned `MountPort` that does not answer falls back to the scan | | On the rig |
| **CPWI holds the port** | The port exists but cannot be opened | `Mount: OK (COM4 owned by CPWI)` | None. Go through CPWI's ASCOM driver, or disconnect the mount in CPWI. RELEASE hands the port back | | On the rig |
| **Mount stops answering mid-session** | Three missed position reads in a row, or 20 s with no reply. Tracking reads `UNKNOWN`, never `OFF`, when it cannot be read back | **Mount moves locked** on the bar, `TRK: UNKNOWN`. A SKY RUN stops with "the mount is not answering". When it answers again: "The mount answers again. Moves are still locked" | Stops any move it started and locks moves. Since 219.2 the serial port is reopened 8 s after the loss, then 16 and 32 s later and every minute after that, so a USB adapter that dropped off the bus and came back is found without a reconnect. Moves stay locked until STOP | Recording is not affected | `tests/mount_link.cpp`, `tests/mount_reopen.cpp` (a fake port); not yet provoked on the rig |
| **The planet leaves the field during PLANET LOCK** | The centroid is lost | The lock stage changes. The notification says why | Holds the last rates for 8 s, then stops the lock | Recording is not affected | Under the sky, 2026-11-24 (Saturn at transit) |
| **Cable wrap** | Cumulative azimuth travel past `WrapLimitDeg` | A cord-wrap warning | None. You unwind and press Cables dressed | | No automated test found |

---

## Focuser

| Failure | Detected by | You see | Automatic recovery | Data kept | Tested by |
|---|---|---|---|---|---|
| **A move is refused** | The focuser's own rules (travel rails, an untrusted position) | "Focuser did not move: \<reason\>" | None, by design | | `tests/focuser_safety.cpp` |
| **The focuser's position cannot be trusted at connect** | The saved and reported positions disagree | A question: restore the saved number, or accept the focuser's | Waits for the answer. No motion until then | | `tests/focuser_trust.cpp` |
| **The focuser disappears** | It is no longer open | Focus controls stop working. A SKY RUN stops after 2 minutes | None for a manual session | Recording is not affected | Not provoked yet |

---

## Unattended runs (SKY RUN)

A SKY RUN gives up rather than carry on blind. It stops, and says which, when:
- the mount is not answering;
- the camera has been in fault for 2 minutes and has not recovered;
- a focuser that was there at the start has been gone for 2 minutes.

---

## Remote clients

A dropped dashboard connection never leaves the mount moving, because a remote
jog stops itself after 250 ms. A GoTo, park, SKY RUN or night plan started
remotely carries on after the client is gone. The details are on
[Security and Privacy](Security-and-Privacy#remote-commands).

---

## Not yet described here

Serial-port contention with programs other than CPWI, and Windows going to
sleep mid-session, are not yet characterised. If one bites, the log
(`raduk_log.txt`, and the session log) is the first place to look; see
[Troubleshooting](Troubleshooting#diagnostic-log-locations).

---

**Next:** [Troubleshooting](Troubleshooting) · [Recording and SER Format](Recording-and-SER-Format) · [Mount Control](Mount-Control)
