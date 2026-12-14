#pragma once
// ============================================================
// FocusOptics.h -- one focuser step, in optical units (pure)
//
// 2026-12-13. Until today two figures for "what one EAF step does"
// lived in the code and disagreed by a factor of eight:
//
//   CameraEmulator.h / AutofocusRoutine.h  "~2,000 steps per mm", about
//       0.5 um of focal-plane travel a step. No derivation was ever
//       written down for it.
//   FocusRefine.h                          26 x 0.9 mm / 5,760, about
//       4.06 um a step, derived below.
//
// The owner confirmed (2026-12-13) that the EAF is mounted directly on
// the 8SE's focus knob and turns it, with no reduction gearing. With
// direct drive the chain below has no free factor that could make the
// 0.5 um figure true, so this header holds the one figure and every user
// (the emulator's blur, REFINE's zone, the wiki) derives from it.
//
// The chain, each link labelled:
//
//   1. EAF steps per knob turn: 5,760.                       [SOURCED]
//      ZWO's specification; forum measurements read 5,720 to 5,775.
//   2. Knob thread pitch: 0.75 to 1.06 mm, 0.90 taken.       [ESTIMATED]
//      Owner reports and forum teardowns of Celestron SCT focusers.
//      This is the largest uncertainty in the chain (+/-17%).
//   3. Mirror travel per step = pitch / 5,760:
//      0.90 mm / 5,760 = 0.156 um.                           [DERIVED]
//   4. Focal-plane travel per unit of mirror travel: m^2 + 1, where m is
//      the secondary's magnification (system focal length over primary
//      focal length). For a moving-primary Cassegrain with a fixed
//      secondary, moving the primary by dz moves the final image by
//      (m^2 + 1) dz to first order. The 8SE: f/10 system, f/2 primary,
//      m = 5, gain = 26.                                     [DERIVED]
//      ("26" is first order. The true gain varies a few percent with the
//      back focus actually in use; CALIBRATE FOCUS measures the product.)
//   5. Focal-plane travel per step = 26 x 0.156 um = 4.06 um, range
//      3.39 to 4.78 um over the pitch's range.               [DERIVED]
//
// The depth of focus (critical focus zone) the code works against:
//
//   CFZ_full = 4.88 lambda N^2      (+/-2.44 lambda N^2 about focus)
//
// This is the quarter-wave (Rayleigh) tolerance for a perfect, unobstructed
// aperture: a longitudinal defocus dz gives a peak-to-valley wavefront
// error of dz / (8 N^2), and setting that to lambda/4 gives
// dz = +/-2 lambda N^2; 2.44 lambda N^2 is the common astronomical form,
// which ties the half-depth to the Airy radius times N (1.22 lambda N x 2N).
// ChatGPT's 2026-12-13 review used 4 lambda N^2, which is the stricter
// +/-2 lambda N^2 version of the same tolerance. Neither is wrong; the code
// uses 4.88 and every log line names its source. At lambda = 0.55 um and
// f/10: 268 um, which is 66 steps at 4.06 um a step (56 to 79 over the
// pitch's range). The calibration figure, when it exists, overrides this.
//
// What CALIBRATE FOCUS measures and this cannot: the product of links 2
// and 4 on this rig (clear-night item 59). Until then this is an estimate
// stated to two significant figures.
// ============================================================

namespace raduk::core::optics {

inline constexpr double kEafStepsPerTurn  = 5760.0;   // [SOURCED] ZWO EAF
inline constexpr double kKnobPitchMm      = 0.90;     // [ESTIMATED] mid of the range
inline constexpr double kKnobPitchMinMm   = 0.75;
inline constexpr double kKnobPitchMaxMm   = 1.06;
inline constexpr double kSecondaryMag     = 5.0;      // f/10 system over an f/2 primary
inline constexpr double kFocalRatio       = 10.0;     // 8SE native
inline constexpr double kApertureMm       = 203.2;    // 8 inches
inline constexpr double kFocalLengthMm    = kApertureMm * kFocalRatio;   // 2,032 mm
inline constexpr double kWavelengthUm     = 0.55;     // visual peak, the zone's reference

// Link 4: focal-plane travel per unit of primary-mirror travel.
inline constexpr double FocalPlaneGain(double m = kSecondaryMag) { return m * m + 1.0; }

// Link 5: focal-plane travel per EAF step, micrometres.
inline constexpr double UmPerStep(double pitchMm = kKnobPitchMm, double m = kSecondaryMag,
                                  double stepsPerTurn = kEafStepsPerTurn) {
    return FocalPlaneGain(m) * pitchMm * 1000.0 / stepsPerTurn;
}
inline constexpr double kUmPerStep    = UmPerStep();                    // 4.06
inline constexpr double kUmPerStepMin = UmPerStep(kKnobPitchMinMm);     // 3.39
inline constexpr double kUmPerStepMax = UmPerStep(kKnobPitchMaxMm);     // 4.78
// Its relative uncertainty, half the range over the nominal: the
// calibration part of the three-part error budget until a measured
// figure replaces it.
inline constexpr double kUmPerStepRelSigma = 0.5 * (kUmPerStepMax - kUmPerStepMin) / kUmPerStep;   // ~0.17

// The full critical focus zone, micrometres: 4.88 lambda N^2.
inline constexpr double kCfzCoeff = 4.88;
inline constexpr double CriticalZoneUm(double focalRatio = kFocalRatio, double wavelengthUm = kWavelengthUm) {
    return focalRatio > 0 ? kCfzCoeff * wavelengthUm * focalRatio * focalRatio : 0.0;
}

// Geometric blur: a defocus of dz (focal plane) spreads a point into a
// disc of diameter dz / N at the sensor (the pupil's image; the central
// obstruction makes it an annulus of the same outer diameter).
inline constexpr double BlurDiameterUm(double defocusUm, double focalRatio = kFocalRatio) {
    return focalRatio > 0 ? defocusUm / focalRatio : 0.0;
}

// The same blur as an angle on the sky, arcseconds, for a defocus of one
// step: what the emulator needs (its plate scale is not the rig's).
// angle = blur / focal length, in radians, times 206,265.
inline constexpr double BlurArcsecPerStep(double umPerStep = kUmPerStep,
                                          double focalRatio = kFocalRatio,
                                          double focalLengthMm = kFocalLengthMm) {
    return BlurDiameterUm(umPerStep, focalRatio) * 1e-3 / focalLengthMm * 206265.0;
}

}  // namespace raduk::core::optics
