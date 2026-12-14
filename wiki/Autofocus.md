# Autofocus

How RadukCapture focuses a planet, with all of the maths, so that anyone can
check it, reproduce it and improve it. Autofocus on a seeing-limited planet
is still an open problem for amateur imaging, and this page is written for
people who want to work on it with us: every formula is stated with its
units, every number says where it came from, and the parts we are not sure
of are listed as open problems.

Code: [`src/core/AutofocusRoutine.h`](https://github.com/Maligzar/RadukCapture/blob/master/src/core/AutofocusRoutine.h)
(the routine) and the pure headers it calls, all testable without hardware:
[`FocusOptics.h`](https://github.com/Maligzar/RadukCapture/blob/master/src/core/FocusOptics.h),
[`FocusMetric.h`](https://github.com/Maligzar/RadukCapture/blob/master/src/core/FocusMetric.h),
[`FocusDirection.h`](https://github.com/Maligzar/RadukCapture/blob/master/src/core/FocusDirection.h),
[`FocusFineFit.h`](https://github.com/Maligzar/RadukCapture/blob/master/src/core/FocusFineFit.h),
[`FocusRefine.h`](https://github.com/Maligzar/RadukCapture/blob/master/src/core/FocusRefine.h),
[`FocusCalibration.h`](https://github.com/Maligzar/RadukCapture/blob/master/src/core/FocusCalibration.h),
[`FocusTempModel.h`](https://github.com/Maligzar/RadukCapture/blob/master/src/core/FocusTempModel.h).

**Status, 2026-12-13.** Everything below runs in the emulator and in the
tests. None of the 2026-12-13 changes has run on the sky yet; the checks
that will settle them are on the
[clear-night checklist](https://github.com/Maligzar/RadukCapture/blob/master/docs/CLEAR-NIGHT-CHECKLIST.md),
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

AUTO FOCUS runs one of five things (rig.ini `AutofocusMode` and the panel):

| Mode | When | What it does |
|---|---|---|
| **REFINE** (default) | a planet already near focus | 5 probes at −2, −1, 0, +1, +2 zones (7 with `AutofocusRefineFit=asymmetric`), each approached the final way; a fit; one capped move only if focus is more than half a zone away (section 9.4) |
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

The render loop scores at most **30 frames a second** (`AutofocusFeed.h`,
`kFastIntervalSec` = 0.033 s), so the old 20-frame burst spanned about
**0.67 s**. Seeing changes on 10 ms to 1 s timescales, so consecutive scores
share their seeing.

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
n_eff ≈ n (1 − ρ) / (1 + ρ)
```

At Δt = 1/30 s and τ = 0.5 s, ρ = 0.936 and the factor is 30: a burst of 20
frames inside 0.67 s holds only one or two independent looks at the seeing.
Treating them as 20 makes the error bar several times too small.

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
σ_stat = half the interval's width
refused if the interval reaches the first or last point (not bracketed)
```

Δχ² = 1 on a profile is the 68% interval for one parameter (Wilks 1938);
scaling by the reduced χ² when it exceeds 1 widens the bar when the model
fits worse than the points' own errors say. Profiling, rather than reading
the curvature at the minimum, carries the uncertainty of the widths and the
shape into the bar: an asymmetric curve's centre of mass is not its peak, and
a fit that fixes the shape cannot see how much the peak depends on it.

### 9.4 When the new fit is believed

`FitFineConfident`: the asymmetric fit is **confident** only when

```
σ_stat ≤ 0.5 · spacing     and     |x̂ − x_best| ≤ 1.5 · spacing
```

(spacing the larger of the two gaps beside the best point). Otherwise the
old fit gives the position and the log says `LOWER CONFIDENCE` with the larger
of its bootstrap bar and the asymmetric fit's σ; with no fit at all, the best
point, with σ = spacing / √12. The old shape-only test (a three-point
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

## 10. The error, in three parts

A focus result has three different kinds of error, and adding them into one
number that looks like accuracy would hide which one dominates. Each result
logs them separately (`FocusUncertainty`, `AFResult::uncertainty`):

```
[AF] Error, in three parts: statistical ±2 steps; mechanical not measured (rig.ini FocuserRepeatSteps);
     calibration 4.06 um a step ±17% (mechanical estimate)
```

| Part | Symbol | What it is | Where it comes from |
|---|---|---|---|
| Statistical | σ_stat | how well the points pin the peak | the fit's profile interval (9.3), else the fallback's bar |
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

The fit is **within a night**. On an SCT the absolute focuser count moves between nights (the mirror knob, the diagonal, a new adapter), so only two sweeps of the same night, at least 1 C apart, make a slope; each night keeps its own offset. Pooling nights is what made it ask for 2,947 steps per degree on 2026-12-12. It needs 6 points, 2 nights that each changed temperature, and 2 C inside one night before the keeper may use it. Emulator sweeps are left out. `RadukCapture.exe --tool focus_replay <logs>\focus_history.jsonl --temp` prints the fit for every target.

### 14.1 The fit, in symbols

```
pairs (i, j) within one night with |T_j − T_i| ≥ 1 °C (the EAF reads whole degrees)
slope k = median of (x_j − x_i) / (T_j − T_i)           (Theil-Sen)
night offset c_n = median over the night of (x − k T)
scatter = 1.4826 · median |x − (c_n + k T)|
confident when ≥ 6 points, ≥ 2 nights with a pair, ≥ 2 °C inside one night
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

**On the main view** (174.7): `core/FocusHud.h` builds four lines from the window's own history, model and newest run (focus and trend; the last run's age, best position, R² and verdict; the temperature change since it and the model's steps; focuser and air °C/°F with tube minus air), and `PreviewRenderer::DrawFocusHud` draws them at the top left, right of the direction rose when it shows. "Since AF" is measured from this session's last run, else the newest run on record when it is under 12 hours old.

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

Per frame, with t the time into the run and x the mirror's position:

```
true focus      x_f(t) = F₀ + v·t                                  (thermal drift)
seeing          z: AR(1) at 30 Hz with correlation time τ, unit variance
                q = q̄ · exp(σ_ln z − σ_ln²/2)                       (blur, in units of the half width², mean q̄)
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

### 15.2 What it says (2026-12-13)

600 trials a row on the same draws, seed 20261213. **Success**: ended within
half a true zone of true focus. **False success**: claimed a good fit and
ended more than half a zone off. **Coverage**: the share of runs whose true
error lies inside the reported 1σ and 2σ bars (an honest bar gives 68% and
95%). Errors are in true zones. Times include the coarse sweep.

| Row | Success | Median error | 95th pct | False success | Coverage 1σ / 2σ | Time |
|---|---|---|---|---|---|---|
| OLD fine pass (161.4: span from the coarse curve, one 20-frame burst, log parabola, bootstrap bar) | 91.0% | 0.20 | 0.63 | 9.0% | 7.8 / 14.3% | 26 s |
| OLD fit, span capped at 4 to 8 zones | 91.3% | 0.19 | 0.60 | 8.7% | 9.8 / 20.0% | 26 s |
| 198 fit (weighted Huber parabola through 1/score), capped | 72.2% | 0.34 | 0.87 | 27.8% | 19.7 / 36.8% | 32 s |
| **NEW** (capped, 4 batches 0.25 s apart, asymmetric fit with profiled shape, confidence gate) | **96.5%** | **0.13** | **0.47** | **3.2%** | **60.3 / 81.7%** | 32 s |
| NEW, one burst instead of batches | 95.5% | 0.13 | 0.49 | 3.2% | 61.3 / 84.3% | 26 s |
| NEW, batches 1 s apart | 96.2% | 0.15 | 0.46 | 3.6% | 59.8 / 84.1% | 50 s |
| NEW, median instead of 75th percentile | 95.8% | 0.13 | 0.47 | 3.4% | 63.2 / 84.2% | 32 s |
| NEW, 9 points instead of 7 | 95.5% | 0.15 | 0.49 | 4.1% | 52.0 / 76.5% | 40 s |
| REFINE (default), one burst | 83.2% | 0.23 | 1.25 | 12.1% | 24.3 / 42.6% | 16 s |
| REFINE, 4 batches | 82.0% | 0.24 | 1.29 | 12.9% | 23.9 / 41.1% | 31 s |
| REFINE, 7 probes, asymmetric fit (`AutofocusRefineFit=asymmetric`) | 87.5% | 0.20 | 0.66 | 12.2% | 59.0 / 79.4% | 23 s |

A second seed (7) agrees to within 2 points on every row (NEW 95.8%, OLD
88.8%, 198 fit 69.3%, REFINE 83.3%, REFINE asymmetric 88.0%).

**With drift and focuser scatter switched off** (`AF_MC_OFF=drift,rep`), NEW
succeeds 99.2% of the time with 2σ coverage 90.0%, while OLD reaches 92.0% with
coverage 12.8%. So most of NEW's remaining misses and most of its coverage gap
come from the two things its statistical bar does not include: the mirror
moving during the pass and the focuser not landing where it was told. That is
why the mechanical part of the error is kept separate (section 10).

**With the curve's shape fixed** (`AF_MC_POWER`, 600 trials each, before the
batch rows were rerun):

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
  success from about 91% to about 96%, halve the 95th-percentile error, cut
  false successes from about 9% to about 3%, and make the error bar cover the
  truth six times as often.
- **Kept, but not earned in this model:** batches. One burst does about as
  well here (95.5% against 96.5%), because the sky model's correlation times
  are mostly short against a point's time. Batches cost nothing extra on the
  sky (the gap is spent waiting for frames that come anyway) and protect
  against long correlation times, so they stay at 4; item 58 compares.
- **Not adopted:** the 198 parabola through 1/score for the fine pass (72%:
  the floor and the asymmetry pull its vertex toward the wide side), the median
  in place of the 75th percentile (no better here; the median is logged
  beside it so the sky can decide), and 9 points (slower, no better).
- **REFINE** with its default parabola is the weakest row (82 to 83%, a 95th
  percentile above a zone). Seven probes and the asymmetric fit raise it to
  about 88%; that is now an option, `AutofocusRefineFit=asymmetric`, off until
  item 82 compares the two on the sky.

The gates the build enforces: NEW succeeds at least as often as OLD; its 95th
percentile is no worse; under 10% of its confident claims are more than half a
zone off; its 2σ coverage is at least 60% and at least three times OLD's.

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
| Focuser repeatability | not known | — | item 58 (five runs: σ_mech² ≈ var(x̂) − mean(σ²)) |
| Knob slack | 3,891 (sweep, 2026-12-05) or about 10,000 (hand count, 2026-12-06) | measured, disagreeing | item 78 |
| Overshoot exceeds the slack | max(1,500, 3B) | estimated | item 78 |
| Regression threshold | 0.90 of the start | judgement | item 58 (`AutofocusVerifyAlways=1` once) |
| REFINE's default fit | parabola through 1/score | simulated (83%) | item 82 (`AutofocusRefineFit=asymmetric` against it) |
| Thermal slope | fitted, about 40 to 50 steps per °C expected | derived (order of magnitude) | item 83 |
| A run's curve fit is poor below R² 0.8 | 0.8 | judgement (recorded and synthetic sweeps) | item 102 |

Item numbers are those of the
[clear-night checklist](https://github.com/Maligzar/RadukCapture/blob/master/docs/CLEAR-NIGHT-CHECKLIST.md).

---

## 17. Open problems

These are the questions we would most like help with.

1. **What does a planet's edge-metric curve really look like?** The fit
   assumes f + A(1 + u²)^(−p) with separate widths each side. Saturn's rings,
   Jupiter's belts and the Moon's terminator weight edges and points
   differently, and the seeing disc is not a Gaussian. A library of measured
   curves (the fine pass logs every point, section 18) would settle it.
2. **How correlated are consecutive frames?** n_eff depends on the seeing's
   correlation time at 30 frames a second, which we have not measured. The
   batch-means bar assumes batches 0.25 s apart are nearly independent.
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
[AF] Step 1/22 (out)  pos=163500  sharp=48.7%  (4 samples, 4 distinct, centroid 4/4 ok, peak 120-120)
...
[AF] Step 22/22 (back)  pos=163500  sharp=50.3%  (4 samples, 4 distinct, centroid 4/4 ok, peak 120-120)
[AF] Out-and-back means: 163500=49.47 164100=62.17 164700=82.36 165300=110.37 165900=152.59 166500=200.91 167100=237.78 167700=231.67 168300=184.52 168900=136.72 169500=99.99
[AF] Direction fits: outward=167315 inward=167314 averaged=167315 (-1: no peak)
[AF] Backlash measured on this sweep: 2 steps (outward peak minus inward); in use: 0. Set FocuserBacklashSteps in rig.ini once several sweeps agree.
[AF] Sweep check (used only with a faded start): out/back median ratio 1.01, spread 79%
[AF] Peak-window fit: pos=167315 from samples 166500/167100/167700 (200.9%, 237.8%, 231.7%)
[AF] Coarse cross-check: HFD^2 over all 11 points puts focus at 167347; the peak-window fit says 167315 (-32)
[AF] Fine span 600 steps from the coarse curve, held to 528 (4 to 8 focus zones of 66)
[AF] Fine pass: 7 points across 528 steps round 167315, visited centre-out, each approached outward, 20 frames a point, edge metric at the 75th percentile
[AF] Fine 1/7  pos=167315  edge=60.3845  median=58.0739  (25 frames, 4 batches)
[AF] Fine 2/7  pos=167403  edge=34.2342  median=33.3148  (24 frames, 4 batches)
[AF] Fine 3/7  pos=167227  edge=32.2154  median=31.2171  (25 frames, 4 batches)
[AF] Fine 4/7  pos=167139  edge=12.8162  median=12.3641  (25 frames, 4 batches)
[AF] Fine 5/7  pos=167491  edge=17.4014  median=17.0616  (25 frames, 4 batches)
[AF] Fine 6/7  pos=167579  edge=10.6136  median=10.2327  (26 frames, 4 batches)
[AF] Fine 7/7  pos=167051  edge=7.6566  median=7.3921  (25 frames, 4 batches)
[AF] Fine pass repeat check: centre 60.3845 first, 60.6763 last (x1.00), steady
[AF] Fine point pos=167315  score=60.3845 +/- 0.5838 (from the batches)  median=58.0739  25 frames
...
[AF] Fine fit: 167301 +/- 6 steps, asymmetric Lorentzian (7 points; widths 78 below, 113 above, shape exponent 1.0, floor 2.464; the +/- is the profile likelihood of the peak, statistical only)
[AF] Fine pass: 167301 (coarse 167315, -14)
[AF] Error, in three parts: statistical +/-6 steps; mechanical not measured (rig.ini FocuserRepeatSteps); calibration 4.06 um a step +/-17% (mechanical estimate)
```

The emulator's curve is sharper and steadier than the sky's, so this is a
format example, not a performance claim.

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

### Parameters (rig.ini)

| Key | Default | Section |
|---|---|---|
| `AutofocusMode` | refine | 4 |
| `AutofocusRefineFit` | parabola (`asymmetric`: 7 probes, the fit of 9.3) | 9.4 |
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
- **2026-12-13**: one µm-a-step figure (the old 2,000 steps per mm retired),
  the zone-based span, batches, the asymmetric fit with a profiled shape and
  its confidence gate, the three-part error, the A/B option at 0.90, the Monte
  Carlo harness, and this page.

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
