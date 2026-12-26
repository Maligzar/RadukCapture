# Autofocus

How RadukCapture focuses a planet, with all of the maths, so that anyone can
check it, reproduce it and improve it. Autofocus on a seeing-limited planet
is still an open problem for amateur imaging, and this page is written for
people who want to work on it with us: every formula is stated with its
units, every number says where it came from, and the parts we are not sure
of are listed as open problems.

Code: [`src/core/AutofocusRoutine.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/AutofocusRoutine.h)
(the routine) and the pure headers it calls, all testable without hardware:
[`FocusOptics.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/FocusOptics.h),
[`FocusMetric.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/FocusMetric.h),
[`FocusDirection.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/FocusDirection.h),
[`FocusFineFit.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/FocusFineFit.h),
[`FocusRefine.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/FocusRefine.h),
[`FocusCalibration.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/FocusCalibration.h),
[`FocusTempModel.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/FocusTempModel.h).

**Status, 2026-12-14.** Everything below runs in the emulator and in the
tests. None of the 2026-12-13 or 2026-12-14 changes has run on the sky yet; the checks
that will settle them are on the
[clear-night checklist](https://github.com/RadukIRL/RadukCapture/blob/master/docs/CLEAR-NIGHT-CHECKLIST.md),
and each assumption below names its item.

**How each number is labelled.**

| Label | Meaning |
|---|---|
| **sourced** | from a manufacturer's specification or a textbook |
| **measured** | measured on this rig, with the date |
| **derived** | follows from sourced or measured numbers by the formula shown |
| **estimated** | a judgement or a range from secondary sources; a clear-night item measures it |
| **simulated** | from the Monte Carlo harness or the emulator, not the sky |

---

## Contents

1. [The rig and the conventions](#1-the-rig-and-the-conventions)
2. [One focuser step, in micrometres](#2-one-focuser-step-in-micrometres)
3. [The critical focus zone](#3-the-critical-focus-zone)
4. [The routine at a glance](#4-the-routine-at-a-glance)
5. [The coarse metric: half-flux diameter](#5-the-coarse-metric-half-flux-diameter)
6. [The fine metric: normalised, gated Tenengrad](#6-the-fine-metric-normalised-gated-tenengrad)
7. [One position's score and its standard error](#7-one-positions-score-and-its-standard-error)
8. [Fade and drift during a pass](#8-fade-and-drift-during-a-pass)
9. [The fits](#9-the-fits)
10. [The error, in three parts](#10-the-error-in-three-parts)
11. [Backlash and overshoot](#11-backlash-and-overshoot)
12. [Keeping the result, or going back](#12-keeping-the-result-or-going-back)
13. [CALIBRATE FOCUS: measuring a step](#13-calibrate-focus-measuring-a-step)
14. [Temperature and focus](#14-temperature-and-focus-corefocustempmodelh)
15. [The Monte Carlo harness](#15-the-monte-carlo-harness)
16. [Every assumption, and the night that checks it](#16-every-assumption-and-the-night-that-checks-it)
17. [Open problems](#17-open-problems)
18. [Reproduce it](#18-reproduce-it)
19. [Credits and literature](#19-credits-and-literature)
20. [Running it, and its history](#20-running-it-and-its-history)

---

## 1. The rig and the conventions

| Quantity | Symbol | Value | Label |
|---|---|---|---|
| Telescope | | Celestron NexStar 8SE, Schmidt-Cassegrain, focused by moving the primary mirror | sourced |
| Aperture | D | 203.2 mm | sourced |
| Focal ratio, native | N | 10 | sourced |
| Focal length | F = N·D | 2,032 mm | derived |
| Central obstruction (diameter ratio) | ε | 0.34 (rig.ini `CentralObstruction`) | estimated; item 59 measures it on a defocused star |
| Secondary magnification | m | 5 (an f/2 primary to f/10) | sourced |
| Focuser | | ZWO EAF on the stock focus knob, **direct drive, no reduction** (owner, 2026-12-13) | measured |
| EAF steps per knob turn | | 5,760 | sourced (ZWO; forum measurements read 5,720 to 5,775) |
| Camera | | ZWO ASI678MC, pixel p = 2.0 µm (rig.ini `CameraPixelUm`) | sourced |
| Plate scale | | 206,265 · p / F = 0.203 arcsec per pixel | derived |
| Reference wavelength | λ | 0.55 µm | convention |

Conventions used throughout:

- **x** is the focuser position in EAF steps; **d = x − x_f** is the defocus
  in steps from true focus x_f.
- **"Outward"** means rising step numbers. rig.ini `FocuserFinalDirection`
  says which way every final move ends.
- **"A zone"** is the full critical focus zone in steps (section 3), 66 steps
  on this rig by the mechanical estimate. Distances in results are often
  given in zones, so they carry over to other telescopes.
- **Success** in every test and in the harness means *the focuser ended within
  half a zone of true focus*.

---

## 2. One focuser step, in micrometres

The EAF counts motor steps. What matters optically is how far the focal
plane moves per step. `FocusOptics.h` is the one place this is computed;
the emulator, REFINE, the error budget and this page all read it.

| Link | Formula | Value | Label |
|---|---|---|---|
| 1. Steps per knob turn | | 5,760 | sourced |
| 2. Knob thread pitch (mirror travel per turn) | P | 0.75 to 1.06 mm, 0.90 taken | estimated (owner reports and forum teardowns disagree) |
| 3. Mirror travel per step | P / 5,760 | 0.156 µm | derived |
| 4. Focal-plane travel per unit of mirror travel | G = m² + 1 | 26 | derived (first order, below) |
| 5. **Focal-plane travel per step** | **s = G · P / 5,760** | **4.06 µm (3.39 to 4.78)** | derived |

**Why m² + 1.** In a Cassegrain the secondary forms the final image of the
primary's image. Moving the primary by δ toward the secondary moves the
primary's image by δ as well, and that image is the secondary's object, so
it moves by δ relative to the secondary. Longitudinal magnification is m²,
so the final image moves by m²·δ relative to the secondary; and because the
secondary is fixed to the tube while the primary moved, the total change in
the final image position relative to the tube is (m² + 1)·δ to first order.
For the 8SE, m = 5 and G = 26. The true gain depends slightly on the back
focus in use (a diagonal, a Barlow, the camera's adapter), by a few percent;
CALIBRATE FOCUS measures the product G·P directly (section 13).

**The relative uncertainty** of s is half the range over the nominal:
u_cal = (4.78 − 3.39) / 2 / 4.06 = **±17%** (derived). It is the calibration
part of the error budget (section 10) until a measured figure replaces it.

**The blur one step makes.** Defocus dz at the focal plane spreads a point
into the image of the pupil, a disc (an annulus, with the obstruction) of
diameter

```
b = dz / N                                          (geometric blur diameter)
one step:  b = 4.06 / 10 = 0.406 µm = 0.203 px      (at 2.0 µm pixels)
as an angle: 0.406 µm / 2,032 mm × 206,265 = 0.0412 arcsec a step
```

So 3,000 steps off focus (the sweep's half range) is 12.2 mm of focal-plane defocus
and a blur disc of about 124 arcsec: about three Jupiter diameters.

### The "2,000 steps per mm" figure, retired

Until 2026-12-13 the routine's header and the emulator assumed about
2,000 steps per mm of focus travel, 0.5 µm a step. No derivation was ever
written for it, and with direct drive there is no free factor in the chain
above that could make it true: it is **8.1 times too small** (4.06 / 0.5).
Our verdict: wrong, medium-high confidence, because link 2 is an estimate;
CALIBRATE FOCUS (item 59) has the last word. Consequences fixed the same
day: the emulator's defocus was eight times too weak (it now uses
0.0412 arcsec a step), and the sweep's fine span had been sized when a zone
was believed to be about 500 steps wide (it is now held to 4 to 8 zones,
section 9.5).

---

## 3. The critical focus zone

The tolerance the code works against is the quarter-wave (Rayleigh)
criterion. A longitudinal defocus dz produces a peak-to-valley wavefront
error

```
W_pv = dz / (8 N²)
```

Setting W_pv = λ/4 gives dz = ±2 λ N². The usual astronomical form
rounds the coefficient to ±2.44 λ N², which ties the half-depth to the Airy
disc: at dz = 2.44 λ N², the geometric blur dz/N equals 2.44 λ N, the Airy
disc's diameter. The code uses the full depth

```
CFZ = 4.88 λ N²        (±2.44 λ N² about focus)
    = 4.88 × 0.55 µm × 10² = 268 µm
    = 268 / 4.06 = 66 steps   (56 to 79 over the pitch's range)
```

An outside review (2026-12-13) used 4 λ N², the stricter ±2 λ N² form of the
same criterion (220 µm, 54 steps). Neither is wrong; every log line names
which zone it used and where it came from (`ResolveZone`: calibration, rig.ini
`FocusZoneSteps`, or the mechanical estimate).

At the edge of the zone the geometric blur is 13.4 µm, 6.7 pixels or
1.36 arcsec. On most nights the seeing disc is larger than that, which is
why the measured focus curve (section 6) is usually wider than one zone:
seeing, not diffraction, sets its width.

---

## 4. The routine at a glance

AUTO FOCUS runs one of six things (rig.ini `AutofocusMode` and the panel):

| Mode | When | What it does |
|---|---|---|
| **REFINE** (default) | a planet already near focus | 5 probes at −2, −1, 0, +1, +2 zones (7 with `AutofocusRefineFit=asymmetric`), each approached the final way; a fit; one capped move only if focus is more than half a zone away (section 9.4) |
| **focus from far** | `Shift`+click, a planet far from focus (198.5) | walks on HFD in steps of 4 doubling to 16 zones, turns once, pins the minimum with up to three seven-point passes on the final way (HFD² = h0² + (k(x − x0))², plain and lopsided fits, 1σ within a zone), then REFINE from there (`core/FocusApproach.h`) |
| **sweep** | far from focus, or by choice | a coarse sweep on HFD, then a fine pass on the edge metric (sections 5 to 9) |
| **fine only** | a frame-filling Moon, where there is no disc for HFD | the fine pass alone, round the start, wider |
| **CALIBRATE FOCUS** | `Ctrl`+click, after a focus | measures µm per step, the slack and the repeatability (section 13) |
| **keeper** | between RUNS | a Kalman filter on the drift of focus, micro moves only (section 14) |

```mermaid
flowchart TD
    A[AE settles, then held] --> B{mode}
    B -->|refine| R[probes one zone apart] --> RF[fit] --> RD{"|offset| > half a zone and sigma < 1 zone?"}
    RD -->|yes| RM[one capped move] --> V
    RD -->|no| K[stay]
    B -->|sweep| C["coarse: 11 points over ±3,000 steps, out and back, HFD"]
    C --> J{"sweep judged usable?"}
    J -->|no| F[fail, back to start]
    J -->|yes| G[go to coarse peak, AE gets a turn, held again]
    G --> H["fine: 7 points over 4 to 8 zones, 4 batches each, edge metric"]
    H --> I[repeat check on the centre, detrend]
    I --> FF[asymmetric fit, confidence gates]
    FF --> M[final approach, overshoot past the slack]
    M --> V{"final < 90% of start, or VerifyAlways?"}
    V -->|yes| AB[same-sky A/B: re-measure start, keep the better]
    V -->|no| D[done, error in three parts]
    AB --> D
```

---

## 5. The coarse metric: half-flux diameter

`MeasurePlanetFocus` (`FocusMetric.h`). The target's light inside an aperture
is measured around the centroid TargetFinder found, with the sky subtracted
from an annulus outside it:

```
r_t  = sqrt(cells × cell_px² / π)                      target radius, px
ap   = clamp(max(48, 1.8 r_t + 24), ≤ min(400, 0.45 · min(width, height)))   px
HFD  = diameter of the circle holding half the aperture's flux above the sky
score_coarse = 1000 / HFD                              (larger is better)
```

HFD is the right coarse measure because blur spreads the light (HFD is
smallest at focus), it is a flux-weighted sum (pixel noise averages out),
and it is a ratio (exposure and gain cancel).

**Its curve.** For a disc whose in-focus HFD is h0, the defocused HFD is well
approximated by a hyperbola

```
HFD(d) = sqrt( h0² + (κ · b_px · d)² )
κ = sqrt((1 + ε²) / 2) = 0.747          (half-flux radius of an annulus over its outer radius, ε = 0.34)
b_px = 0.203 px a step                  (section 2)
```

so HFD² is exactly a parabola in d, which is why the coarse cross-check and
CALIBRATE FOCUS fit a parabola through HFD² (section 13). The coarse score
halves where κ·b_px·d = √3·h0: for Jupiter (h0 about 140 to 155 px at
0.203 arcsec a pixel) that is about **1,600 to 1,800 steps** from focus.
HFD is flat near focus on a large disc (it barely moves inside a zone), so it
finds *roughly* where focus is; the fine metric finds it exactly.

**The sweep.** 11 positions over ±3,000 steps (600-step spacing, about 9
zones), each visited outward and again inward, the two averaged (which
cancels a slow fade and measures the slack, section 11). `PeakWindow3` fits a
parabola through the best point and its two neighbours by divided
differences:

```
d1 = (y2 − y1)/(x2 − x1),  d2 = (y3 − y2)/(x3 − x2)
a  = (d2 − d1)/(x3 − x1),  b = d1 − a (x1 + x2)
x̂  = −b / (2a)         refused if a ≥ 0, or x̂ outside [x1, x3], or the best point is at an end ("not bracketed")
```

The vertex of a least-squares parabola through HFD² over all 11 points is
logged beside it as a cross-check.

**Judging the sweep before fitting it** (`JudgeSweep`, phase 167.5). With
o_i and k_i the outward and inward scores at position i:

```
ratio_i = max(o_i, k_i) / min(o_i, k_i);   R = median_i ratio_i
spread  = (max_i m_i − min_i m_i) / max_i m_i,   m_i = (o_i + k_i)/2
unusable if R > 1.5 (the sky changed between the passes)
         or spread < 0.10 (no peak, only noise)
```

On 2026-11-22 a haze fade mid-sweep moved focus 2,681 steps from a start that
was in focus; its two passes disagreed by 3.11× (measured, phase 167.5).

---

## 6. The fine metric: normalised, gated Tenengrad

`MeasureEdgeFocus` (`FocusMetric.h`, phase 145.1). Near focus on a large disc
HFD barely moves, and a frame-filling Moon has no disc. The fine pass scores
edge sharpness instead.

1. **Superpixels.** Each 2×2 Bayer cell becomes one value
   L = R + G1 + G2 + B (or 2·(G1 + G2) with `AutofocusChannel=green`), so the
   score does not depend on the Bayer pattern. RAW16 is read on the 8-bit
   scale.
2. **Noise, measured on the frame.** Immerkær's kernel
   `[1 −2 1; −2 4 −2; 1 −2 1]` (L2 norm 6) responds to noise and hardly to
   smooth structure:
   ```
   σ = median(|K ∗ L|) / 0.6745 / 6
   ```
   A median, because edges occupy a minority of the grid; measured here,
   because the disc's own shot noise is what the gate has to clear.
3. **Smooth, then differentiate.** S = G ∗ L with G the 3×3 binomial
   `[1 2 1; 2 4 2; 1 2 1]/16`; g_x, g_y the Sobel responses of S, computed only
   where every tap is defined.
4. **Gate in the gradient's own units.** Independent noise σ on L becomes
   σ·‖Sobel ∗ G‖₂ in g_x, so the gate is
   ```
   T = k · σ · ‖Sobel ∗ G‖₂,    k = 3
   ```
5. **Normalise.** Over the P grid points of a fixed region:
   ```
   E = Σ_{g² > T²} (g_x² + g_y²)  /  ( P · (μ − 4 b_sky)² )
   ```
   μ the mean superpixel value, b_sky the sky per raw pixel. Dividing by the
   fixed P (not by the count that passed the gate) keeps E falling as blur
   removes edges; dividing by μ² cancels exposure and gain: scale the image
   by c and g², T² and μ² all scale by c².

**What shape E(d) has.** E is not a parabola in d. Blur of width w (seeing
and defocus together, w² ≈ w_s² + (c·b_px·d)² with c of order 1) acts on the
planet's structure differently by scale:

```
a straight edge of contrast H:   Σ g²  ∝  H² / w          (energy ∝ (w²)^-0.5)
a point-like feature of flux F:  Σ |∇I|² = F² / (4π w⁴)  (energy ∝ (w²)^-2)
```

so a planet's E(d) behaves like f + A·(1 + u²)^(−p) with u = d / w_d, a floor
f (the limb and noise never vanish), and an exponent p between about 0.5
and 2 (derived for the two extremes; where a given planet lies between them
is an open problem). The fit in section 9.3 profiles p for this reason.
The curve's half width at half height is of order the seeing disc divided by
0.0412 arcsec a step: about 25 to 75 steps for 1 to 3 arcsec seeing, so
**0.4 to 1.1 zones** (estimated). A zone-scale curve is why the fine span is
now measured in zones.

---

## 7. One position's score and its standard error

**Two rates, not one.** The camera's frame rate and the rate the fine pass
scores at are different things. The camera runs as fast as the exposure
allows: Jupiter on a ROI at about 3.3 ms exposures is **about 215 fps**; a full
frame at 50 ms is 20 fps. The fine pass does not see every frame: the render
loop scores the **newest** frame when its tick comes round, at most every
33 ms (`src/app/AutofocusFeed.h`, `kFastIntervalSec` = 0.033 s). So:

| Camera | Frames scored | Δt between scored frames | 20 frames take |
|---|---|---|---|
| 215 fps ROI, 3.3 ms | every 8th, **26.9 a second** | 8/215 s = 37.2 ms | 0.74 s |
| 20 fps full frame, 50 ms | every frame, **20 a second** | 50 ms | 1.0 s |

Before 2026-12-14 a camera slower than the tick had its newest frame scored
**again** on the next tick: at 20 fps about a third of the "frames" were
exact repeats, counted as fresh readings, which shrank the point's
independent-frames error for nothing. The feed now scores a frame at most once
(by its timestamp; tests/app_feed.cpp).

Seeing changes on 10 ms to 1 s timescales, so consecutive scores share their
seeing either way.

**The point's score** (`ScorePercentile`) is a percentile of all its frame
scores, by linear interpolation over the sorted values v₀ ≤ … ≤ v_{n−1}:

```
k = p (n − 1),  i = ⌊k⌋,  score = v_i + (v_{i+1} − v_i)(k − i),   p = 0.75 (the routine's `finePercentile`)
```

The 75th percentile is the focus as it looks in the steadier moments, which
is what lucky imaging keeps. The median is logged beside it as a diagnostic.

**Why one burst overstates what it knows.** For seeing modelled as an AR(1)
process sampled every Δt with correlation time τ, ρ = exp(−Δt/τ), the
variance of the mean of n samples is about (σ²/n)·(1 + ρ)/(1 − ρ) when
n·Δt ≫ τ, so the effective number of independent frames is

```
n_eff ≈ n (1 − ρ) / (1 + ρ)        and, for Δt ≪ τ,   n_eff ≈ T / (2τ)   with T = n·Δt the time spanned
```

| τ | 215 fps ROI, Δt = 37.2 ms | every frame at 215 fps, Δt = 4.65 ms | 20 fps, Δt = 50 ms |
|---|---|---|---|
| 0.05 s | ρ = 0.475, factor 2.8: 9.6 looks a second | ρ = 0.911, factor 21.5: 10.0 a second | ρ = 0.368, factor 2.2: 9.2 a second |
| 0.5 s | ρ = 0.928, factor 26.9: **1.0** a second | ρ = 0.991, factor 215: **1.0** a second | ρ = 0.905, factor 20: **1.0** a second |
| 2 s | factor 108: 0.25 a second | factor 860: 0.25 a second | factor 80: 0.25 a second |

(factor = (1 + ρ)/(1 − ρ); looks a second = the scoring rate over the factor;
arithmetic.) **The seeing, not the frame rate, sets how much a second of
frames can say**: about 1/(2τ) independent looks a second at any rate fast
enough to sample it. At τ = 0.5 s a 20-frame burst holds about one
independent look at 215 fps on the tick (0.74 s) and one at 20 fps (1.0 s).
Treating them as 20 makes the error bar several times too small. Scoring every
one of 215 frames a second would multiply the frames by eight and the
independent looks by almost nothing; it would average down only the frame's
own noise (photon and read noise, 1 to 5% in the harness), which is not what
limits a point. A 50 ms exposure averages the seeing inside each frame, which
helps only against seeing faster than the frame.

**Batches** (`ScoreBatched`, 2026-12-13). The frames come in B = 4 batches
(rig.ini `AutofocusFineBatches`) with a 0.25 s gap between batches
(`AutofocusFineBatchGapMs`). With s_b the batch-level percentile scores:

```
se_batch = sqrt( Σ_b (s_b − s̄)² / (B − 1) / B )                 (batch means)
se_iid   = 1.4826 · MAD(all frames) / √n                         (as if independent)
se       = max( se_batch, se_iid, 0.005 · score )
```

The batch-means estimator is the standard one for a correlated series
(Schmeiser 1982): batches far enough apart are close to independent, and
their scatter carries the correlation. The floor 0.5% says no reading of a
seeing-limited planet is better than that. With one burst (B = 1) the burst
is cut into 4 consecutive blocks, which catches correlation shorter than a
block and is otherwise a lower bound.

**Does the frame rate change the batches?** The harness (section 15.2) ran
the pass at the app's 215 fps ROI on the tick, at 215 fps scoring every
frame (20 frames a point, and 144 so the time matches), and at 20 fps full
frame with 50 ms exposures: success 96.0, 95.5, 96.3 and 96.2% (600 draws,
seed 20261213; ±0.8% is one binomial standard error). The rate does not
matter at the level the harness can see, so the tick stays at 33 ms. Two
batches lost to four at every spacing and both rates; four batches 0.25 s
or 0.5 s apart were best (96.0 to 96.5%) and 1 s apart no better and 18 s
slower a pass. **Four batches 0.25 s apart stays the default**: a point then
spans 1.5 s at 215 fps and 1.75 s at 20 fps. What decorrelates the points
from each other is mostly the 2.6 s move and settle between them.

**REFINE's point score** (`ScorePoint`, `FocusRefine.h`) is robust in another
way:

```
m = median(frames),  σ_MAD = 1.4826 · median|frames − m|
spikes: frames > m + 5 σ_MAD are dropped
score  = median of the best quarter of the kept frames
se     = σ_MAD(kept) / √n_kept,   weight = 1 / se²
```

`ScorePointBatched` takes the larger of that se and the batch-means se.

---

## 8. Fade and drift during a pass

The fine pass visits points **centre-out with the leading side swapping each
ring** (`FineVisitOrder`: c, c+1, c−1, c−2, c+2, c+3, c−3), each approached
the final way. A steady change then tilts the pair beside the centre by one
visit only: in the tests a 20% fade across a seven-point pass moved the peak
7.5 steps visiting one way across and 2.8 centre-out (simulated).

The centre is read first and last. With r the ratio of the two readings,
t₁ and t_end their times:

```
|ln r| ≤ ln(1/0.9)  : nothing is done (seeing alone does that)
|ln r| ≤ ln 3       : detrend, taking the change as steady (exponential in time):
                      s_i' = s_i · exp( −ln r · (t_i − t₁) / (t_end − t₁) )
otherwise           : the pass is given up (a different picture, not a fade)
```

Thermal drift of focus during a pass (the mirror moves while the points are
measured) is not corrected; the harness includes it (±0.3 steps a second)
and it is one of the two reasons the statistical error bar under-covers
(section 15).

---

## 9. The fits

### 9.1 The old fine fit (still the fallback)

`FitFinePeak`: when five or more points lie within half the top's height,
a parabola through the **logarithm** of the scores (a Gaussian),
ln s = A x² + B x + C, vertex −B/(2A); otherwise `PeakWindow3`. Its error bar
was a bootstrap over the frames (`BootstrapFinePeak`), which treats the
frames as independent. The harness shows that bar covered the true error at
2σ in only 13 to 20% of runs, with or without drift and focuser scatter
(section 15): it is a precision figure, not an accuracy figure.

### 9.2 REFINE's fit: a weighted Huber parabola through 1/score

`FitPeakRobust` (`FocusRefine.h`, phase 198). If E(d) were exactly a
Lorentzian, E = A / (1 + u²), then 1/E is exactly a parabola in d. So:

```
y_i = 1 / s_i,   weight w_i' = w_i · s_i⁴      (var(1/s) = var(s) / s⁴)
fit  y = a u² + b u + c,  u = (x − x₀)/scale,  by weighted least squares
Huber reweighting: r_i = residual_i · sqrt(w_i'),  t_i = |r_i| / (1.4826 · MAD(r)),
                   ρ_i = 1 if t_i ≤ 1.345 else 1.345 / t_i,  iterated to convergence
x̂ = −b / (2a)   (refused if a ≤ 0, x̂ outside the probes, or no trusted point on one side)
σ²(x̂) = s² · [ (∂x̂/∂a)² C_aa + 2 (∂x̂/∂a)(∂x̂/∂b) C_ab + (∂x̂/∂b)² C_bb ]
         ∂x̂/∂a = b/(2a²),  ∂x̂/∂b = −1/(2a),  C = (MᵀWM)⁻¹,  s² = max(1, χ²/(n − 3))
```

On symmetric curves with no floor this is the best fit we have. But a floor
f > 0 makes 1/E level off at 1/f instead of rising as a parabola, and a
lopsided curve has no symmetric representation; the harness measured both
pulling the vertex toward the wide side (section 15).

### 9.3 The new fine fit: an asymmetric curve with a floor and a profiled shape

`FitAsymLorentz` (`FocusFineFit.h`, 2026-12-13):

```
s(x) = f + A · (1 + u²)^(−p),     u = (x − x₀) / w_L  for x < x₀,   (x − x₀) / w_R  for x ≥ x₀
parameters: x₀, w_L, w_R, p (nonlinear);  f ≥ 0, A > 0 (linear)
χ²(x₀, w_L, w_R, p) = Σ_i w_i ( y_i − f − A g_i )²,   w_i = 1 / se_i²,   g_i = (1 + u_i²)^(−p)
```

For fixed nonlinear parameters, f and A follow from the 2×2 weighted normal
equations

```
| Σw    Σwg  | |f|   | Σwy  |
| Σwg   Σwg² | |A| = | Σwgy |        (f < 0 → f = 0, A = Σwgy / Σwg²)
```

The search: x₀ on a 1-step grid across the points (thinned to at most 400 positions); for each x₀, w_L and w_R on
a 14-level logarithmic grid from 0.3 × the smaller spacing to 8 × the larger,
then three rounds of golden-section search on each side's log width; p tried
at 0.5, 1 and 2. That gives the **profile**

```
χ²_p(x₀) = min over w_L, w_R, p of χ²(x₀, w_L, w_R, p)
x̂ = argmin χ²_p
interval: { x₀ : χ²_p(x₀) ≤ χ²_min + s² },   s² = max(1, χ²_min / (n − 6))
σ_profile = half the interval's width
refused if the interval reaches the first or last point (not bracketed)
```

Δχ² = 1 on a profile is the 68% interval for one parameter (Wilks 1938);
scaling by the reduced χ² when it exceeds 1 widens the bar when the model
fits worse than the points' own errors say. Profiling, rather than reading
the curvature at the minimum, carries the uncertainty of the widths and the
shape into the bar: an asymmetric curve's centre of mass is not its peak, and
a fit that fixes the shape cannot see how much the peak depends on it.

#### What the bar covers (2026-12-14)

The bar the app reports is a **68% bar** (one standard deviation), with a
**95% bar** beside it, for the fit's peak against true focus at the middle of
the pass:

```
σ_68 = sqrt( (σ_profile / 2)² + (spacing / 10)² )        (FineBar68)
σ_95 = 2.2 · σ_68                                          (kFineBar95)
```

**Why not σ_profile itself.** In theory σ_profile is a 68% bar. Against known
truth in the harness (1,500 draws, seed 20261213) it held the true error in
**62% of runs at 1σ and 84% at 2σ**, and the failure was uneven: in the
quarter of runs with the narrowest bars it covered **37%** at 1σ, in the widest
quarter 84%. That is the signature of two things the profile cannot see:

1. **Its scale is a guess from one or two degrees of freedom.** Seven points
   and six fitted parameters (x₀, w_L, w_R, p, f, A) leave n − 6 = 1. The
   reduced χ² was typically about 12 (s ≈ 3.5): the points scatter about the
   curve far more than their batch errors say, and a χ² with one degree of
   freedom is a noisy estimate of that. So s² inflates some bars a lot and
   others hardly at all, and the bar's size says less about the real error
   than it should.
2. **An error that does not shrink with it.** The probes' own landing scatter
   (the mirror stops a few steps from where it was sent), focus drift during
   the 33 s pass, and a curve between the three shapes tried all move the
   peak by a few steps however tight the fit looks.

A floor in quadrature models the second; scaling the profile models the
first. The two constants were fitted on that seed so that each quarter of the
profile's range covers about 68% (they came out 0.58 and 0.088 of a spacing;
0.56 and 0.092 on seed 7; rounded to a half and a tenth), and the 95%
multiple read off the same runs.

| Harness run | σ_profile at 1σ / 2σ (before) | σ_68 / σ_95 (after) |
|---|---|---|
| seed 20261213, 1,500 draws (fitted here) | 61.9 / 83.9% | 69.0 / 94.9% |
| seed 7, 1,500 draws (fitted too) | 60.5 / 83.8% | 68.7 / 94.7% |
| seed 99, 600 draws (held out) | 59.9 / 83.6% | 70.2 / 94.7% |
| seed 20261213 on the Windows build, 600 draws (held out: different draws) | 57.9 / 82.6% | 65.8 / 94.5% |
| 20 fps full frame, 50 ms, 600 draws (check) | 61.8 / 84.5% | 69.7 / 95.5% |
| drift and landing scatter off, 600 draws (check) | 72.3 / 93.0% | 84.3 / 98.5% |

Simulated. The last row says the floor stands mostly for the landing scatter
and the drift: on a focuser that returns to a step better than the harness
assumes (0 to 10 steps, 1σ) and a steady temperature, the bar is
conservative. Both constants rest on the harness's sky (section 15.1); the
nights in section 16 check them (item 58, five runs at one focus).

The **confidence gate** (9.4) still reads σ_profile, so no position moved
with this change; only what the bar says about it did. The log gives all of
it:

```
[AF] Fine fit: 169017 +/- 18 steps (68%; +/- 40 at 95%), asymmetric Lorentzian (7 points; widths 615 below,
     479 above, shape exponent 2.0, floor 3.396; profile half-width 30, reduced chi-square 2.2)
```

(from tests/autofocus_saturn, emulator.)

### 9.4 When the new fit is believed

`FitFineConfident`: the asymmetric fit is **confident** only when

```
σ_profile ≤ 0.5 · spacing     and     |x̂ − x_best| ≤ 1.5 · spacing
```

(spacing the larger of the two gaps beside the best point). Otherwise the
old fit gives the position and the log says `LOWER CONFIDENCE` with the larger
of its bootstrap bar and the asymmetric fit's σ_68 (and 2.2 times that as the
95% bar); with no fit at all, the best point, with σ = spacing / √12. Nearly
every harness run is confident, so the coverage above is the confident fit's. The old shape-only test (a three-point
parabola that merely opens downward, `a < −1e−12`) no longer decides anything
on its own.

REFINE uses `DecideMove`: no move when σ > one zone, no move when the offset
is inside half a zone, else one move capped at max(half a zone, 100 steps).
With `AutofocusRefineFit=asymmetric` REFINE takes 7 probes instead of 5 and
uses the fit of 9.3 converted to the same decision.

### 9.5 The fine span

```
span_coarse = width of the coarse curve within 10% of its peak,
              at least 2 backlashes and 120 steps, at most 2 coarse spacings
span = clamp(span_coarse, 4 zones, 8 zones)        (CapFineSpanToZone)
7 points across it:  spacing = span / 6 = 0.67 to 1.33 zones
```

The cap exists because the coarse curve's width is set by HFD's broad bottom
(about ±1,700 steps), not by the edge metric's zone-scale peak; an uncapped
span put most fine points on the flat tails.

---

### 9.6 No peak: the walk, and tonight's baseline (198.6)

On 2026-12-20 at 01:37 REFINE on Jupiter, sized by the mechanical 66-step
zone, probed 161,595 to 161,859 and scored 0.349, 0.336, 0.314, 0.321,
0.300. The parabola through 1/score had no minimum inside the probes, so
the fit refused and REFINE stood still. Focus was 5,110 steps in; the
owner went there by hand two minutes later. The 00:19 Jupiter REFINE and
Saturn's at 22:09 ended the same way.

**Reading a slope** (`FocusRefine.h` `ReadSlope`). A weighted straight line
through the kept probes, its error inflated by any scatter beyond the
points' own noise. A direction is read only when all of these hold: at
least four kept points; the line at least 3 of its errors from flat;
Spearman's rank correlation of score with position at least 0.7; the best
probe at the end the line rises toward; and that end at least one combined
error above its neighbour. The last rule is what keeps a set whose low
probes share one mirror position (slack bigger than the take-up: equal
scores, then a fall) from being read as a slope. With an assumed 0.004
error a probe, the night's five read t = 4.7, rho = -0.90, the end 2.3
errors up; at three times that error they no longer qualify.

**Tonight's baseline** (`FocusExpect.h`). The temperature model's own
points (`PointsFromHistory`, 174.11's sources and sigmas): the newest one
for the target, filter and train since noon. A sweep is believed to 15
steps, a touch-up to 30, a hunt to 400, a hold to the 132-step hold
tolerance; a keeper move and a refused REFINE with no hand move give
nothing. It is moved by slope x dT when the model is confident and widened
by 50 steps per degree when it is not, and by 20 steps an hour. A start is
**far** from it past 4 zones and past twice its sigma.

**The walk** (`AutofocusRoutine.h` `RunWalk`). From the best end (or, with
no slope and a far baseline, from the probe nearest it, jumping first to
the baseline and then stepping by its sigma) it steps one way, every point
reached the final way after the take-up, doubling the step while the score
rises, to at most 16 zones; at most 12 points, at most `AutofocusWalkSteps`
from the start (or the gap to a far baseline plus three sigmas, if more),
inside the focuser's bounds. A point whose light fell below half the last
one's ends it (cloud). The first point that scores no better brackets the
peak; up to three fine passes of five probes centred on the best point
narrow it (the 1/score parabola is exact for this curve at any spacing),
halving the spacing to a zone. The result is checked against the start's
score, as REFINE's own correction is, and undone if worse. Without a slope,
only a point the walk itself measured, beating where it began by three
combined errors, may earn a move: a walk tests many points, and one of
them beats a two-error bar by the seeing alone. The keeper's micro-REFINE
never walks.

Simulated (`tests/focus_refine_routine.cpp` sections 8 and 9): tonight's
geometry with a curve whose wing still slopes 5,000 steps out ends within a
few steps of focus; with the narrow edge curve over a flat floor and no
baseline it refuses as before; with the owner's fix as the baseline it
ends within a zone; a wrong baseline is not followed. What is not known:
whether the real curve on this train is wide enough for the probes to see
a slope from thousands of steps out (the night's probes did), and whether
the score is sensitive enough at the focus exposure (clear-night item 161).

## 10. The error, in three parts

A focus result has three different kinds of error, and adding them into one
number that looks like accuracy would hide which one dominates. Each result
logs them separately (`FocusUncertainty`, `AFResult::uncertainty`):

```
[AF] Error, in three parts: statistical +/-18 steps (68%; +/-40 at 95%); mechanical not measured
     (rig.ini FocuserRepeatSteps); calibration 4.06 um a step +/-17% (mechanical estimate)
```

| Part | Symbol | What it is | Where it comes from |
|---|---|---|---|
| Statistical | σ_stat | how well the points pin the peak, against true focus mid-pass | σ_68 from the profile interval and its floor (9.3), with the 95% bar beside it; else the fallback's bar |
| Mechanical | σ_mech | how well the focuser returns to a step, mirror included | rig.ini `FocuserRepeatSteps` (−1: not measured); item 58 says how to measure it |
| Calibration | u_cal | the relative uncertainty of µm per step | ±17% for the mechanical estimate; replaced when CALIBRATE FOCUS supplies a figure |

The first two are both in steps and independent, so where a single position
error is wanted it is σ_steps = sqrt(σ_stat² + σ_mech²). The third scales the
conversion to micrometres and to zones: δz = σ_steps · s, with s known to
±u_cal.

**Measuring σ_mech without new code.** Run autofocus n times without touching
anything on a steady night. With x̂_j the results and σ_j their statistical
bars:

```
σ_mech² ≈ var_j(x̂_j) − mean_j(σ_j²)
```

Since 2026-12-14 σ_j is the 68% bar, whose floor already stands partly for
the probes' landing scatter, so this gives the repeatability beyond what the
bar carries: a lower bound on σ_mech.

---

## 11. Backlash and overshoot

The EAF turns the knob, the knob slides the primary, and reversing takes up
the knob's slack before the mirror moves. With slack B steps, an outward move
leaves the mirror B/2 behind the count and an inward move B/2 ahead:

```
outward curve peaks at  x_f + B/2
inward  curve peaks at  x_f − B/2
B_measured = x̂_out − x̂_in            (logged every sweep)
```

So the average of the two is about x_f, which is the wrong step for a final
approach made outward, by B/2. Every move that matters therefore ends
travelling the final way, after going past the target by the overshoot O:

```
target t, final direction +:   move to t − O, then to t
O = FocuserOvershootSteps, default max(1,500, 3 · FocuserBacklashSteps)
requirement: O > B (the slack must be taken up before the last leg)
```

On 2026-12-06 a hand count on Jupiter put the slack near **10,000 steps**
(about 1.7 knob turns); a sweep on 2026-12-05 measured 3,891 (both measured,
disagreeing, item 78). If B really is near 10,000, the default 1,500-step
overshoot does not take it up, and every "one-sided" move ends somewhere in
the slack. This is the largest open mechanical question (section 17).

CALIBRATE FOCUS measures B from a reversal on the slope of the edge score
(`SlackFromProbes`): the reversal travel at which the score first leaves its
base by more than a threshold τ and stays out, less half a probe step, less
τ divided by the score's slope per step.

**Near the end of travel (2026-12-16, debt M5).** With an inward finish, a
move near the top of the travel used to ask the EAF for a first leg a
backlash past the target, beyond its last step, which the firmware refuses.
The first leg now stops at the last step (`OneSidedApproach::ViaFor` and
`ApproachSequencer::Begin` take the EAF's `MaxStep`), and a move to the last
step itself is one leg. STOP is counted before it takes the command lock, so
a move being replaced gives way to it at once. Gated by
`tests/af_direction_fit.cpp`; clear-night item 118.

---

## 12. Keeping the result, or going back

After the final move the score there, f, is compared with the score at the
start, s₀, measured before the sweep. The two are a minute or more apart.

```
regressed  if  f < 0.90 · s₀
```

A regression, or every time with rig.ini `AutofocusVerifyAlways=1`, triggers the
**same-sky A/B**: the focuser goes back to the start (the final way), scores it
again as s₀', and compares the two under one sky (`KeepAfterAB`):

```
s₀' > 1.10 · f                     → the start wins (coarse scores, 1000/HFD)
otherwise, with edge scores:  keep if e_result ≥ 0.95 · e_start
otherwise:                    keep if f ≥ 0.95 · s₀'
```

Separately, a sweep is called **spoiled by a fade** (`SweepSpoiledByFade`) when
the start, read again, is under half its first reading (s₀' < 0.5 · s₀), neither
pass has a peak at least 15% above both its ends, and the two passes disagree;
then nothing from it is trusted.

The threshold is 0.90, not 50% (an older version of this page said 50%; that
was v1.2.0). A same-moment A/B costs two moves and two readings, which is why
it is off by default; the harness and item 58 will say whether it is worth it.

---

## 13. CALIBRATE FOCUS: measuring a step

`Ctrl`+click AUTO FOCUS after a focus (`AutofocusRoutine::StartCalibration`,
`FocusCalibration.h`). It measures three things on the sky.

**µm per step, from both wings of the HFD curve.** Far from focus the image of
a point is the pupil: an annulus of outer diameter D_b = dz / N and inner
diameter ε·D_b. Half of an annulus's light lies inside radius
R·sqrt((1 + ε²)/2), so its half-flux diameter is κ·D_b with κ = 0.747. A
planet's disc convolved with it approaches the same slope once the blur
outgrows the disc. Wing points are those with HFD ≥ 1.5 × the smallest. Then

```
HFD² = A (x − c)² + C        least squares over both wings (C free: the core is flatter than a hyperbola)
dHFD/dstep = √A              px a step
s = (√A / κ) · p · N         µm a step   (p = pixel size, µm)
```

Each wing's straight-line slope is also fitted; if they differ by more than
40% the run is refused (something other than focus moved). On simulated
discs the HFD² parabola read 3 to 4% low, a straight line 8 to 12% low.

**What to expect.** At s = 4.06 µm, √A = 0.747 × 4.06 / (10 × 2.0) =
**0.152 px a step** (derived). A result outside 0.127 to 0.179 px a step
(s outside 3.39 to 4.78 µm) says the pitch or the 26× gain is wrong.

**The zone in steps** follows: `critical_zone_steps` = 268 µm / s, and from then
on `ResolveZone` uses it ahead of the mechanical estimate.

**The slack** (section 11) and **repeatability** (five approaches to one step,
the edge score's scatter as a percentage of its median) complete the block
appended to `focus_calibration.ini`.

---

## 14. Temperature and focus (`core/FocusTempModel.h`)

Every sweep, and where you settled the focuser by hand afterwards, is a point: the focuser's temperature and the settled position. The model fits how many steps focus walks per degree, per target and filter, and the in-run keeper (`core/FocusRefine.h`) uses that slope only when the fit is confident.

**Kinds of evidence** (2026-12-19). The rig model found this fit calling Saturn −827 and Jupiter −3 steps per °C, both confident. Saturn's points were where the owner's hand hunts ended (11,065, 10,998, 16,300 steps from the run's result), believed as if they were autofocus results; Jupiter's were 14 keeper looks on 2026-12-17 that leave focus where it is, read as measured focus at each temperature. Every kind is real data, trusted in its own way: an autofocus result is a measurement, a small hand touch-up a slightly noisier one, a hunt's end a position the owner accepted at a quarter turn of uncertainty, and a hold says only that focus stayed close enough while the temperature moved. On the rig's history to 2026-12-18 no result stood unaided, so nothing is trusted and the keeper stays image-led; the 2026-12-17 holds put Jupiter's walk under about 66 steps per °C. The temperature is always the EAF's probe: the computer, the EAF and the camera are the rig's only real sensors.

The fit is **within a night**. On an SCT the absolute focuser count moves between nights (the mirror knob, the diagonal, a new adapter), so only two sweeps of the same night, at least 1 C apart, make a slope; each night keeps its own offset. Pooling nights is what made it ask for 2,947 steps per degree on 2026-12-12. It needs 6 points, 2 nights that each changed temperature, and 2 C inside one night before the keeper may use it. Emulator sweeps are left out. `RadukCapture.exe --tool focus_replay <logs>\focus_history.jsonl --temp` prints the fit for every target.

### 14.1 The fit, in symbols

```
each point tagged by source, with a sigma (steps):
  autofocus result 15, hand touch-up ≤ 200 steps 30, hand hunt 400,
  keeper/REFINE hold: no slope, only a bound; keeper move: never used
pairs (i, j) within one night and one train with |T_j − T_i| ≥ 1 °C (the EAF reads whole degrees)
slope k = weighted median of (x_j − x_i) / (T_j − T_i),
          weight ΔT² / (σ_i² + σ_j²)                     (weighted Theil-Sen)
segment offset c_s = weighted median over the segment of (x − k T), weight 1/σ²
scatter = 1.4826 · median |x − (c_s + k T)|
SE(k) = max(1, 1.4826 · median |r_i|/σ_i) / √Σ (T_i − T̄_s)²/σ_i²
holds: one keeper sequence at one position (± 132 steps) over ΔT:
       |k| ≤ (132 + position range) / ΔT
confident when ≥ 6 measured points, ≥ 2 nights with a pair, ≥ 2 °C inside one night,
          |k| ≤ 200 steps/°C, |k| ≥ 2 SE, |k| ≤ the holds' bound + 2 SE,
          and every other target on the filter within 3 combined SE
a refocus is suggested when |k · ΔT| since the last focus exceeds one zone
```

**What to expect** (derived, order of magnitude only). A tube of thermal
expansion α and primary-to-secondary spacing L changes that spacing by
α·L·ΔT, and the focal plane moves by about G = 26 times that. For aluminium
(α ≈ 23 × 10⁻⁶ /K) and L of order 0.3 m (estimated, not measured on this
tube), that is about 0.18 mm or **40 to 50 steps per °C**, under one zone
per degree. Glass mirrors, the baffle tube and the time the tube takes to
follow the air all change it, which is why the code fits the slope and never
assumes it. The 2,947 steps per degree of 2026-12-12 was 60 times that, which
is how the pooled-night fault was recognised.

### The Focus and temperature window (`Shift+T`)

`gui/TemperatureWindow.h` draws what `core/FocusEnv.h` keeps. One time axis, a point every 10 s for 12 hours, in three lanes: focus position with each autofocus run (AF) and keeper move (K) marked; temperatures (the focuser in the signal colour, the area's air, its dew point dashed, the camera sensor dim, and any plugged-in temperature dotted); humidity and cloud, 0 to 100. On the right, the model's points for the target and filter in use, each night shifted onto the latest night's offset so they share one line, with that line (solid once the model is trusted), the latest night's points filled, and a cross where focus is now when tonight has a line. The caption is the model's own words: its slope, or why it has none.

The header is the part to read from across the room, and the text grows with the window (drag it larger, or `F11` for full screen); a header too long for one line wraps between items: the focuser's and the air's temperature, tube minus air, the dew point and how far below the air it is, humidity and cloud (amber when the weather's dew risk is elevated), the focuser's trend over the last hour, and since the last autofocus how far the temperature has moved and how many steps the model puts on that.

Why these and not others:

- **Humidity and cloud are context.** Dew on the corrector and thin cloud both soften the image and can pass for focus drift; the lanes let you tell them apart. Nothing fits focus to them.
- **The sensor is not the mirror.** The EAF reads the air at the back of the tube in whole degrees, and the mirror follows some time later. The probe sits in the focuser's own housing, so it can read a few degrees warm of the tube from the EAF's electronics and anything warm nearby (unverified on this rig); read tube minus air as a change over the night more than as an absolute figure. Tube minus air and the trend say how far the tube still has to go: a focus set while the tube is still well above the air will walk. Both are written with every sweep (`tube_minus_air_c`, `focuser_rate_c_per_h`), so the history can later test whether a lagged temperature fits better.
- **The trend is coarse.** Whole-degree readings over an hour's window read about 1.5 times the true rate when one step falls inside it. It says cooling fast, steady or warming; the chart shows the steps.
- **The camera is not a thermometer.** The ASI678MC's sensor heats itself (15.8 C against the focuser's 10 C on 2026-12-12), so it is drawn dim and kept out of the model.

Which temperatures there are, and their `telemetry.db` names: the EAF's (`focuser`), the camera sensor's (`camera`), the area's air and dew point from RadukCapture's own weather or Leoben (`area_air`, `area_dew_point`, source the weather source). The NexStar hand control reports no temperature. The EAF Pro's battery temperature is the battery charging, not the air. The Celestron Smart DewHeater Controller is the next one: once it can be read (over the mount's AUX bus, or an ASCOM driver), its air sensor and heater readings become more sensor names (`dew_controller_air` and so on) and up to two more lines on the chart, with nothing else changing.

### Every run, and whether to trust it (`core/AfRun.h`, 174.6)

Each sweep line in `focus_history.jsonl` carries `run_kind`, `duration_s`, `settings` (step, points, range, frames per point, settle, backlash, overshoot, approach direction, the EAF driver's own backlash, which the app sets to 0 so the two are never stacked) and `fit`, the app's fit of the run's curve:

- **The curve** is the coarse pass's HFD at each position (the mean of the out and back visits, with half their difference as the error bar), or the fine pass's edge score for a fine-only run.
- **The fit** is a hyperbola, HFD = sqrt(a·d² + HFD_min²), through the HFD (a parabola through the edge score), with its minimum, R², and the left and right trend lines (the sample nearest the minimum left out) and where they cross.
- **Outliers**: up to three samples, and never more than a fifth of them, are set aside when that gives a fit with every kept sample within a tenth of the curve's depth and every set-aside sample beyond it. Trying each set, not one sample at a time, is what keeps two bad samples at the end of a run from hiding each other.
- **Poor** means R² under 0.8, the minimum outside the samples or with fewer than two on a side, the sky changed during the run, or the out and back visits disagree by more than a quarter (the median). A failed or poor run teaches the temperature model nothing unless you then moved the focuser by hand, which is a point in its own right. The 0.8 is chosen on recorded and synthetic sweeps; checklist item 102 tests it on the 8SE.

The Focus and temperature window's **AUTOFOCUS RUN** panel draws the run on view with all of that, for this rig and imaging train. `Left` and `Right` (or `PageUp` and `PageDown`, `Home`, `End`, the panel's arrows, or a click on an AF marker in the FOCUS lane) step through the runs; the run's marker and its point on the focus against temperature chart are ringed.

**On the main view** (174.7): `core/FocusHud.h` builds four lines from the window's own history, model and newest run (focus and trend; the last run's age, best position, R² and verdict; the temperature change since it and the model's steps; focuser and air temperature with tube minus air, in the unit chosen in Settings (`core/TempText.h`, °F unless `TempUnit=C`)), and `PreviewRenderer::DrawFocusHud` draws them at the top left, right of the direction rose when it shows. "Since AF" is measured from this session's last run, else the newest run on record when it is under 12 hours old. Under the lines (174.8), `focushud::BuildGraph` gives the window's FOCUS line, thinned to 200 points with the AF and K marks, and the HUD draws it with its range when the view has room above the left side panel. Since 174.10 those figures and the old CAM/FOC chart are one panel in the lower right: `focushud::BuildPanel` gives three lanes on the window's time axis (FOCUS with the live sharpness; every temperature, in the Settings unit with a 2°C floor; humidity and cloud), each line in its own colour with its reading in the key, and `focushud::PanelLines` keeps the AF and since-AF lines and adds the focuser's trend and tube minus air. Phase 189.1 adds a last line from `core/ThermalFeed.h`: the newest unbroken stretch of the history with both the focuser and the air (a gap over five minutes restarts it) goes to 189.0's `AssessThermal` (`core/ThermalReadiness.h`), and `thermalfeed::Describe` words the verdict (learning, steady, cooling with a ready time, trailing the falling air, ready, or no air temperature) in the Settings unit; `focushud::Readout::thermal` carries the verdict, the readout loop logs `[THERMAL]` on each change and every ten minutes, the observation record takes `thermal`, `mirror_minus_air_c`, `thermal_ready_min` and `tube_tau_min` at a run's start, and the telemetry's `thermal_*` fields give Browser mode its MIRROR row. `PreviewRenderer::DrawTelemetryPanel` lays it out in the corner (up to 520 wide, down to the FRAMES line unless the ADC box is up) and drops the humidity lane, then the words, then the focus lane when the corner is short. Since 207.0 `core/ViewLayout.h` decides each pass whether the fitted image leaves a band below or a column beside it; when it does, the panel fills that box (the plots share the spare height, the words flow along one row, a wide panel's keys sit beside each plot), the lanes share a local clock axis (`focushud::TimeTicks`, ticks on whole steps, faint lines through every lane, "now" at the right end), and the status strip drops the readings the panel shows (`PreviewRenderer::PanelCarries`). `focushud::PanelLines` leaves "Tube-air" to the mirror line while that line carries the tube's figure (`ThermalSaysTube`).

**What the routine already does** about the usual causes of a spoiled V-curve: the coarse pass visits each position on the way out and again on the way back, which cancels drift and measures the slack on the sky; the first position is approached from below past the overshoot, so every sample is taken moving the same way; it settles 600 ms after each move; it sweeps again when the minimum is not bracketed; the fine step comes from the critical focus zone; and it judges the sky during the run (167.5). Binary, Fibonacci and hill-climb searches, which the papers compare, reverse direction mid-run, which on the EAF and an SCT's mirror brings the backlash back; the one-way sweep and a curve fit stay.

### 14.2 The keeper: a one-state Kalman filter (`FocusRefine.h`, 198.2)

State: x̂, the predicted offset of best focus from the RUNS baseline, in steps;
P its variance.

```
predict (each look, Δt and ΔT since the last):
   x̂ ← x̂ + k · ΔT                       (only when the temperature model is confident)
   P ← P + σ_k² ΔT² + q Δt,   q = 400 steps² an hour (20 steps an hour, 1σ, unexplained)
observe (a micro-refine's vertex z with variance R):
   K = P / (P + R);   x̂ ← x̂ + K (z − x̂);   P ← (1 − K) P
decide:
   softened = score ratio < 1 − max(0.10, 2 σ_ratio)
   not softened                          → no move
   softened, confident, |x̂ − applied| ≥ half a zone → micro move, ≤ 30 steps,
                                            ≤ 100 from baseline, never reversed in a sequence
   softened otherwise                    → a micro-refine (probes one zone apart)
after a move: stop for the sequence if the ratio fell by more than max(0.03, 2 σ)
```

No reversal, because with this focuser's slack a reversal may not move the
mirror at all.

---

## 15. The Monte Carlo harness

`tests/af_monte_carlo.cpp` judges the routine against a **known** true focus,
hundreds of times, with everything that makes focus hard drawn at random each
time. Only the sky and the focuser are simulated: every decision (spans, visit
order, scores, fits, gates, moves) is made by the app's own pure functions. It
runs in CI and its gates fail the build if the fine pass gets worse.

### 15.1 The simulated sky

Per scored frame, with t the time into the run and x the mirror's position:

```
true focus      x_f(t) = F₀ + v·t                                  (thermal drift)
seeing          z: AR(1), unit variance, correlation time τ, advanced exactly:
                z(t+Δt) = ρ z(t) + sqrt(1 − ρ²) N(0,1),  ρ = exp(−Δt/τ)
                q = q̄ · exp(σ_ln z − σ_ln²/2)                       (blur, in units of the half width², mean q̄)
                averaged over the exposure in 5 ms slices
edge score      s = f + (1 − f) · ( (1 + q̄) / (1 + q + u²) )^p · e^(r t) · (1 + σ_n N(0,1))
                u = (x − x_f) / w_L below focus, / w_R above
coarse score    1000 / sqrt(h0² + (0.747 · b_px · (x − x_f))²) · e^(r t) · (1 + 0.02 N(0,1)),   h0 = 141 px
focuser         lands at the commanded step + N(0, σ_rep²); every move costs 2.6 s (take-up and settle)
```

Each trial draws:

| Quantity | Draw | Why that range |
|---|---|---|
| true µm a step | uniform 3.39 to 4.78 | the mechanical estimate's range (section 2); the routine keeps using 4.06, so calibration error is in the test |
| defocus half width w | uniform 0.6 to 2.0 true zones | section 6, widened: the seeing term q adds on top |
| asymmetry | w_L, w_R = w(1 ∓ a), a uniform −0.3 to 0.3 | an SCT's curve is not symmetric about focus (spherical aberration changes sign) |
| shape exponent p | log-uniform 0.5 to 2 | the edge (0.5) to point (2) limits of section 6 |
| floor f | uniform 0.02 to 0.15 of the peak | the limb and noise |
| mean seeing q̄ | uniform 0.1 to 1.0 | |
| seeing scatter σ_ln | uniform 0.3 to 0.8 | |
| correlation time τ | log-uniform 0.05 to 2 s | |
| frame noise σ_n | uniform 1% to 5% | |
| fade r | uniform −1% to +0.3% a second | haze moves in; rarely clears |
| drift v | uniform −0.3 to +0.3 steps a second | up to about one zone over a sweep |
| focuser repeatability σ_rep | uniform 0 to 10 steps | unmeasured (item 58) |

Sweeps start uniformly within ±2,500 steps of focus; REFINE starts within a
normal spread of 0.75 zones, as it expects to.

**The camera** (since 2026-12-14). Frames arrive at the camera's rate and the
routine scores the newest one at most every 33 ms, exactly as the app does
(section 7). The defaults are the planet crop: 215 frames a second, 3.3 ms
exposures, scoring tick 33 ms, so about 27 scored frames a second, every 8th
frame. `AF_MC_FPS`, `AF_MC_EXPOSURE_MS` and `AF_MC_SCORE_CAP` change them
(section 18); a score cap of 0 scores every frame. Before 2026-12-14 the
harness drew the seeing at a fixed 30 Hz with no exposure and no camera.

### 15.2 What it says (2026-12-14)

600 trials a row on the same draws, seed 20261213 (Linux build), camera at the planet-crop
defaults (215 frames a second, scored every 33 ms). **Success**: ended within
half a true zone of true focus. **False success**: claimed a good fit and
ended more than half a zone off. **Coverage**: the share of runs whose true
error lies inside the reported bar. For the new pass the bar is the
calibrated one (section 9.3) and the columns are its 68% and 95% bars, with
the raw profile half-width beside them as it was before 2026-12-14; for the
other rows they are the reported σ and 2σ. An honest bar gives 68% and 95%.
Errors are in true zones. Times include the coarse sweep.

| Row | Success | Median error | 95th pct | False success | Coverage 68% / 95% bar | Profile alone (before), 1σ / 2σ | Time |
|---|---|---|---|---|---|---|---|
| OLD fine pass (161.4: span from the coarse curve, one 20-frame burst, log parabola, bootstrap bar) | 90.8% | 0.20 | 0.58 | 9.2% | 5.7 / 12.8% (σ, 2σ) | | 27 s |
| OLD fit, span capped at 4 to 8 zones | 91.5% | 0.18 | 0.59 | 8.5% | 7.8 / 19.3% (σ, 2σ) | | 27 s |
| 198 fit (weighted Huber parabola through 1/score), capped | 69.7% | 0.34 | 0.83 | 30.3% | 18.2 / 33.9% (σ, 2σ) | | 33 s |
| **NEW** (capped, 4 batches 0.25 s apart, asymmetric fit with profiled shape, confidence gate) | **96.0%** | **0.12** | **0.47** | **3.5%** | **68.6 / 94.7%** | 62.3 / 85.6% | 33 s |
| NEW, one burst instead of batches | 94.8% | 0.14 | 0.52 | 4.9% | 63.8 / 93.2% | 56.2 / 82.3% | 27 s |
| NEW, batches 1 s apart | 94.7% | 0.14 | 0.50 | 5.2% | 69.4 / 95.0% | 60.6 / 85.4% | 51 s |
| NEW, median instead of 75th percentile | 95.5% | 0.13 | 0.49 | 3.8% | 66.9 / 94.3% | 62.1 / 85.5% | 33 s |
| NEW, 9 points instead of 7 | 97.0% | 0.14 | 0.42 | 3.0% | 57.8 / 89.3% | 49.0 / 79.9% | 41 s |
| REFINE (default), one burst | 84.5% | 0.24 | 1.04 | 10.9% | 25.0 / 43.7% (σ, 2σ) | | 17 s |
| REFINE, 4 batches | 81.7% | 0.25 | 1.29 | 12.9% | 24.6 / 38.6% (σ, 2σ) | | 32 s |
| REFINE, 7 probes, asymmetric fit (`AutofocusRefineFit=asymmetric`) | 86.2% | 0.20 | 0.65 | 13.5% | 56.9 / 81.3% (σ, 2σ) | | 23 s |

The bar's calibration was fitted for the app's 7 points; with 9 it
under-covers (57.8 / 89.3%). The 9-point row is not an option in the app.

A second seed (7) agrees to within 2 points on success in every row (NEW
96.5%, OLD 88.8%, 198 fit 69.8%, REFINE 83.3%, REFINE asymmetric 86.7%), and
the new pass's bars cover 67.2 / 95.0% there (the profile alone 58.8 /
83.8%). Both seeds went into fitting the bar's two constants, so they are not
a held-out test. **The Windows build** draws differently on the same seed
(MSVC's normal distribution is not the Linux library's), so CI is in effect
another seed: there NEW succeeded 95.8% with bars 65.8 / 94.5% (the profile
alone 57.9 / 82.6%), and 63.6 to 66.8% and 93.3 to 95.2% across the
frame-rate rows. **A third seed (99), not used in fitting**: NEW 97.2%
(OLD 91.5%), bars 70.2 / 94.7% (the profile alone 59.9 / 83.6%), and across
the frame-rate rows 67.8 to 71.7% and 94.2 to 96.2%.

**The frame rate** (NEW pass, same draws):

| Camera | Scored | Success | Median | 95th pct | Coverage 68% / 95% bar | Time |
|---|---|---|---|---|---|---|
| 215 fps crop, 3.3 ms, scored every 33 ms (the app) | 27 a second | 96.0% | 0.12 | 0.47 | 68.6 / 94.7% | 33 s |
| 215 fps crop, every frame scored, 20 a point | 215 a second | 95.5% | 0.12 | 0.47 | 69.8 / 93.8% | 28 s |
| 215 fps crop, every frame scored, 144 a point | 215 a second | 96.3% | 0.13 | 0.47 | 73.5 / 95.2% | 32 s |
| 20 fps full frame, 50 ms | 20 a second | 96.2% | 0.13 | 0.44 | 69.7 / 95.5% | 35 s |
| 20 fps full frame, each frame scored about 1.5 times (before the fix) | 20 a second | 96.8% | 0.13 | 0.44 | 71.6 / 94.5% | 32 s |
| OLD fine pass at 20 fps full frame | 20 a second | 91.2% | 0.20 | 0.58 | 7.0 / 12.2% (σ, 2σ) | 29 s |

Every rate lands within a point of the others on this seed, within 2.5
points on seed 7 (where 144 frames a point did slightly worse, 94.5%) and
within 1.7 on seed 99 (where it did slightly better, 97.7%). 600 trials carry
about ±0.8 points of noise each, and no rate wins on every seed, so none of
these differences is real. Scoring all 215 frames a
second gains nothing over scoring 27, and 144 frames a point (seven times the
data) gains 0.3 points: the frames inside one moment of seeing are nearly the
same frame (section 7). The repeated-frame fault changed nothing in the
harness either, because a repeat adds no new seeing and the batches still span
the same time; it is fixed because it made a point's standard error look
smaller than it was.

**Spacing the batches** (`AF_MC_EXPERIMENT=spacing`, 600 trials each, success
of the new pass; run before the bar was calibrated, which does not change
success):

| Gap between batches | 2 batches, 215 fps crop | 4 batches, 215 fps crop | 2 batches, 20 fps full | 4 batches, 20 fps full |
|---|---|---|---|---|
| 0 (one burst) | 94.3% | 94.8% | 95.3% | 96.2% |
| 0.1 s | 93.7% | 95.8% | 95.2% | 95.8% |
| 0.25 s (the default) | 93.8% | **96.0%** | 94.5% | **96.2%** |
| 0.5 s | 93.8% | 96.2% | 94.8% | 96.5% |
| 1 s | 94.3% | 94.7% | 94.7% | 96.2% |

Four batches beat two at every gap and both rates. Gaps of 0.25 and 0.5 s are
the best and within a point of each other (600 trials give about ±0.8
points); 1 s is no better and makes a pass about 18 s longer. The default
stays at 4 batches 0.25 s apart.

**With drift and focuser scatter switched off** (`AF_MC_OFF=drift,rep`), NEW
succeeds 99.7% of the time, with its bars holding the truth 84.3 / 98.5% (the
profile alone 72.2 / 93.0%), while OLD reaches 92.8% with 2σ coverage
12.3%. So most of NEW's remaining misses come from the mirror moving during
the pass and the focuser not landing where it was told, and those two are
most of what the bar's floor stands for: without them the calibrated bar is
conservative. The focuser's own repeatability between runs is still reported
apart (section 10).

**With the curve's shape fixed** (`AF_MC_POWER`, 600 trials each; run on
2026-12-13, before the camera model and before the batch rows were rerun):

| Shape exponent p | OLD | OLD capped | 198 fit | NEW (profiled shape) | NEW if it assumed p = 1 | REFINE asymmetric |
|---|---|---|---|---|---|---|
| 0.5 (edge-like) | 86.7% | 81.5% | 70.3% | 94.8% | 95.2% | 89.3% |
| 1 (Lorentzian) | 91.7% | 93.8% | 71.7% | 96.0% | 96% | 90.8% |
| 2 (point-like) | 90.2% | 93.5% | 78.2% | 93.0% | 85.8% | 89.8% |

An earlier version of the new fit assumed p = 1. On steep curves it fell to
85.8%, below the old fit's 93.5%; profiling p over {0.5, 1, 2} recovered it at
the cost of under one point on the curves it already suited. That is the
reason the shape is a fitted parameter.

### 15.3 What the harness decided

- **Kept:** the zone-based span cap, the asymmetric fit with a floor and a
  profiled shape, the confidence gate, the three-part error. Together they lift
  success from about 91% to about 96%, cut the 95th-percentile error from
  about 0.6 to under 0.5 zones, and cut false successes from about 9% to
  about 3%.
- **Calibrated (2026-12-14):** the statistical bar. The profile half-width
  alone held the true error in about 62% of runs at 1σ and 86% at 2σ, and
  under-covered worst on the fits that looked most certain. The app now
  reports a 68% bar, sqrt((σ_profile/2)² + (spacing/10)²), and a 95% bar 2.2
  times that (section 9.3). They hold 68.6% and 94.7% here, across every
  frame rate tried.
- **Kept, and now earned:** 4 batches 0.25 s apart. With the camera's real
  rates and exact seeing sampling, one burst costs 1.2 to 1.5 points of
  success on seeds 20261213 and 7 and 2.9 on seed 99, and two batches lose to four at every gap (the
  spacing table above). Longer gaps buy nothing and cost time.
- **Unchanged, by evidence:** the 33 ms scoring tick. Scoring every frame at
  215 a second, or 144 frames a point, does no better (the frame-rate table),
  because the seeing, not the frame rate, sets how much a point knows
  (section 7). The tick keeps the autofocus off the capture thread's back.
- **Fixed:** scoring the same frame twice when the camera is slower than the
  tick (full frame at 20 frames a second). It did not change success in the
  harness; it made a point's standard error look smaller than it was.
- **Not adopted:** the 198 parabola through 1/score for the fine pass (70%:
  the floor and the asymmetry pull its vertex toward the wide side), the median
  in place of the 75th percentile (no better here; the median is logged
  beside it so the sky can decide), and 9 points (no better on seed 7,
  slower, and the bar's calibration is for 7).
- **REFINE** with its default parabola is the weakest row (82 to 85%, a 95th
  percentile near or above a zone), and its bar holds the truth only about a
  quarter of the time. Seven probes and the asymmetric fit raise it to about
  86 to 87%; that is an option, `AutofocusRefineFit=asymmetric`, off until
  item 82 compares the two on the sky. REFINE's bar is not calibrated yet
  (section 17).

The gates the build enforces: NEW succeeds at least as often as OLD; its 95th
percentile is no worse; under 10% of its confident claims are more than half a
zone off; its 2σ coverage is at least three times OLD's; and (since
2026-12-14) its 68% bar holds the true error in 63 to 74% of runs and its 95%
bar in at least 92% at the default camera, and 60 to 77% and at least 90% at
each other frame rate in the table (600 runs a row carry about 2 points of
noise).

**What this cannot show.** The harness draws curves from the family the fit
assumes (with p between 0.5 and 2). A real planet's curve may not be in that
family at all. Agreement here is necessary, not sufficient; the sky decides
(items 58 and 82).

---

## 16. Every assumption, and the night that checks it

| Assumption | Value used | Label | Checked by |
|---|---|---|---|
| Steps per knob turn | 5,760 | sourced | item 59 (CALIBRATE FOCUS measures the product) |
| Knob thread pitch | 0.90 mm (0.75 to 1.06) | estimated | item 59 |
| Focal-plane gain | 26 (m = 5) | derived | item 59 |
| µm a step | 4.06 (3.39 to 4.78) | derived | item 59: expect 0.127 to 0.179 px a step on the HFD wings |
| Central obstruction | 0.34 | estimated | item 59 (defocused star) |
| Critical zone | 268 µm, 66 steps | derived | follows item 59 |
| Edge curve's half width | 0.4 to 1.1 zones (1 to 3 arcsec seeing) | estimated | item 58 (the fit logs both widths) |
| Curve's shape exponent | 0.5 to 2 | derived (limits), simulated | item 58 (the fit logs the exponent it chose) |
| Score correlation time | 0.05 to 2 s | estimated | item 58 (one burst against 4 batches) |
| Camera rate during the fine pass | 215 frames a second on the crop, 20 full frame; scored every 33 ms | measured (the app's settings); simulated both | the log's frames a point |
| The bar's two constants | 0.5 of the profile half-width, floor 0.1 of the spacing, 95% = 2.2 × 68% | simulated (calibrated on the harness sky, 7 points) | item 58 (five runs: does the scatter of the results match the bars?) |
| Focuser repeatability | not known | — | item 58 (five runs: σ_mech² ≈ var(x̂) − mean(σ²)) |
| Knob slack | 3,891 (sweep, 2026-12-05) or about 10,000 (hand count, 2026-12-06) | measured, disagreeing | item 78 |
| Overshoot exceeds the slack | max(1,500, 3B) | estimated | item 78 |
| Regression threshold | 0.90 of the start | judgement | item 58 (`AutofocusVerifyAlways=1` once) |
| REFINE's default fit | parabola through 1/score | simulated (83%) | item 82 (`AutofocusRefineFit=asymmetric` against it) |
| Thermal slope | fitted, about 40 to 50 steps per °C expected | derived (order of magnitude) | item 83 |
| A run's curve fit is poor below R² 0.8 | 0.8 | judgement (recorded and synthetic sweeps) | item 102 |

Item numbers are those of the
[clear-night checklist](https://github.com/RadukIRL/RadukCapture/blob/master/docs/CLEAR-NIGHT-CHECKLIST.md).

---

## 17. Open problems

These are the questions we would most like help with.

1. **What does a planet's edge-metric curve really look like?** The fit
   assumes f + A(1 + u²)^(−p) with separate widths each side. Saturn's rings,
   Jupiter's belts and the Moon's terminator weight edges and points
   differently, and the seeing disc is not a Gaussian. A library of measured
   curves (the fine pass logs every point, section 18) would settle it.
2. **How correlated are consecutive frames?** n_eff depends on the seeing's
   correlation time τ, which we have not measured; at the camera's 215 frames
   a second, consecutive frames are nearly the same frame unless τ is under
   about 5 ms (section 7). The batch-means bar assumes batches 0.25 s apart
   are nearly independent. A burst of every frame at a fixed focus, logged
   with its timestamps, would give τ directly from the autocorrelation.
3. **Is the same-moment A/B worth its time?** Two moves and two readings,
   about 10 s, to catch a fit that was fooled. Off by default; no data yet.
4. **Median or 75th percentile?** The percentile favours the steady moments,
   which is what lucky imaging keeps, but it is a noisier statistic. Both are
   logged.
5. **Per-channel focus.** At low altitude atmospheric dispersion separates the
   colours, and an SCT has a little longitudinal colour of its own.
   `AutofocusChannel=green` focuses on green; whether red and blue want
   different steps, and by how much, is unmeasured.
6. **Thermal lag.** The EAF reads the air at the back of the tube; the mirror
   follows later. Whether a lagged temperature (or the tube-minus-air figure)
   predicts focus better than the current reading is open; the history keeps
   both (section 14).
7. **Drift during the pass.** Correcting the points for a known drift rate
   (from the temperature model) is not done. The harness says drift is most of
   what is left.
8. **The slack.** Two measurements disagree by a factor of 2.6 (section 11).
   If it is near 10,000 steps, the overshoot default is too small.
9. **REFINE's fit.** The parabola through 1/score is biased by the floor and
   the asymmetry; the asymmetric fit needs 7 probes. Is there a 5-probe fit
   that is not biased?
10. **Is the calibrated bar right on the sky?** Its two constants were fitted
   to the harness's sky, which draws curves from the fit's own family. If a
   real planet's curve or seeing differs, the bar may still under- or
   over-cover. Five runs at the same focus (item 58) test it: the scatter of
   their results should match the 68% bar about two times in three.
11. **REFINE's bar.** REFINE's parabola reports a bar that holds the truth
   only about a quarter of the time (section 15.2). It feeds the decision to
   move and the keeper's weights (section 14.2), so it should be calibrated
   the same way; that is not done yet.

---

## 18. Reproduce it

Everything on this page can be run without a telescope.

**The tests** (Windows, from the repository root):

```
tests\run-tests.ps1
```

The ones for focus: `af_monte_carlo` (section 15), `af_fine_fit` (the new fit
on an emulated sweep, with the log below), `af_fine_pass`, `autofocus_saturn`,
`focus_refine`, `focus_refine_routine`, `focus_metric`, `focus_calibration`,
`af_direction_fit`, `af_overshoot`, `af_keep`, `af_sweep_judge`,
`focus_temp_model`, `focus_replay`, `emulator_target_size`.

**The harness, with other settings** (environment variables):

| Variable | Effect |
|---|---|
| `AF_MC_SEED` | the random seed (default 20261213) |
| `AF_MC_TRIALS` | trials a row (default 600) |
| `AF_MC_OFF` | switch effects off: any of `asym,drift,rep,fade,seeing` |
| `AF_MC_POWER` | fix the curve's shape exponent instead of drawing it |
| `AF_MC_FITPOWERS` | the exponents the fit may choose, e.g. `1` for a plain Lorentzian |
| `AF_MC_FPS` | the camera's frame rate (default 215) |
| `AF_MC_EXPOSURE_MS` | the exposure (default 3.3 ms above 200 frames a second, else one frame time) |
| `AF_MC_SCORE_CAP` | the most scores a second, the app's tick (default 30, a 33 ms tick; 0 scores every frame) |
| `AF_MC_QUICK=1` | only the new pass and its one-burst row, for quick checks |
| `AF_MC_DUMP=file` | write each new-pass run as a row: error, bar, spacing, confident, zone, profile half-width (what the bar was calibrated from) |
| `AF_MC_EXPERIMENT=spacing` | the batch-spacing sweep of section 15.2 |
| `AF_FINE_FIT_LOG=1` | `af_fine_fit` prints its whole run log |

**The emulator** (section 20) runs the whole app against a synthetic planet
with a known focus.

**Replaying real runs.** Every run's points go to `raduk_log.txt` and the
settled positions to `focus_history.jsonl`;
`RadukCapture.exe --tool focus_replay <file> --temp` refits them.

**A run's log**, from `af_fine_fit` (emulated Jupiter, true focus 167,300,
frames abridged):

```
[AF] Scan: 163500 → 169500  (6000 steps, 11 positions)
[AF] Step 1/22 (out)  pos=163500  sharp=48.2%  (4 samples, 4 distinct, centroid 4/4 ok, peak 120-120)
...
[AF] Step 22/22 (back)  pos=163500  sharp=49.7%  (5 samples, 5 distinct, centroid 5/5 ok, peak 120-120)
[AF] Out-and-back means: 163500=48.93 164100=62.59 164700=82.31 165300=110.29 165900=152.21 166500=201.34 167100=236.95 167700=231.88 168300=186.64 168900=138.02 169500=99.23
[AF] Direction fits: outward=167307 inward=167344 averaged=167325 (-1: no peak)
[AF] Backlash measured on this sweep: -37 steps (outward peak minus inward); in use: 0. Set FocuserBacklashSteps in rig.ini once several sweeps agree.
[AF] Sweep check (used only with a faded start): out/back median ratio 1.01, spread 79%
[AF] Peak-window fit: pos=167325 from samples 166500/167100/167700 (201.3%, 236.9%, 231.9%)
[AF] Coarse cross-check: HFD^2 over all 11 points puts focus at 167342; the peak-window fit says 167325 (-17)
[AF] Fine span 600 steps from the coarse curve, held to 528 (4 to 8 focus zones of 66)
[AF] Fine pass: 7 points across 528 steps round 167325, visited centre-out, each approached outward, 20 frames a point, edge metric at the 75th percentile
[AF] Fine 1/7  pos=167325  edge=57.9920  median=56.3243  (25 frames, 4 batches)
[AF] Fine 2/7  pos=167413  edge=31.4976  median=30.5237  (26 frames, 4 batches)
[AF] Fine 3/7  pos=167237  edge=36.6580  median=35.3368  (25 frames, 4 batches)
[AF] Fine 4/7  pos=167149  edge=14.1166  median=13.4761  (25 frames, 4 batches)
[AF] Fine 5/7  pos=167501  edge=16.3316  median=15.9391  (25 frames, 4 batches)
[AF] Fine 6/7  pos=167589  edge=10.4694  median=10.1238  (26 frames, 4 batches)
[AF] Fine 7/7  pos=167061  edge=7.8848  median=7.6562  (25 frames, 4 batches)
[AF] Fine pass repeat check: centre 57.9920 first, 58.6906 last (x1.01), steady
[AF] Fine point pos=167325  score=57.9920 +/- 0.4945 (from the batches)  median=56.3243  25 frames
...
[AF] Fine fit: 167299 +/- 9 steps (68%; +/- 20 at 95%), asymmetric Lorentzian (7 points; widths 76 below, 114 above, shape exponent 1.0, floor 2.553; profile half-width 4, reduced chi-square 7.9)
[AF] Fine pass: 167299 (coarse 167325, -26)
[AF] Error, in three parts: statistical +/-9 steps (68%; +/-20 at 95%); mechanical not measured (rig.ini FocuserRepeatSteps); calibration 4.06 um a step +/-17% (mechanical estimate)
```

The emulator's curve is sharper and steadier than the sky's, so this is a
format example, not a performance claim. Here the profile half-width is only
4 steps; the 68% bar of 9 steps is mostly the floor, a tenth of the 88-step
spacing (section 9.3).

---

## 19. Credits and literature

The methods here are standard; we did not invent them. References are given
as we recall them (author and year); please correct us.

- **Tenengrad** (gradient energy as a focus measure): J. M. Tenenbaum, 1970,
  Stanford thesis on accommodation in computer vision; E. Krotkov, 1987,
  *Focusing*, International Journal of Computer Vision.
- **A survey of focus measures**: S. Pertuz, D. Puig and M. A. Garcia, 2013,
  *Analysis of focus measure operators for shape-from-focus*, Pattern
  Recognition.
- **Noise from one image**: J. Immerkær, 1996, *Fast noise variance
  estimation*, Computer Vision and Image Understanding.
- **Robust regression**: P. J. Huber, 1964, *Robust estimation of a location
  parameter*, Annals of Mathematical Statistics (the 1.345 tuning constant
  gives 95% efficiency for Gaussian errors).
- **Theil-Sen slope**: H. Theil, 1950; P. K. Sen, 1968, Journal of the
  American Statistical Association.
- **Kalman filter**: R. E. Kalman, 1960, Journal of Basic Engineering.
- **Batch means for correlated data**: B. Schmeiser, 1982, Operations Research.
- **Profile likelihood intervals**: S. S. Wilks, 1938, Annals of Mathematical
  Statistics.
- **Quarter-wave criterion and depth of focus**: Lord Rayleigh; any optics
  text (for example Born and Wolf, *Principles of Optics*).
- **V-curve autofocus for amateur telescopes**: FocusMax, by Larry Weber and
  Steve Brady, whose hyperbolic V-curve on stars the coarse HFD model follows.
- **An outside review** of this page's maths on 2026-12-13 prompted the
  µm-a-step reconciliation, the batches, the confidence gate, the three-part
  error and the harness. We agreed with most of it and say above where we did
  not.

---

## 20. Running it, and its history

### Safety: the focuser cannot be sent somewhere by accident (phase 161)

One pure rule, `src/core/FocuserGuard.h`, used by the EAF wrapper and the
emulator alike:
- no move from a position that could not be read;
- none outside the focuser's range, and none longer than rig.ini
  `FocuserMaxTravelSteps` (12,000) in one command; the panel's GO TO asks for a
  second press past it, and a profile load or remote move is refused;
- autofocus stays within the guard of where it started, and checks every move
  (accepted, finished, within 2 steps), stopping the motor and ending the sweep
  with the reason when one fails;
- a relative step during a move adds to where that move ends.

**Stop wins.** Each focuser holds one command lock round every move, stop,
second leg and SDK call, and `Stop()` advances a stop generation under it.
Autofocus sends every move with the generation it started with, so once any
stop has returned no move of that sweep can start.

**Auto-exposure is part of autofocus.** It settles before the sweep and is held
inside each stage. After the coarse sweep the routine goes to the coarse
result, releases AE there for up to 10 s, and holds it again for the fine pass,
because an exposure set on a dim defocused disc can clip the focused one.

`AfReadiness.h` turns the button into AUTO FOCUS: NOT NOW, with the reason,
when focus cannot work.

**Your exposure goes back (2026-12-19).** A run at the target's standard
exposure (`AutofocusExposure=standard`) saves the exposure and gain at the
press and puts them back however the run ends: done, refused, aborted or
cancelled, logging `[AF] exposure and gain put back as before autofocus`.
Before 2026-12-19 only AE's mode was handed back, so on the 2026-12-17 night
each AUTO FOCUS left Jupiter at its 5 ms standard, 2.5 times the light the
runs were recorded at. Before the standard goes on, the target's highlight
at the current settings predicts its highlight at the standard
(`PredictHighlight`); over 230 DN the standard is shortened to land near 180
(`FitToLight`), so a bright target no longer reads "clipped" and asks for a
second press. The fit only ever lowers the light. Gated by `af_controller`,
`focus_preset` and `af_readiness`; clear-night item 139.

### Parameters (rig.ini)

| Key | Default | Section |
|---|---|---|
| `AutofocusMode` | refine | 4 |
| `AutofocusRefineFit` | parabola (`asymmetric`: 7 probes, the fit of 9.3) | 9.4 |
| `AutofocusWalkSteps` | 8,000 (0: REFINE never walks) | 9.6 |
| `AutofocusFineBatches` | 4 | 7 |
| `AutofocusFineBatchGapMs` | 250 | 7 |
| `AutofocusChannel` | luminance (`green`) | 6 |
| `AutofocusVerifyAlways` | 0 | 12 |
| `FocuserRepeatSteps` | −1 (not measured) | 10 |
| `FocuserBacklashSteps` | −1 (the EAF's own setting, or 200) | 11 |
| `FocuserOvershootSteps` | −1: max(1,500, 3 × backlash) | 11 |
| `FocuserFinalDirection` | out | 11 |
| `FocusZoneSteps` | 0 (use the calibration or the estimate) | 3 |
| `FocuserMaxTravelSteps` | 12,000 | 20 |
| `CentralObstruction` | 0.34 | 1 |

Full descriptions: [Configuration Reference](Configuration-Reference).

### History

- **v1.2.0**: a V-curve sweep with a three-point parabola and a revert. Three
  faults fixed then (below).
- **Phase 139**: backlash. Every move ends travelling one way; the sweep goes
  out and back; the EAF's own compensation is set to 0.
- **Phase 145**: two stages, HFD then the edge metric. On a flat-topped
  Jupiter-like curve the coarse stage alone ended 187 to 547 steps from focus,
  with the fine pass 2 to 34 (simulated).
- **Phase 161**: the guard, stop wins, overshoot apart from backlash,
  centre-out visits and the fade check, CALIBRATE FOCUS, results delivered on
  the GUI thread.
- **Phase 167**: autofocus that a donut cannot fool. 167.2: a result a tenth
  worse than the start always takes the same-sky A/B, where the start's HFD
  wins if it is a tenth better; 167.5: a fade that spoils a sweep is caught
  (sections 5 and 12).
- **Phase 174.6**: every run kept with its settings and a fit of its curve, and shown in `Shift+T` (section 14).
- **Phase 198**: REFINE as the default, the robust parabola, the keeper.
- **Phase 198.6** (2026-12-20): REFINE walks when its probes slope with no
  peak (section 9.6), sizes its search from tonight's baseline, and the
  owner's hand corrections reach the database and the next REFINE within
  seconds.
- **Phase 198.5** (2026-12-14): focus from far (MVP2). HFD's square is a
  parabola in defocus, so the approach reuses REFINE's weighted Huber fit
  on 1/HFD², with a lopsided variant (two slopes, golden-section search on
  the centre) for a disc that grows faster on one side. Exposure is the
  target's focus preset, held, not re-chosen per point (the owner's rule of
  2026-12-12); HFD cancels exposure, and the cost is range, since the
  disc's peak falls as (h0/HFD)². Simulated: 298 of 300 starts up to 3,500
  steps out handed over, all within REFINE's reach (`tests/focus_approach.cpp`).
- **2026-12-13**: one µm-a-step figure (the old 2,000 steps per mm retired),
  the zone-based span, batches, the asymmetric fit with a profiled shape and
  its confidence gate, the three-part error, the A/B option at 0.90, the Monte
  Carlo harness, and this page.
- **2026-12-14**: the frame rate and the interval. The harness now runs the
  camera at its real rate (215 frames a second on the crop, 20 full frame),
  scores at the app's 33 ms tick and samples the seeing exactly; the batch
  spacing was rechecked and kept; a frame is never scored twice when the
  camera is slower than the tick; and the fine fit's bar is calibrated and
  reported as a 68% and a 95% bar (section 9.3).

### What it reports

| Message | Meaning |
|---------|---------|
| `AF done: pos=… ±9` | Worked. The ± is the statistical part of the error (section 10) |
| `focus not bracketed — scan wider or recentre` | The sharpest point was at the edge of the sweep, so true focus is probably outside it. Focus roughly by hand, then re-run |
| `Focus got worse (… → …) — reverted to start` | The result scored under 90% of the start and the same-sky A/B kept the start (section 12). Usually too little contrast: centre the target, or wait for steadier air |
| `No usable star/planet — sharpness too low` | The sweep's peak never exceeded `minSharpness` |


### Three faults fixed in v1.2.0

Worth recording because together they mean **autofocus results from before
v1.2.0 were not meaningful:**

1. **Each of the 8 measurements per position was the same reading copied 8
   times.** Every point on the curve carried full single-frame seeing noise
   instead of an average, which is precisely the thing averaging was meant
   to remove.
2. **The confirming measurement after the move collected nothing at all.**
   `finalSharp` was always `0.0`, so the reported improvement was always
   about −100% — and ignored, which is why nobody noticed.
3. **Success was reported unconditionally.** See section 12.

Plus, separately, the sharpness metric itself was computing a
red-minus-green colour difference rather than detail. See
[Image Analysis](Image-Analysis#sharpness). **Sharpness readings changed
scale when this was fixed, so numbers remembered from earlier sessions no
longer compare.**

#### The sample-collection bug, in detail

```cpp
// Gate on m_samplesNeeded, not on state == Scanning. The final
// verification after the move runs in state Moving (set before it),
// so a Scanning-only gate collected NOTHING there.
AFState st = m_state.load();
if (st != AFState::Scanning && st != AFState::Moving) return;
int needed = m_samplesNeeded.load();
if (needed <= 0) return;
```

`m_samplesNeeded` is the real signal — it is non-zero only inside a
collection window — so the state test was both redundant during the sweep
and wrong afterwards. The current code accepts both `Scanning` and
`Moving`, and gates on the counter.

Phase 81 closed a related race: the sample vectors are now cleared
**before** arming `m_samplesNeeded`, not after.


### Thread model

```cpp
af.SetFocuser(&focuser);
af.SetOnComplete([](AFResult r) { /* NOT on the GUI thread */ });
af.SetLogger(mainLogFunction);
af.Start(currentPosition);                 // returns immediately

// each render tick:
af.SubmitSharpness(lastAnalysis.sharpnessPct,
                   lastAnalysis.centroidValid,
                   lastAnalysis.centroidPeak);
```

The scan runs on a dedicated thread; **samples come from the main thread**
via `SubmitSharpness()`. Progress and state are atomics, so the UI polls
`State()` / `StatusText()` without locking.

The completion callback fires **on the scan thread**. Since phase 161.1 it
only hands the result to `AutofocusController::OnComplete`, which keeps it;
`Deliver()`, called from the frame loop, runs the panel, session-log and
Autorun hooks on the GUI thread, and `Busy()` stays true until it has. Before
that the hooks set window text from the scan thread.

#### Joinable, not detached

> Phase 59 (review G4): the scan thread was detached, so at shutdown it
> could outlive `RunApp()`'s locals and invoke a destroyed `std::function`
> or `ControlPanel`. The thread is now joinable, the destructor waits for
> it, and `Abort()` makes that wait short. `Start()` also reaps the
> previous finished thread before spawning a new one.

#### The diagnostic sink

```cpp
void SetLogger(std::function<void(const char*)> f);
```

> **Why.** The per-step V-curve used to go only to `printf`, which this app
> sends to an `AllocConsole` window — so the one piece of data needed to
> tell a good focus run from a bad one **vanished when the console
> closed**, and could not be read back from any log. Pointed at
> `main.cpp`'s `Log()`, the whole curve lands in `raduk_log.txt`.

The `centroidValid` / `centroidPeak` arguments to `SubmitSharpness` are
diagnostic only: the sharpness crop follows the centroid, so a step where
the centroid kept dropping out measured something other than focus, and
the log says so.


### Operating tips

- **Start near focus.** The sweep covers ±3000 steps; if true focus is
  outside that it will say `not bracketed` rather than guess. It also never
  goes further than `FocuserMaxTravelSteps` from where it started.
- **Calibrate once on a clear night** (`Ctrl`+click AUTO FOCUS after a
  focus): the slack it measures belongs in `FocuserBacklashSteps`, and
  `FocuserOvershootSteps` must be larger than it.
- **Use a bright star or a planetary disc**, never a faint fuzzy object.
- **Check the EAF is connected** — FOCUSER shows a position, not dashes.
- **Press `A` again to abort** mid-run.

### Testing it in the emulator

The emulator models defocus (Phase 73), which is what makes autofocus
testable indoors:

| Variable | Default | Role |
|----------|---------|------|
| `RADUK_EMU_TRUE_FOCUS` | 168000 | The position at which the image is perfectly sharp — **gives a focus test a known correct answer** |
| `RADUK_EMU_BLUR_PX_STEP` | about 0.185 | Blur added per step away from focus, px at the emulator's 0.223 arcsec a pixel: 0.0412 arcsec a step, derived from `FocusOptics.h` (section 2). It was 0.0083 until 2026-12-13, from the retired 2,000 steps per mm |
| `RADUK_EMU_FREEZE_SURFACE` | off | Stops planet rotation, turbulence and moons, so **only focus varies** |
| `RADUK_EMU_NOISE` | 0 | Per-pixel sensor noise, DN |

> **Why the emulated focuser opens at 166,500.** Both numbers matter. The
> real rig focuses near 168,187, so the emulator starts in the same part of
> the range — it used to start at 50,000, which was nowhere near anything
> real, and since autofocus searches ±3000 steps from wherever it starts,
> from 50,000 it swept 47,000–53,000, about **115,000 steps away from
> focus**. It could never bracket focus from a fresh launch, failed every
> time, and looked broken when it was behaving correctly. The 1,500-step
> offset from true focus means the emulator opens slightly **soft** —
> starting exactly at focus would make an autofocus run a no-op that proves
> nothing.

See [Emulator and Testing](Emulator-and-Testing).



---

**Next:** [Image Analysis](Image-Analysis) · [Advisors](Advisors) · [Emulator and Testing](Emulator-and-Testing)
