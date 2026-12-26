# Recording and SER Format

SER v3 is the planetary standard: uncompressed, per-frame UTC timestamps,
RAW8/RAW16 with a declared Bayer pattern. Files written here open directly
in AutoStakkert!, Registax, Siril, and PIPP.

[`src/core/SERWriter.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/SERWriter.h) ·
[`src/core/SERWriter.cpp`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/SERWriter.cpp)

---

## Since v3.0: what protects a recording, and what goes beside it

**Phase 135, recording that survives the disk and the process.**
- A failed write ends the run with an error. The output volume's free space is checked once a second; below the floor (the larger of 256 MB and what is still in memory), nothing more is accepted and every captured frame is still written.
- The SER `FrameCount` (and FITS `NAXIS3`) is patched on disk once a second, so a crash leaves a header that counts its frames. The trailer is still written at close, so a crash loses timestamps, not frames.
- A stalled camera restarts after max(1.5 s, 10 frame intervals) (`WedgeBudget.h`). It used to be at least 10 s.
- A run that records nothing leaves no file, sidecar, record or list entry.
- The capture, writer, analyser and WebSocket threads are named for the debugger.

**Phases 142 to 144, records good enough to submit.**
- The observation record and the FITS header carry:
  - the filter;
  - Jupiter's central meridians at mid-run;
  - whether the clock was checked by NTP;
  - what was on the disc as the run started (`jupiter_disc`, `JUPDISC`).
- Phase 204.3 (record and `telemetry.db` only, any target): `aircraft`, each aircraft that came within 2 deg of where the scope pointed while the run recorded, closest first, with when, about which frame and its time in the field (`core/AircraftRun.h`). The run is tagged `aircraft` in `run_tag`, and `golden_candidate` when one crossed the field. Not yet tried on the rig.
- Each night's capture folder gains `detect_jupiter_<date>.txt` (Jupiter runs for DeTeCt's impact-flash search) and `submission_<date>.txt` (one line per Light run for a measurer or an archive).

**AVI (phase 147).** CAPTURE's Format dropdown offers SER, FITS and AVI. `AVIWriter` sits behind the same `ICaptureWriter` and writes uncompressed 8-bit `Y800`, top-down, one byte a pixel, with the Bayer mosaic left as the camera sent it (debayer in the stacker). The file is OpenDML (AVI 2.0): 1 GiB `RIFF` pieces (`AVI ` then `AVIX`), a super index, an `ix00` standard index per piece and a legacy `idx1` in the first, so old and new readers both open it. Its layout depends only on the frame size, so the crash journal can rebuild exactly the file a clean close would have written. The frame rate in the header is the measured mean of the run (30 fps if it cannot be measured). The frame counts are patched once a second. RAW16 is refused before the run starts, with the reason, and choosing AVI while the camera is at 16 bit warns. PLAY, QUICK STACK, the live stack replay and the SER-only tools do not read AVI. Plan: [147](https://github.com/RadukIRL/RadukCapture/blob/master/docs/Phase147-Plan-AVI-Recording.md).

**TIFF stills (phase 148.1).** The STILL IMAGE (TIFF) section of the camera panel's tab 3 has its own **TAKE TIFF** button, separate from recording and greyed out while any recording runs. It saves the first frame whose exposure midpoint is after the press as a baseline TIFF (little-endian, uncompressed, one strip) at the camera's own depth: 8-bit or 16-bit, never rescaled. **RAW (as sent)** writes the Bayer mosaic as grey; **RGB (debayered)** writes a bilinear debayer as RGB (a mono camera always writes grey). ImageDescription carries the target, camera, exposure, gain, mid-exposure UTC, Bayer pattern and sensor temperature. The file is written as `.part` and renamed, named `<Prefix>_YYYYMMDD_HHMMSS_Still_WxH_Nbit_RAW_0001.tif` in the output folder. The data choice is saved in `rig.ini` as `StillMode`. Plan: [148](https://github.com/RadukIRL/RadukCapture/blob/master/docs/Phase148-Plan-TIFF.md).

## File layout

```
┌──────────────────────────────┐
│ SERHeader — 178 bytes        │  little-endian, fixed size
├──────────────────────────────┤
│ Frame 0   (w × h × bytes/px) │  raw Bayer, uncompressed
│ Frame 1                      │
│ ...                          │
│ Frame N-1                    │
├──────────────────────────────┤
│ Timestamp trailer            │  N × int64, 100 ns ticks since 0001-01-01
└──────────────────────────────┘
```

`FrameCount` in the header is written as `0` at `Open()` and patched by
`fseek` to `FRAME_COUNT_OFFSET` at `Close()` — the count is not known until
the recording ends.

### `SERHeader`

```cpp
#pragma pack(push, 1)
struct SERHeader {
    char     FileID[14];         // "LUCAM-RECORDER"
    int32_t  LuID;               // 0
    int32_t  ColorID;            // SERColorId
    int32_t  LittleEndian;       // 1
    int32_t  ImageWidth;
    int32_t  ImageHeight;
    int32_t  PixelDepthPerPlane; // 8 or 16
    int32_t  FrameCount;         // patched at Close()
    char     Observer[40];       // "Raduk"
    char     Instrument[40];     // "ZWO ASI678MC"
    char     Telescope[40];      // "Celestron 8SE"
    int64_t  DateTime;           // ticks since 0001-01-01
    int64_t  DateTimeUTC;
};
#pragma pack(pop)
static_assert(sizeof(SERHeader) == 178, "SERHeader must be 178 bytes");
```

The `static_assert` is doing real work: `#pragma pack(1)` plus a
`static_assert` on the total is the only thing standing between a correct
file and one that every stacker rejects.

### Colour IDs

| `SERColorId` | Value | Used for |
|--------------|-------|----------|
| `MONO` | 0 | `bayerRGGB = false` |
| `BAYER_RGGB` | 8 | **The default** — ASI678MC native pattern |
| `BAYER_GRBG` | 9 | Defined, not used by this rig |
| `BAYER_GBRG` | 10 | Defined, not used |
| `BAYER_BGGR` | 11 | Defined, not used |
| `RGB` | 100 | Defined, not used |
| `BGR` | 101 | Defined, not used |

---

## Timestamps, and why they are capture-time

This is the detail that makes the files usable for WinJUPOS derotation, and
it was a bug worth understanding.

**The problem.** Frames are timestamped by the capture thread with a QPC
microsecond counter. The writer thread drains them asynchronously and could
lag up to ~10 seconds behind with a full 512-slot backlog. Writing "now"
into the trailer as each frame was drained produced timestamps that bore no
relation to when the photons arrived — useless for derotation, where the
whole point is knowing precisely when each frame was exposed.

**The fix (Phase 59, review C2).** Correlate the QPC clock with wall time
**once**, at `Open()`:

```cpp
m_qpcBaseUs = Timestamp::Now();        // QPC microseconds
m_ftBase    = CurrentFileTimeUTC();    // FILETIME 100ns ticks
```

Then each trailer entry is derived from the frame's own capture stamp:

```cpp
int64_t ts = (timestampUs != 0)
    ? m_ftBase + ((int64_t)timestampUs - (int64_t)m_qpcBaseUs) * 10
    : CurrentFileTimeUTC();   // fallback: no capture stamp available
```

**What the stamp means (P5.1).** Phase 59 made the trailer say when the
frame arrived rather than when the writer got to it, which was the bug. It
did not make it say when the light was collected. A frame integrated over
`exposureMs` has its light spread across that window, and the honest single
number for it is the middle, so the capture thread now stamps
`Timestamp::ExposureMidpointUs(Timestamp::Now(), expMs)` at
[`src/core/CaptureThread.cpp`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/CaptureThread.cpp).

> **It is an estimate and the wiki should not pretend otherwise.** Arrival
> is later than the end of exposure by the sensor readout and the USB
> transfer, and neither is observable from the capture thread. Subtracting
> half the exposure removes the one term that is known and leaves that one
> in, so the result is still biased late: at a 10 ms exposure it takes out
> 5 ms of a bias that may be a few ms larger again, and at 1 ms the
> residual dominates what was removed. The real fix is hardware.
> `ASIGetVideoDataGPS` returns an `ASI_DATE_TIME` taken at the sensor, but
> only on the GPS camera models, and the ASI678MC is not one.

Frame intervals are unaffected while the exposure is steady, because both
stamps move by the same amount; changing the exposure shifts one interval
by half the change and nothing after it. Both properties are asserted in
[`tests/ser_timestamp_midpoint.cpp`](https://github.com/RadukIRL/RadukCapture/blob/master/tests/ser_timestamp_midpoint.cpp).

SharpCap's author has stated that SharpCap's SER timestamp is frame-arrival
with no exposure correction while its FITS path does subtract the exposure.
This was therefore parity rather than a deficit, and the correction is a
bounded move past it.

---

### Epoch conversion

Windows `FILETIME` counts 100 ns ticks since 1601-01-01. SER counts ticks
since 0001-01-01, which is `504911232000000000` ticks earlier:

```cpp
static constexpr int64_t EPOCH_OFFSET = 504911232000000000LL;
```

---

## File naming

`BuildFilePath()` composes:

```
<outputDir>\<prefix>_<frameType>_<W>x<H>_RAW<bits>_<YYYYMMDD>_<HHMMSS>.ser
```

For example `D:\RadukCapture\captures\Jupiter_Light_1280x960_RAW8_20260314_213045.ser`.

`frameType` is one of Light / Dark / Flat / Bias (Phase 44), so a folder of
captures is self-describing without a notes file.

---

## The `_quality.txt` sidecar

Every recording gets one, named by replacing the `.ser` extension:

```
# RadukCapture quality scores - sharpness, one per frame
# Frames: 2151
# Format: one score per line, frame order
42.18
39.77
45.03
...
# Mean: 41.22  Peak: 58.90
```

> **AutoStakkert does not read this file.** The claim that it did stood in
> the source since Phase 11 and is false. AS!4 was tested directly against
> a recording with this sidecar beside it: it ran its own
> `BufferAndAnalyze` and never opened the file. No external-quality import
> path exists anywhere in the binary, and its accepted inputs are
> avi/ser/as3/dat and image formats — there is no `.txt` input at all. A
> single global score could not drive its selection regardless, because AS
> grades quality **per alignment point** and each point stacks a different
> subset of frames.
>
> The file is kept because it is useful *here*: it records how the seeing
> ran across a capture, and it is what a morning-after review reads to
> decide which runs are worth stacking.

**The scores are per-frame as of Phase 76.** Before that they were whatever
the ~2 Hz analyzer last happened to emit, repeated across long runs of
frames — which could not rank anything. The writer thread now scores each
frame itself using the `cropCX`/`cropCY` hint from the producer so the
measurement lands on the planet rather than on background noise. See
[Image Analysis](Image-Analysis#sharpness).

**The header comment is ASCII only, deliberately.** This file is opened in
text editors and spreadsheets that assume the system codepage, and the
UTF-8 em-dash that used to be in the header showed up as mojibake in every
one of them.

---

## Choosing a bit depth

| | 8-bit (RAW8) | 16-bit (RAW16) |
|---|---|---|
| Bytes per pixel | 1 | 2 |
| Full-frame rate | ~47.5 fps | ~24 fps |
| Full-frame throughput | ~750 MB/s | ~1.5 GB/s |
| Use for | **Planets.** Half the data, so disk and USB keep up at high frame rates; stacking hundreds of frames recovers the precision anyway | Long exposures, faint targets, anything to be stretched hard — when a single frame has to carry the detail |

Watch `LOST` in the status bar when you double the data rate.

**A planet set to 16-bit is warned about** (since 2026-12-12). With a planet
profile active and 16-bit chosen, by the profile, the `16b` button or a
restart, the button reads `16b!`, the bar says so once, and it says so again
each time a recording starts (`[FORMAT] recording started in 16-bit` in the
log). Nothing is switched for you: press `8b` if you want it. Moon, star and
DSO profiles are not warned about; the DSO profile is 16-bit by design.

**Not the same as USB bandwidth.** That is a separate 40–100% slider in the
CAMERA panel section controlling how hard the camera pushes the bus, not
how much data each frame holds. Lower it if frames drop.

---

## Output files per session

All in the configured output directory, default `D:\RadukCapture\captures`:

| File | Contents |
|------|----------|
| `*.ser` | Raw Bayer video frames, SER v3 |
| `*_quality.txt` | Per-frame sharpness scores plus mean and peak |
| `*_snap_*.png` | Single-frame PNG snapshots (`S` key, WIC encoder) |
| `session_log.txt` | Session events, temperatures, status |

Session logs also go to `D:\RadukCapture\logs\session_<timestamp>.log`
via [`SessionLog`](Code-Map), and the crash-safe application log is
`raduk_log.txt`.

---

## What is not written

- **No compressed video.** AVI is uncompressed and 8-bit only; there is no MP4 or codec.
- **No TIFF sequence.** TAKE TIFF saves one frame; a run of TIFFs (phase 148.2) and SER to TIFF (148.3) are not built.
- **The recording is raw.** Dark and flat correction is applied to the
  preview only — the SER keeps raw sensor data, because a stacker does this
  better with the full frame set, and raw data stays useful when a master
  turns out to have been wrong. See
  [Image Analysis](Image-Analysis#dark-and-flat-masters).

---

**Next:** [Image Analysis](Image-Analysis) · [Capture Pipeline](Capture-Pipeline) · [Operations Guide](Operations-Guide)
