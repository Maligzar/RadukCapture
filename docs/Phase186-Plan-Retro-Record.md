# Phase 186 plan: retro-record, the last minutes kept in RAM

Planned 2026-12-05 from the best-in-class feature review. Release 3.5.

## Why

A second of steady air, a flash on Jupiter, a satellite crossing the frame: by the time anyone presses RECORD the moment is over. SharpCap's seeing modes keep the best frames as they arrive (its auto mode fills RAM and saves the best 10%), which is selection, not memory. Nothing in the field keeps the moment itself, time-contiguous, with each frame's own timestamp.

## Stages

- **186.0 The ring (written, 3.3.135).** `core/RetroRing.h`: a pool allocated once and sized from a RAM budget (`min(seconds x fps, budget / frame bytes)`), overwritten oldest first; `Commit(now, seconds)` copies the selected frames out under the lock, oldest first, with their timestamps and sequence numbers, so capture never waits on the disk. A frame of another size clears the ring, because two sizes cannot share a SER. `tests/retro_ring.cpp`, including a capture thread pushing while another commits.
- **186.1a WRITTEN 2026-12-05 (3.3.173):** the key is `Ctrl+Shift+K` (chosen in the build, free in ActionRegistry; the owner can move it). Save freezes the ring and the writer reads it in place, so the RAM used never doubles; frames arriving during the save are counted, not kept. Owed for 186.1b: the observation record, phase 135's disk rules, the status-window seconds, the emulator drop audit.
- **186.1b WRITTEN 2026-12-15:** `core/RetroSave.h` writes the frozen window through a sink (the SER writer in the app, a plain file on the bench) and keeps phase 135's rules: the 135.1 floor decides before the save how many of the newest frames fit (the oldest are cut, and the record says how many in `retro_frames_cut`), free space is checked once a second while it writes, a failed write ends it with the file closed whole, and a save that wrote nothing removes its empty file and quality sidecar and writes no record. The record is the recording's, filled by the same code, marked `capture = retro`; its times are the first and last frame's, worked back from the wall clock at the freeze; its settings are those at the save. The SER is then read back through `ser_drop_audit`'s audit and the result logged. The status window has a `RETRO` row (held, asked, RAM, RAM-capped). Scenarios `retro-record` and `retro-low-ram`, reached by `press RETRO SAVE` (a posted key cannot carry Ctrl+Shift), run in CI but do not gate. Bench: `tests/retro_save.cpp`. Not done: a RUNS-history telemetry row for a retro save (it has no run of its own).
- **186.1 Wired.** The capture thread pushes every frame while the ring is on (`rig.ini` `RetroSeconds`, default 0 = off; `RetroRamPercent`, default 25% of free RAM). A key (`Shift+K` is taken; to be chosen with the owner) commits the window to a SER through the existing writer and phase 135's disk rules, named `<target>_retro_<time>`, with an observation record marked `retro`. The status window shows how many seconds the ring holds.
- **186.2 Triggers.** A seeing spike held for N seconds; a satellite entering the frame (117); a simple flash detector on Jupiter's disc (a local brightness jump against a running median). DeTeCt (142) remains the authority on impacts: the trigger only keeps the frames.

## Acceptance

- Bench: `tests/retro_ring.cpp` (186.0).
- Emulator: commit while not recording gives a SER whose timestamps are contiguous with zero drops (`ser_drop_audit`); a low-RAM budget sizes the ring down and says so (186.1). Scenarios `tests/scenarios/retro-record.scn` and `retro-low-ram.scn` (186.1b).
- Bench: `tests/retro_save.cpp` (186.1b): the floor's arithmetic, a partial fit keeping the newest frames, a disk filling and a write failing mid-save, an empty save leaving nothing, the record round trip.
- Sky: one real commit on a night.

## Versioning

186.0 is 3.3.135.
