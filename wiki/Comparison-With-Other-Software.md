# Comparison With Other Software

How RadukCapture stands against the software planetary imagers actually
run. The ranking first, because it is the part worth knowing: for the
high-frame-rate planetary workload this project exists to serve, the order
is **SharpCap, FireCapture, ASICap, RadukCapture**, the same order as in
October, with RadukCapture closer than it was.

| Rank | Product | Dec 5 | Oct 18 | The one-line reason |
|---|---|---:|---:|---|
| 1 | SharpCap | **8.25** | 8.25 | The only product that is broad, maintained, distributed, and measured in the field at once |
| 2 | FireCapture | **7.35** | 7.50 | Level on planetary depth, ahead on reach, and no release since March 2025 |
| 3 | ASICap | **6.05** | 6.05 | The best raw throughput numbers in the evidence, and little else |
| 4 | **RadukCapture** | **5.88** | 5.15 | Output and planetary depth compete; hardware breadth and distribution are still the gap |

N.I.N.A. and Sequence Generator Pro are not in that ranking. Neither is a
planetary competitor, and the exclusion is structural rather than a
judgment about quality: see
[N.I.N.A. and SGPro are not in this race](#nina-and-sgpro-are-not-in-this-race).

> **Why this page exists.**
> [Overview](Overview#why-build-this-when-other-astronomy-and-planetary-imaging-applications-already-exist)
> gives the reasons this application was built rather than bought:
> coherence, directness, ownership. This page does not restate them, it
> puts them under evidentiary pressure. The coherence argument survives.
> The competitive position is improving, and is still fourth.

**Dates.** The comparison was researched on **18 October 2026** and
rescored on **5 December 2026** against RadukCapture 3.3.128 (stage alpha,
tag `v3.3.125-alpha.1`). On 5 December the SharpCap, FireCapture, ZWO, and
N.I.N.A. sites were read directly; in October they could only be reached
through a search index. Read every version number, release date, and price
below as a statement about the date given beside it, and read the
[limitations section](#what-this-comparison-could-not-establish) before
repeating any vendor-sourced fact elsewhere. The full working is in two
reports in the repository:
[`reports/Astronomy capture software comparison.md`](https://github.com/RadukIRL/RadukCapture/blob/master/reports/Astronomy%20capture%20software%20comparison.md)
(October, with a December progress section) and
[`reports/Competitive rescore 2026-12-05.md`](https://github.com/RadukIRL/RadukCapture/blob/master/reports/Competitive%20rescore%202026-12-05.md).

---

## Where things stand

RadukCapture moved from **5.15 to 5.88** in seven weeks and is still
fourth, now **0.17 behind ASICap** where it was 0.90 behind. Most of the
gain is in output fidelity, planetary depth, and engineering posture.

Five of October's seven recommendations were acted on: camera and focuser
interfaces, a generic ASCOM path, mid-exposure SER timestamps, a fuzzed and
authenticated WebSocket server, a FITS writer, and the paths and CMake half
of distribution. The two worth the most points needed no code, and neither
has happened. **The camera's full-rate throughput over USB is still
unmeasured**, because every real run so far was limited by its exposure,
and **there is still no installer and no binary release**.

Three nights under the sky have now happened (2026-11-07, 2026-11-21, and
2026-11-23/24, all Saturn), and the owner reviewed them on 2026-12-05. Six
features were confirmed, auto-exposure worked in part, and seven failed:
see [What the sky has shown](#what-the-sky-has-shown).

> **The strategic finding.** On this weighting, first place is out of
> reach by policy rather than by engineering. With the license kept at
> PolyForm Noncommercial (decided 2026-11-01), the release closed to
> testers, and outside code contributions refused, distribution is capped
> near 3. Even with near-perfect scores everywhere else the ceiling is about
> **7.10**, below FireCapture and SharpCap. Either that policy changes, or
> the project says plainly that it is optimizing for a different goal, the
> best instrument for one rig, and judges itself by a weighting that
> measures that. Both are legitimate; mixing them is not.

---

## N.I.N.A. and SGPro are not in this race

Scoring a product with no video writer on a planetary scale would produce a
number that looks like information and is not. Both exclusions rest on
primary evidence.

**N.I.N.A.** was examined from a full clone of `github.com/isbeorn/nina` at
commit `4742afa` (October 2026). Its `FileTypeEnum` enumerates exactly
**TIFF, FITS, XISF, and RAW**; writers exist only for FITS and XISF; and a
repository-wide grep for `AviWriter`, `.avi`, and `.ser` across 436,507
lines of C# matched only a vendored test-images file
([FileTypeEnum.cs](https://github.com/isbeorn/nina/blob/develop/NINA.Core/Enum/FileTypeEnum.cs)).
`ICamera` carries no frame-rate property, no queue depth, and no ring
buffer; live view is `DownloadLiveView(CancellationToken)` polled from a
WPF view model. The maintainer's own view of ROI, its one
planetary-adjacent feature, is that it is "so uncompelling that I would
rather see the concept removed", though that quotation came from a cached
summary of an issue that now returns 404. On 5 December the stable release
was 3.2 (build 3.2.0.9001), with the 3.3 nightly at 3.3.0.1070.

**SGPro** says it outright. The vendor lists "Video or planetary cameras"
among the notable exceptions to its equipment support and states the
product "is designed primarily for Deep Space Object capture"
([SGPro FAQ](https://www.sequencegeneratorpro.com/faq_category/sgpro-help/)).
A COM-marshalled `ImageArray` per exposure is structurally incapable of
sustained high-rate streaming: an architectural boundary, not a policy a
checkbox could reverse. Its current build was not re-checked in December.

Neither exclusion is a verdict on the product. A deep-sky ranking inverts
this page's order outright: N.I.N.A. first by a wide margin, SGPro second,
SharpCap third, ASIStudio fourth, and FireCapture and RadukCapture not
competing at all. RadukCapture now writes FITS, but has no sequencer, no
filter wheel, and no star focus or guiding; deep sky is
[phase 150](Roadmap-and-Phase-History), planned after release 4.0.

---

## The criteria and their weights

Stated before the results, because a ranking whose weights arrive after its
scores is an argument working backwards. This ranks for the **planetary,
high-frame-rate use case only**. The weights are unchanged since October.

| Criterion | Weight | What it measures |
|---|---:|---|
| Sustained lossless throughput and buffering | 25% | Evidence of real sustained capture with drop accounting; buffer design and sizing; behavior at the ceiling |
| Output fidelity and timing correctness | 20% | SER v3 correctness, per-frame timestamps, raw data preservation, honest frame and drop counts |
| In-session planetary decision support | 15% | Centering and tracking, quality metrics, focus aids, ADC, exposure assistance |
| Hardware breadth | 15% | Cameras, focusers, mounts; ASCOM, Alpaca, and INDI reach |
| Distribution, continuity, and support posture | 15% | Installer and releases, release cadence, license, bus factor, documentation |
| Language and runtime decisions | 10% | Determinism, memory-safety posture, rendering path, cross-platform reach, contribution pool |

> **The 10% on language and runtime is itself a finding.** A higher weight
> would be unearned: the failures in the field are not runtime failures. It
> is not zero either, because rendering path, cross-platform reach,
> memory-safety posture, and contribution pool are all traceable to
> language choice. A controlled benchmark showing GC-attributed frame loss
> on identical hardware should raise it. Nothing justifies that yet.

One rule was added in December so that RadukCapture's own record is scored
the way the competitors' field records are: **work that is only
emulator-tested, or written but untested, does not raise throughput or
hardware.** Half points are used only where a whole point would overstate
the evidence.

### The scores

| Rank | Product | Throughput (25) | Output (20) | Planetary depth (15) | Hardware (15) | Distribution (15) | Language (10) | **Dec 5** | Oct 18 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | **SharpCap** | 8 | 8 | 9 | 9 | 9 | 6 | **8.25** | 8.25 |
| 2 | **FireCapture** | 7 | 8 | 9 | 8 | 5 | 7 | **7.35** | 7.50 |
| 3 | **ASICap** | 9 | 6 | 4 | 3 | 7 | 5 | **6.05** | 6.05 |
| 4 | **RadukCapture** | 6.5 | 8.5 | 8 | 2 | 2 | 7.5 | **5.88** | 5.15 |

RadukCapture's exact figure is 5.875.

**SharpCap** is broad and maintained at once: roughly 14 native camera
families plus ASCOM plus Alpaca, Sensor Analysis and Smart Histogram
computing gain and exposure from measured read noise and sky background,
multi-star FWHM, HFD, and Bahtinov focus aids, and a free tier. Version 4.1
added **Planetary Live Stacking**, live stacking with wavelet sharpening
during capture, which October missed; the depth score of 9 already covered
it. Stable is still 4.1, the 4.2 beta was at build 4.2.15420.0 on
2 December 2026, and Pro is still GBP 14 a year on the live page. A beta
line that has run for over three years with builds still landing reads as a
rolling release rather than stagnation, so distribution holds at 9. Against
that, a dropped-frame support burden large enough to warrant its own
standing guide thread.

**FireCapture** is level on planetary depth and ahead on language. Its
**AutoAlign escalation ladder** (centroid stabilization inside the ROI,
then ROI repositioning, then mount guiding) is the feature most responsible
for its planetary reputation, the frequent confusion being that the base
mode shifts the target within the ROI without moving the mount. It loses on
distribution, and lost a point there in December: the vendor page settles
October's three-way date dispute at **v2.7.15, March 2025**, with nothing
since, 21 months without a release on a line that dates to 2020. Platforms
are confirmed as Windows, macOS, Linux, and Raspberry Pi aarch64.
Commercial use is prohibited.

**ASICap** wins outright on raw throughput and loses everything else: ZWO
hardware only, one EAF per instance, no planet centering found, no
documented timestamping, no public issue tracker, and documentation
practitioners describe as extremely lacking. ZWO ships often: ASIStudio was
at V1.23 on 12 November 2026, up from V1.19 in March, though the changelog
would not render, so whether any of that touched ASICap is unknown.

**RadukCapture**, criterion by criterion:

- **Throughput, 6 to 6.5.** About 84,000 frames recorded on real hardware
  with none lost: 20,374 frames across three Uranus runs on 2026-11-07,
  audited from the SER trailers ([`docs/QUALIFICATION.md`](https://github.com/RadukIRL/RadukCapture/blob/master/docs/QUALIFICATION.md)),
  and 63,891 on the hazy Saturn night of 2026-11-21 (quoted from the phase
  172 plan, not yet re-audited). It earns half a point and no more, because
  **every run was exposure-limited** at roughly a tenth of the camera's USB
  rate, so behavior at the ceiling, which is what this criterion weights,
  is unmeasured. And the one real look at the app under memory pressure, on
  2026-11-23/24, froze on STOP with RAM nearly full; fixed in 3.3.80, not
  yet tested on hardware.
- **Output, 8 to 8.5.** Correct SER v3 with a 178-byte packed header under
  `static_assert`, timestamps taken at capture and now **stamped at the
  midpoint of the exposure**, a FITS cube per run with a per-frame
  `MJD_MID`, a per-frame sharpness sidecar, frame counts patched on close,
  raw sensor data preserved because calibration is preview-only by design,
  and an honest per-run drop ledger. CI writes SER and FITS through the
  app's own writers and reads them back independently, including a crashed
  SER. Not 9: no AVI or TIFF yet, and the timing offset behind the midpoint
  is unmeasured (see [SER timestamps](#ser-timestamps-from-parity-to-a-differentiator-by-construction)).
- **Planetary depth, 7 to 8.** On paper the feature surface is now wider
  than FireCapture's. On the sky, the closed-loop lock works and autofocus
  has failed every time it was recorded, so breadth earns one point and the
  field-proven competitors keep the 9 RadukCapture has not earned.
- **Hardware, 1 to 2.** `ICamera` and `IFocuser` exist and the callers use
  them, and a generic ASCOM mount is reachable by naming its ProgID. What
  has actually run is still one camera, one focuser, and one mount, and no
  second camera backend exists in the tree. Part of the point corrects
  October's own error about the ASCOM path rather than rewarding new
  evidence.
- **Distribution, 1 to 2.** CI on `windows-latest` proves a fresh clone
  builds and passes the bench, the hardcoded `D:/` paths and the CMake 4.2
  floor are gone, every pull request bumps the version, and a tagged
  pre-release exists. No installer, no binary on the release, closed to
  testers, a bus factor of 1.
- **Language, 7 to 7.5.** The WebSocket parser is fuzzed under
  AddressSanitizer and every connection needs a token, which closes the one
  concrete memory-safety exposure October named. Still Windows-only by
  design.

---

## What the sky has shown

The generated [Feature Status](Feature-Status) page still shows **0
features sky-confirmed**. That is a bookkeeping rule: a feature counts only
once the owner marks it through REPORT, and no REPORT has been filed yet.
The owner's own review of the three nights, on 2026-12-05, says more:

| Status | Features |
|---|---|
| **Confirmed under the sky** | SER recording; FITS recording with frame times; NexStar control, GoTo, and tracking kept across stops; the area-flux target finder; PLANET LOCK guiding (1 to 2" on 11-07, 1.5" mean on a hazy 11-21); the app's jog during a lock |
| **Partly** | Auto-exposure: it ran, but held 25 ms at gain 230 where shorter would have given more frames |
| **Failed, fixes written but unproven** | STOP during a recording; PLANET LOCK through the meridian; the lock after ALIGN or a long centering; autofocus; manual focus; the seeing score; the CENTROID acquisition view |
| **Unconfirmed either way** | The AutoStakkert handoff at night; click to recentre, ROI following, surface lock; plate solving and the plate scale check; RUNS and Autorun; the night plan, sky map, and Jupiter planning; Browser mode |

Six confirmed against seven failed is an honest picture for an alpha, and it
says where the next clear night is best spent: autofocus and the meridian
lock, not new features. `docs/sky_sessions.json` and the README still list
only two of the three nights; 2026-11-21 is missing.

---

## Convergent architecture, uneven evidence

Strip away the sequencers and the planetary field is three products plus
this one, converged on one design: a producer/consumer pipeline with a
pre-allocated in-RAM frame pool draining to a disk writer, failing the same
way when the drain cannot keep up. SharpCap's developer says it directly,
that once the buffer fills "the capture rate falls to whatever the SSD can
absorb, and the camera's frames are discarded until a memory slot frees
up". RadukCapture differs only in refusing rather than dropping silently,
and in absorbing roughly 34 seconds of disk stall at 1280x960 RAW8
([Capture Pipeline](Capture-Pipeline)).

The throughput evidence is uneven in a way that matters. **ASICap has the
best field numbers in the corpus**: 185 to 186 fps at 2 ms with zero drops
on an ASI174MM, from a user who had been dropping around 80% of frames in
SharpCap, and 170 fps on an ASI290MM where the same user's FireCapture
topped out between 80 and 145. These are uncontrolled single-user anecdotes
with an acknowledged confound, since a SharpCap moderator diagnosed that
case as a `PreviousFrameNotProcessed` pipeline condition. **No controlled
head-to-head benchmark of any two of these applications exists anywhere in
the gathered evidence.**

**RadukCapture now has real numbers, but not the one that counts.** On the
real ASI678MC over real USB it has recorded about 84,000 frames with none
lost, at 22 to 40 fps and 22 to 31 MB/s. Its emulator figures, 3840x2160 at
293 MB/s with zero drops, are the write path against the real disk, not
the camera. What nobody has measured is the camera at its own USB ceiling,
which is phase 146.2: about 30 minutes indoors with
the exposure capped at 0.1 ms, needing no sky. Since 3.3.133 the app runs it
itself: THROUGHPUT TEST (`Ctrl+Shift+T`, phase 146.4, gated on the bench)
plans the runs from the attached camera and writes each as a
`QUALIFICATION.md` row. Since October the app also
accounts for every frame it does not keep (`DropLedger.h`: SDK drops,
frames skipped by choice, buffer overruns, and unexplained timestamp gaps),
and `--tool ser_drop_audit` does the same from any SER's trailer. That is
still the largest unknown in this project's position, and it sits on the
heaviest-weighted criterion above.

### Why SER, and now FITS

SER is the format the planetary chain consumes, and its lack of structure
is why a capture application writing it is I/O-bound rather than
CPU-bound. **FITS arrived in phase 106** as one cube per run with a
`FRAMES` table of `MJD_MID` and `SHARPNESS`, a SER/FITS selector, and
`[STACK]` to open it in AutoStakkert. It is the output that reaches a
deep-sky or photometric workflow. AVI (phase 147) and TIFF stills (phase
148.1) followed at the owner's request, written and bench-tested in December
2026; October argued FITS should come first, and it did ([Recording and SER Format](Recording-and-SER-Format)).

---

## SER timestamps: from parity to a differentiator, by construction

In October this section was titled "parity with SharpCap, not an advantage
over it", and it was right then. SharpCap's author has acknowledged that
**the SER per-frame timestamp is the frame-arrival time from the camera SDK
with no exposure-midpoint correction**, while FITS output does subtract
exposure time, and that "the SER code hasn't been updated to the better
estimate". RadukCapture did the same until late October.

What changed is P5.1, merged 2026-10-30: `CaptureThread` now stamps **the
midpoint of integration**, arrival time minus half the exposure, before
the frame reaches the writer
([`CaptureThread.cpp`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/CaptureThread.cpp)),
gated by `tests/ser_timestamp_midpoint.cpp` under MSVC. That makes
RadukCapture the only product here known to write exposure midpoints into
SER. FireCapture's behavior is unconfirmed; ASICap's is unknown.

> **"By construction" is the honest qualifier.** The correction assumes a
> frame arrives at the end of its exposure. USB transfer and SDK buffering
> add a latency that is roughly constant and has never been measured, so
> the stamp carries an unknown offset. For WinJUPOS derotation that offset
> does not matter; for occultation or mutual-event timing it is the whole
> question. The claim stays "midpoint by construction" until a GPS-timed
> LED (TIMING CHECK, phase 191, written and gated on the bench) or a known
> event measures it, and no SER stamped this way has been
> opened in WinJUPOS yet.

The history is worth keeping: before phase 59 the trailer recorded
disk-write time and could lag the photons by up to ten seconds with a full
backlog, making a file useless for derotation while looking entirely
valid. Fixing that brought the product level with the market leader;
P5.1 is what moved it ahead.

---

## Feature depth across the planetary field

| | SharpCap | FireCapture | ASICap | RadukCapture |
|---|---|---|---|---|
| Video output | SER, AVI | SER, AVI (16-bit removes AVI) | AVI (8-bit), SER (16-bit) | SER v3; FITS cube per run; AVI (8-bit, Y800) |
| Still output | PNG, TIFF, FITS above a 5 s exposure | FIT, TIF | none found | TIFF, 8 or 16 bit, RAW or RGB (TAKE TIFF, phase 148.1) |
| Per-frame timestamps | SER arrival-time; FITS corrected | Unconfirmed; WinJUPOS filenames built in | **Open question** | Exposure midpoint by construction, in SER and FITS |
| Live stacking | Planetary Live Stacking with wavelets (4.1) | Not evidenced | None found | Live stack of the best preview frames, 16-bit with sub-pixel shifts, wavelet sharpening, and SAVE (phase 183.1, written 3.3.148, untested on a camera) |
| Planet centering / tracking | Not evidenced as a planetary feature | AutoAlign, three modes; AutoGuide off the main camera | No equivalent found | Measured 2x2 pulse-to-pixel solve, closed loop at sky rates; confirmed on the sky |
| Focus aids | Multi-star FWHM, HFD, Bahtinov, Pro auto-scans | Third-party autofocus plugin only | Coarse and fine EAF buttons only | Two-stage autofocus (HFD sweep, then edge metric) with backlash handling; failed on the sky, fixes unproven |
| ADC support | Not evidenced | Tuning aids (named differentiator) | None found | Edlen advisor over the fitted filter band; RGB ALIGN; alignment tool dark until an ADC is fitted |
| Hardware breadth | ~14 native families + ASCOM + Alpaca | ~8 native vendors + ASCOM + INDI | ZWO only (camera, EAF, EFW) | ZWO camera and EAF behind `ICamera`/`IFocuser`; any ASCOM mount by ProgID, or NexStar direct |
| Extensibility | IronPython (Pro-gated; no NumPy/SciPy/AstroPy) | Java `.jar` plugins since v2.5 | None | None; bundled tools callable as `RadukCapture.exe --tool` |
| Platform | Windows, 64-bit only from 2026 | Windows, macOS, Linux x64, aarch64 | Windows, macOS, Linux | Windows only by construction |
| License / cost | Free + GBP 14/yr Pro (confirmed Dec 2026) | Freeware; commercial use prohibited | Free, ZWO hardware only | PolyForm Noncommercial 1.0.0, kept by decision |

Read the focus-aid row as four different things rather than one shared
capability: only SharpCap ships star-focus measurement, and RadukCapture's
is tuned for a planetary disc.

---

## Language and runtime: what the evidence retires

The analytical heart of the comparison, and it has to survive contact with
evidence unflattering to the native-code position. Nothing in December
changed it.

### Garbage collection: a negative result, carried honestly

Across every practitioner thread, bug report, and vendor statement
gathered, **not one attributes an astronomy-capture frame drop to garbage
collection.** The documented causes, every time, are USB link bandwidth (a
USB3 camera on a USB 2.0 port or behind a shared hub, cables beyond the
roughly 5 m recommendation), sustained disk write throughput, buffer depth
set too small, ROI size, and CPU saturation during save.

The steelman for managed adequacy is strong. A capture application need not
process each frame within the inter-frame interval, only drain the queue at
the average rate, and a ring of 64 pre-allocated 2 MB buffers absorbs a
320 ms stall at 200 fps and loses nothing, which is why the standard field
fix for drops is "increase the buffer". Pooled and pinned allocation makes
a managed capture loop allocation-free in steady state, and the data path
is native anyway because the vendor SDK DMAs into a native buffer. SharpCap
is the evidence: a .NET application is the de facto standard capture tool
for much of the hobby, with no GC-attributed defect in its forum.

Where the managed position breaks down is **the tail, not the mean**. A
ring buffer converts a pause into a latency spike rather than a loss, right
up until the pause exceeds the ring depth. Every planetary frame buffer is
a .NET Large Object Heap object by a factor of 25 to 50, and the LOH is
uncompacted by default and collected only during Gen2
([LOH](https://learn.microsoft.com/en-us/dotnet/standard/garbage-collection/large-object-heap)),
so an application clean for the first hour can degrade across a six-hour
night. Microsoft's own low-latency advice is to "minimize the number of new
allocations, in particular allocations onto the large object heap and
pinned objects": exactly what a naive capture loop does.

> **The irreducible point is determinism, not speed.** A C++ ring buffer
> has a provable worst case; a managed one has a worst case that depends on
> the collector, the heap state, the machine, and the runtime version. For
> a hobbyist that is acceptable risk; for occultation timing or lucky
> imaging at the seeing limit it is a real, rarely-exercised limitation.
> That is a values judgment about tolerance for rare catastrophic loss
> dressed as an engineering question, and should be presented as one.

FireCapture's Java position is visible in its own UI: users size the heap
by hand, and a "Force aggressive memory recovery during capture" toggle is
credited with fixing erratic captures. That is the author designing around
the collector rather than the collector solving the problem for free, and
the RAM buffer draws from that heap, so in-RAM capture duration is capped
as a native application's is not. Against that, ZGC reports
sub-millisecond pauses independent of heap size
([JEP 189](https://openjdk.org/jeps/189)).

### Interop cost, retired with arithmetic

A no-op P/Invoke measures **about 46 ns**; an empty JNI call about **22 ns**
on Linux and **65 ns** in a JMH benchmark on Windows. At 200 fps the frame
budget is **5,000,000 ns** and a capture loop makes one to five SDK calls
per frame: **0.001% to 0.005% of the budget**. What matters at the boundary
is whether the frame crosses by pointer or by copy, since a 2 MB per-frame
copy at 200 fps is 400 MB/s of pure memcpy, an implementation choice in any
language rather than a property of one. Thread scheduling is the same
story: `AvSetMmThreadCharacteristics` is an ordinary `avrt.dll` export, so
the MMCSS Pro Audio band is open to managed code too, and the only real
asymmetry is that an application cannot prioritize the GC or JIT. See
[Threading Model](Threading-Model).

### Where language choice genuinely decides

**Rendering.** Microsoft documents that GDI+ alpha blending "is performed
by the CPU, so it does not benefit from hardware acceleration", and a
Microsoft benchmark measured approximately **GDI 120 fps, GDI+ 32 fps, and
Direct2D hardware 415 fps**
([Comparing Direct2D and GDI](https://learn.microsoft.com/en-us/windows/win32/direct2d/comparing-direct2d-and-gdi)).
That figure is Windows 7-era and test-specific, so take it directionally,
but a GDI+ ceiling below 60 fps before any application work is a real
structural fact for a live planetary preview. RadukCapture's D3D11
compute-shader debayer writing a DXGI-shared texture that Direct2D draws
directly is the strongest preview architecture here, and the clearest case
where the API choice bought something measurable
([Rendering and UI](Rendering-and-UI)).

**Cross-platform reach.** Java's payoff is demonstrated rather than
theoretical: FireCapture ships official Windows x64, Linux, and aarch64
builds from a one-person freeware project, down to a Raspberry Pi `.deb`.
N.I.N.A. is the counter-case, since .NET alone does not buy portability if
the UI is WPF, and its Linux/macOS issue is open and labeled `wontfix`.
Pure Win32 plus Direct2D is the most extreme position available, not merely
Windows-only but Win32-only, and porting would mean rewriting the 34,776
lines of `src/gui` (5 December) plus the GPU and net layers. For planetary
that is a coherent trade, the workflow being "laptop beside the telescope",
but it is permanent and should be described as one.

**Memory safety, where this project had a concrete exposure.** The
convergent empirical figure is about 70%: Chromium's review of 912
high/critical bugs since 2015 found roughly 70% were memory-safety
problems, and Microsoft reported the same across twelve years of security
updates, which is why CISA, NSA, FBI, and four partner agencies urged
manufacturers toward memory-safe languages in December 2023. A hobbyist
application is not that threat model, but the posture applies here:
RadukCapture runs a **hand-rolled RFC 6455 WebSocket server on Winsock2,
with hand-rolled SHA-1 and base64 and a masked client-frame parser**, and
that server drives the mount and focuser. In October it accepted commands
with no authentication. Since P5.6 (2026-10-25) the parser lives in
`WsProtocol.h`, is fuzzed under AddressSanitizer (`tests/ws_fuzz.cpp`), and
every connection needs the `WsToken` from `rig.ini`; since phase 154.0a
(2026-11-17) a LAN client admitted without the token may send only stop
commands, and a tokenless handshake from an internet page's `Origin` is
refused. Loopback by default with an explicit opt-in for the LAN
([Telemetry and Dashboard](Telemetry-and-Dashboard)). A managed runtime
would have removed the memory-safety classes; it would not have supplied
the authentication, which is what actually closed the exposure.

**The contribution pool.** N.I.N.A.'s per-plugin `AssemblyLoadContext` is a
managed-runtime affordance whose Win32/C++ equivalents are separate
processes with IPC or manual DLL versioning, and it connects directly to
109 plugins and 78 distinct commit-author addresses across 8,152 commits.
RadukCapture has no plugin architecture and no public API, and its
**PolyForm Noncommercial 1.0.0 license** is not an open-source license
under the OSD's no-discrimination criterion, therefore GPL-incompatible,
unpackageable by Linux distributions, and unavailable to contributors whose
employers run legal review. The owner kept it on 2026-11-01 and, under the
alpha release plan, accepts code from the owner and Claude only. That is a
coherent choice against commercial appropriation; it also means the
contribution pool is closed by design rather than merely small.

> **One claim deliberately absent.** No developer-productivity multiplier
> appears on this page: no methodologically defensible study was found, and
> the figures that circulate here are folklore. The defensible version is
> library-level. C#/.NET ships an async model, JSON, HTTP and WebSocket
> stacks, a test culture, and a package manager in the box; a
> pure-Win32/C++20 project must write each one, and this one hand-emits its
> JSON. Where pure Win32 was weakest is **testability**, and that has
> changed most: in October 13 gated tests linked 5 of 17 production `.cpp`
> files; on 5 December `tests/` held 200 test sources, run by CI on every
> pull request, against 105,978 lines of source in 288 files.

---

## Where RadukCapture genuinely leads

**The emulator is the clearest technical differentiator in the project.**
[`CameraEmulator.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/CameraEmulator.h)
is 2,159 lines rendering synthetic RAW8/RAW16 frames with per-planet discs
sized from the ephemeris, surface rotation, moons, stars, turbulence,
defocus blur, and per-pixel noise, and
[`MountEmulator.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/MountEmulator.h)
implements the real `IMount` and exposes `GetPointingErrorArcsec()`, which
the camera emulator uses to render the planet displaced from center, so the
full `CentroidTracker` loop closes in software. `RADUK_EMU_FAULT` injects
an EAF stall, a camera drop, or a stuck slew, and CI checks the safe answer
to each. Simulator camera drivers exist elsewhere, but a coupled physical
model where the guide loop closes against rendered displacement is not
standard anywhere in this field. See [Emulator and Testing](Emulator-and-Testing).

**Guide calibration is measured rather than assumed, and it works on the
sky.**
[`GuideSolve.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/GuideSolve.h)
pulses east, observes where the centroid went, pulses north, repeats, and
derives a 2x2 matrix from pulse milliseconds to pixels that already
contains the camera's rotation in the focuser, the mirror flip, and the
sign of each axis, refusing the solve when a near-zero determinant shows
parallel responses. This is PHD2's approach, strictly better than
orientation-assuming designs, and PLANET LOCK built on it held Saturn to
1.5" mean on a hazy night. See [Tracking and Guiding](Tracking-and-Guiding).
One to watch: a planetary fork of PHD2
([Eyeke2/phd2.planetary](https://github.com/Eyeke2/phd2.planetary/releases))
does planet and solar disc guiding, writes SER logs, and reports
sharpness. It is not merged into mainline PHD2, but it overlaps this lead
more directly than any capture application does.

**Exposure-midpoint timestamps**, by construction and unique in this field
as far as the evidence goes; see
[SER timestamps](#ser-timestamps-from-parity-to-a-differentiator-by-construction).

**The [ADC advisor](Advisors) is more physically careful than anything
found in a mainstream capture application.** It implements Edlen (1966)
refractivity and evaluates dispersion across the band of the filter
actually fitted rather than a fixed 400/700 nm, with site elevation feeding
the pressure term
([`ADCAssistant.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/ADCAssistant.h)),
and since phase 168 RGB ALIGN shifts the color channels by exactly the
dispersion it computes. FireCapture's ADC tuning aids are the nearest
competitor and a different thing: an alignment aid, not a dispersion
prediction.

**The [AI assistant](AI-Assistant) is local-only**, an Ollama client on
`localhost:11434`. The application as a whole is not offline: since
October it fetches ephemerides, satellite elements, and weather (JPL,
CelesTrak, IMCCE, Open-Meteo), and the browser dashboard calls public APIs.
Airplane mode (phase 151, `Offline=1` in `rig.ini`) stops every internet
fetch and keeps the caches, and REPORT sends a problem bundle to a branch
of this repository, running Claude on it only when `ReportRunsClaude=1`.

### Still behind

What the hardware and distribution scores of 2 are made of, and what keeps
depth below 9. What October listed here and has since been done is in
[What the October recommendations became](#what-the-october-recommendations-became).

- **No full-rate throughput measurement** on the real camera (phase 146.2).
- **One camera brand, one focuser, one mount actually run.** The interfaces
  are real and a second brand is permitted, not demonstrated: QHY
  (phase 159) and Player One (160) are planned, and `EnumerateCameras` asks
  one backend because one exists ([Device Layer](Device-Layer)).
- **The ASCOM refusal list still applies to discovery.** `ASIMount`,
  `ASIFocuser`, `DeviceHub`, `JustAHub`, `OmniSim`, `Simulator`, and
  `ScopeSim` are refused by default
  ([`ASCOMMount.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/ASCOMMount.h)),
  but naming a driver as `AscomProgId` in `rig.ini` bypasses the list, so
  any ASCOM mount, a simulator included, can be used on purpose. No mount
  other than the 8SE has been run that way.
- **No installer and no binary release.** `v3.3.125-alpha.1` is a
  source-only pre-release, closed to testers; the earlier v1.1.2, v2.0, and
  v3.0 releases were withdrawn because they advertised unproven features
  as working.
- **AVI and TIFF stills are bench-tested only** (phases 147, 148.1), no polar alignment (the 8SE is alt-az with no wedge),
  no multi-camera or guide camera (phase 149.4), no filter wheel
  (phase 149.5).
- **No FWHM or Bahtinov star-focus aid**, and the planetary autofocus has
  failed on the sky; star focus waits on phase 150.
- **No plugin architecture or scripting.** A command line exists only for
  the bundled tools.
- **Compiled-in rig assumptions are mostly gone.** Plate scale is now
  derived from the camera's pixel size and `rig.ini`'s focal length
  (phase 149.0, written, untested), with a measured override; it has still
  never been checked against a solved field on the sky. The IMX678's HCG
  gain floor of 182 remains a constant. The focuser's scale is now one
  derived figure, 4.06 um of focal plane a step (`src/core/FocusOptics.h`,
  2026-12-13), until CALIBRATE FOCUS measures this rig's.
- **Windows-only by construction**, deliberately.
- **PolyForm Noncommercial**, kept by decision, with a bus factor of 1.

---

## What would change the ranking

In descending order of weighted points returned per unit of work, as of
5 December.

1. **Run phase 146.2 indoors.** About 30 minutes with the camera capped at
   0.1 ms; no sky. THROUGHPUT TEST (`Ctrl+Shift+T`) now does it from inside
   the app. Throughput 6.5 to 8 is worth **+0.375** and passes
   ASICap. If the camera holds full-sensor RAW8 at the USB ceiling with
   zero drops, 9 is defensible (**+0.625**).
2. **Run a second camera, or an ASCOM mount other than the 8SE**, and add a
   row to `docs/QUALIFICATION.md`. Hardware 2 to 3 or 4, **+0.15 to
   +0.30**. It needs borrowed hardware, not code.
3. **Attach a binary to the alpha release.** Even an unsigned zip moves
   distribution 2 to 3, **+0.15**. The license does not cap this: SharpCap
   is proprietary and scores 9. It limits who can contribute, not who can
   install.
4. **File REPORT confirmations for what already worked**, and add
   2026-11-21 to `docs/sky_sessions.json` and `QUALIFICATION.md`. No score
   moves, but it ends the "0 sky-confirmed" headline every reader sees
   first. A clean autofocus result on the next clear night is what moves
   depth toward 9 (**+0.15**).
5. **Open one midpoint-stamped SER in WinJUPOS**, and measure the timing
   offset. The tools for both now exist on the bench: WinJUPOS-ready
   packaging (phase 192) and TIMING CHECK against a GPS-pulsed LED
   (phase 191, hardware waiting on the owner's choice). Running them turns
   the timestamp lead from "by construction" into a published, quantified
   one.

Items 1 to 3 together take the score to about **6.55 to 6.95**: third
place, clear of ASICap, still 0.4 to 0.8 behind FireCapture. Beyond that
the [strategic finding](#where-things-stand) applies.

---

## What the October recommendations became

October's page listed seven ranking-movers. Evidence levels are quoted from
`docs/PHASE-STATUS.md`, the only file that asserts a phase's status.

| # | October recommendation | What it became | Evidence | Still owes |
|---|---|---|---|---|
| 1 | Measure the real camera over real USB | About 84,000 real-hardware frames with zero loss, all exposure-limited; a drop ledger and `ser_drop_audit` (phase 146.0 and 146.1) | 146.0, 146.1 `WRITTEN` (3.3.3); `docs/QUALIFICATION.md` | **146.2**, the full-rate indoor runs |
| 2 | Camera and focuser interfaces; open the generic ASCOM path | P5.2 `ICamera`/`IFocuser`, load-bearing, no vendor type in the capture hot path; P5.3 `AscomProgId` pins any driver past the refusal list | `GATED (bench) 2026-10-30`, MSVC | A second camera brand running |
| 3 | Installer and releases; remove `D:/` paths and the CMake 4.2 floor | One path root in `Paths.h`; CMake floor 3.21 found by building; old releases withdrawn and `v3.3.125-alpha.1` published 2026-11-29 | P5.4 `PARTIAL`; P5.5 `MEASURED (bench)`; phase 179 A1 to A3 | The installer, and a binary on a release |
| 4 | Relicense to MPL-2.0 or dual-license | The owner kept PolyForm Noncommercial | P5.7 `DECIDED 2026-11-01` | Nothing; closed by choice |
| 5 | Mid-exposure SER timestamps | The stamp is the midpoint of integration | P5.1 `GATED (bench) 2026-10-30` | One SER in WinJUPOS; the transfer offset |
| 6 | Fuzz the WebSocket parser; token on the command path | Fuzzed under AddressSanitizer, token on every connection, tokenless LAN clients limited to stop commands | P5.6 `WIRED (emu)`; 154.0a `GATED (bench)` | One remote stop seen to end a recording |
| 7 | FITS before AVI | A FITS cube per run with per-frame times and sharpness | Phase 106 `MEASURED (bench)` for the write path | A FITS confirmed on the sky (done by the owner's review, not yet through REPORT) |

October also planned the work: `docs/ROADMAP-Next.md` carries these as
**Tier 5, competitive position**, P5.1 to P5.7, and the comparison
re-weighted the rest of the plan, making work on hardware breadth or
distribution worth more than its effort suggested and work deepening the
planetary feature set worth less. Most phases since went into depth anyway.
See [Roadmap and Phase History](Roadmap-and-Phase-History).

**Corrections to October's own evidence.**

- **"No installer, no tags, no releases."** The installer half was right.
  The rest was wrong when written: v1.1.2 (2026-07-11) and v2.0
  (2026-10-12) existed, and v3.0 followed on 2026-11-02, before all three
  were withdrawn under phase 179.
- **"`ASCOMMount` superseded."** It is the mount path tried first on the
  hardware build; see [Documentation drift, named](#documentation-drift-named).
- **"Needs a clear night."** October's December addendum said the camera
  measurement needed a clear night. The phase 146 plan is right that it
  does not.
- **SharpCap's Planetary Live Stacking** was missing from October's feature
  table.
- Building under a stricter toolchain than MSVC found `AIContextBuilder.h`
  using `uint32_t` with no `<cstdint>`, and the emulator stub calling a
  field `IsColor` where the SDK calls it `IsColorCam`.

---

## What this comparison could not establish

Read this before repeating any vendor-sourced fact from this page.

**In October** the research environment's network policy denied direct
access to firecapture.de, sharpcap.co.uk (including its docs and forums),
zwoastro.com, sequencegeneratorpro.com, nighttime-imaging.eu,
cloudynights.com, and archive.org, so almost every vendor-sourced claim
arrived through a search index and quoted strings are second-hand
transcriptions. **On 5 December** sharpcap.co.uk, firecapture.de,
zwoastro.com, and nighttime-imaging.eu loaded directly, and the figures
dated December on this page were read from them. The SharpCap forums and
ZWO's release log still could not be read.

Two exceptions carry the strongest evidence. **The N.I.N.A. figures come
from a full clone** at commit `4742afa`, so the counts, target frameworks,
commit history, and absent SER/AVI writer are directly measured and
reproducible, and **the ZWO SDK findings** came from fetched GitHub
sources. RadukCapture's own figures were measured against the tree on the
date given beside each.

Still open:

1. **ASIStudio's UI toolkit.** No source names one.
2. **SGPro's UI framework, and its current build.** Its prerequisite list
   naming both .NET Framework 3.0-3.5 and 4.7.2 fits WPF and WinForms
   equally, and the build was not re-checked in December.
3. **Whether SharpCap 4.x has moved off .NET Framework 4.8.** The downloads
   extract says 4.1 "now runs on Microsoft .NET 8 (previously .NET 7)" and
   ships self-contained, while the last developer-sourced requirement in
   hand is .NET Framework 4.8 for the 3.3 line. Not reconciled.
4. **What SharpCap's 4.2 betas added since October**, and what ASIStudio
   V1.20 to V1.23 changed in ASICap.
5. **FireCapture's UI toolkit.** Java is certain from four independent
   angles; the toolkit is not evidenced.
6. **ASICap's timestamping and buffering behavior**, entirely undocumented,
   and bearing directly on the ranking above.
7. **RadukCapture's timing offset**, the latency between the end of an
   exposure and the frame's arrival, on which the midpoint claim rests.
   TIMING CHECK (phase 191) can measure it once its LED hardware is built.

Two claims that circulate about FireCapture appear nowhere in this page's
reasoning, being supported by nothing gathered: that its UI is dated, and
that the community harbors abandonment concerns. Its distribution score
rests on release dates alone.

---

## Documentation drift, named

The October comparison measured the tree, and the measurement disagreed
with the project's own prose in six places: [Home](Home) claimed "~34,500
lines across 86 source files" against an actual 44,754 lines across 100
files; "there is no automated test suite" against 13 gated tests; the
emulator documented at 984 lines against 1,316; a bright-star table header
claiming 255 stars against 97; the FITS writer marked shipped when none
existed (one does now, from phase 106); and **`ASCOMMount` labeled
Superseded when it is the mount path tried first**, corrected under P5.3.

> **The last is the most consequential, because it propagated.**
> "Superseded", and the claim that all known CPWI drivers are blacklisted,
> were the wiki's own words at [Device Layer](Device-Layer#backend-status)
> and in the [Code Map](Code-Map) table, not the header's, and the research
> behind this page inherited the error from the wiki rather than from the
> source. The source says the opposite:
> [`src/main.cpp`](https://github.com/RadukIRL/RadukCapture/blob/master/src/main.cpp)
> calls `ASCOMMount::FindCPWIDriver()` before anything else on the hardware
> build and falls back to NexStar direct, and CPWI is the first preferred
> ProgID rather than a blacklisted one. The error is left described here
> rather than deleted, because a page that measured the tree and found the
> prose wrong should record how the wrong prose traveled.

Since then drift has been contained structurally. `docs/PHASE-STATUS.md`
became the only place a phase's status is asserted (2026-10-18), and
[Feature Status](Feature-Status) is generated from it, with a CI check that
fails when the table is stale. Hand-written prose still drifts: on
5 December the Help's Phase History read "The current version is v3.1" at
3.3.128 (corrected in 3.3.151), and the README and `docs/sky_sessions.json`
listed two sky nights where there had been three.

Every prose number and every status label in this project needs checking
against the tree before it is repeated, this page's included.

---

**Next:** [Overview](Overview) · [Capture Pipeline](Capture-Pipeline) · [Feature Status](Feature-Status) · [Roadmap and Phase History](Roadmap-and-Phase-History)
