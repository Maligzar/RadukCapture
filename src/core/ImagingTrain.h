#pragma once
// ============================================================
//  ImagingTrain.h -- phase 149.0: one description of the camera and optics
//
//  The plate scale was a typed figure (0.203"/px in rig.ini and in a dozen
//  comments), the sensor was 3840x2160 in five places, and the camera was
//  "ZWO ASI678MC" in seven. Phase 149's first rule is that none of that is
//  written in code: it comes from the camera (CameraInfo) and the rig's
//  optics, so the next ZWO camera, or a Barlow, changes it everywhere.
//
//    nominal scale = 206.264806 x pixel um / (focal length mm x reducer)
//
//  A plate scale measured on the sky (clear-night item 3; phase 155.3 will
//  write it from agreeing solves) overrides the nominal one when set.
//  The field of view follows from the scale and the sensor.
//
//  2026-12-14, the focal length is set once per optical train (the
//  owner's design: "set focal length and leave it to avoid unintended
//  consequences ... it should never change until more is added to the
//  train like a Barlow or adc"). An SCT's focal length moves with back
//  focus, so 2032 mm is the design figure, not this train's. The working
//  focal length is, in this order:
//    1. the owner's own figure (FocalLengthOverrideMm), until he clears it;
//    2. the one set for this train from a previous session's Jupiter SERs
//       (FocalLengthCalibration.h), when that measurement differed from
//       nominal by more than its own uncertainty allows;
//    3. the nominal FocalLengthMm x FocalReducer.
//  It is set once and then left: a new measurement is taken only when the
//  train's key (telescope, camera, adapter and other optics, reducer or
//  Barlow, ADC) changes. FocalLine() says which figure is in use.
//
//  The camera's description is remembered in rig.ini, so start-up and the
//  emulator have figures with no camera connected. Its first-run default
//  is this rig's camera, as a configured default, not a code assumption.
//
//  Pure: tests/imaging_train.cpp.
// ============================================================

#include <cmath>
#include <cstdio>
#include <string>

namespace raduk::core {

struct ImagingTrain {
    std::string camera;            // CameraInfo.name
    std::string telescope;         // rig.ini TelescopeName
    int    sensorW = 0, sensorH = 0;
    double pixelUm = 0.0;
    bool   color = true;
    double focalMm = 0.0;          // rig.ini FocalLengthMm
    double reducer = 1.0;          // rig.ini FocalReducer: 0.63 reducer, 2.0 Barlow
    double measuredArcsecPx = 0.0; // rig.ini PlateScaleMeasuredArcsecPx; 0 = not measured

    // 2026-12-14: the working focal length (see the top).
    std::string trainKey;          // this train, from RigConfig::TrainKey()
    double overrideFocalMm = 0.0;  // rig.ini FocalLengthOverrideMm; 0 = none
    // The focal length set for a train (rig.ini FocalLengthSet*).
    std::string setKey;            // the train it was set for; empty = never set
    bool   setAdopted = false;     // true: the measurement is used; false: nominal was kept
    double setMeasuredMm = 0.0;    // what was measured, 0 = nothing could be
    double setSigmaMm = 0.0;       // its 1 sigma
    std::string setWhen;           // "2026-12-12 10:36 UTC", the runs' middle
    std::string setFrom;           // "3 Jupiter SERs from 2026-12-12"

    enum class FocalFrom { Override, Measured, Nominal, Unknown };

    static constexpr double kFlagPct = 3.0;   // a figure this far from nominal is flagged

    double NominalFocalMm() const { return focalMm * (reducer > 0 ? reducer : 1.0); }

    bool SetForThisTrain() const { return !setKey.empty() && setKey == trainKey; }
    // No focal length has been set for this train yet.
    bool CalibrationDue() const { return !SetForThisTrain(); }

    FocalFrom FocalSource() const {
        if (overrideFocalMm > 0) return FocalFrom::Override;
        if (SetForThisTrain() && setAdopted && setMeasuredMm > 0) return FocalFrom::Measured;
        return NominalFocalMm() > 0 ? FocalFrom::Nominal : FocalFrom::Unknown;
    }
    // The working focal length, mm.
    double EffectiveFocalMm() const {
        switch (FocalSource()) {
            case FocalFrom::Override: return overrideFocalMm;
            case FocalFrom::Measured: return setMeasuredMm;
            default:                  return NominalFocalMm();
        }
    }
    // A word for the log and the records: which focal length is in use.
    const char* FocalSourceWord() const {
        switch (FocalSource()) {
            case FocalFrom::Override: return "your setting";
            case FocalFrom::Measured: return "measured on Jupiter";
            case FocalFrom::Nominal:  return "nominal";
            default:                  return "unknown";
        }
    }
    // Percent from nominal, signed; 0 when either is missing.
    double PctFromNominal(double f) const {
        const double n = NominalFocalMm();
        return (n > 0 && f > 0) ? 100.0 * (f / n - 1.0) : 0.0;
    }
    // The figure in use, and where it came from, in one line:
    //   "2086 mm, measured on Jupiter (3 Jupiter SERs from 2026-12-12), +/- 20 mm; nominal 2032 mm, +2.7%"
    //   "2032 mm, nominal; Jupiter measured 2086 +/- 60 mm (3 Jupiter SERs from 2026-12-12), not enough to tell them apart"
    //   "2032 mm, nominal; set from the next Jupiter session with this train"
    std::string FocalLine() const {
        const double f = EffectiveFocalMm();
        if (!(f > 0)) return "unknown";
        char b[400];
        const double pct = PctFromNominal(f);
        const char* flag = std::fabs(pct) > kFlagPct ? " CHECK IT." : "";
        const std::string from = setFrom.empty() ? std::string("a previous session") : setFrom;
        switch (FocalSource()) {
            case FocalFrom::Override:
                snprintf(b, sizeof(b), "%.0f mm, your setting; nominal %.0f mm, %+.1f%%.%s", f, NominalFocalMm(), pct, flag);
                break;
            case FocalFrom::Measured:
                snprintf(b, sizeof(b), "%.0f mm, measured on Jupiter (%s), +/- %.0f mm; nominal %.0f mm, %+.1f%%.%s",
                         f, from.c_str(), setSigmaMm, NominalFocalMm(), pct, flag);
                break;
            default:
                if (SetForThisTrain() && setMeasuredMm > 0)
                    snprintf(b, sizeof(b), "%.0f mm, nominal; Jupiter measured %.0f +/- %.0f mm (%s), not enough to tell them apart.",
                             f, setMeasuredMm, setSigmaMm, from.c_str());
                else if (SetForThisTrain())
                    snprintf(b, sizeof(b), "%.0f mm, nominal; %s could not be measured.", f, from.c_str());
                else
                    snprintf(b, sizeof(b), "%.0f mm, nominal; to be set from the next Jupiter session with this train.", f);
        }
        return b;
    }

    // UNVERIFIED(item 3): plate-solve one frame and compare the solved scale with this derived figure
    double NominalArcsecPx() const {
        const double f = NominalFocalMm();
        return (pixelUm > 0 && f > 0) ? 206.264806 * pixelUm / f : 0.0;
    }
    // A plate scale measured on the sky still wins (it measures the scale
    // itself); otherwise the scale follows the working focal length.
    double ArcsecPx() const {
        if (measuredArcsecPx > 0) return measuredArcsecPx;
        const double f = EffectiveFocalMm();
        return (pixelUm > 0 && f > 0) ? 206.264806 * pixelUm / f : 0.0;
    }
    const char* ScaleSource() const {
        if (measuredArcsecPx > 0) return "measured";
        if (pixelUm > 0 && FocalSource() == FocalFrom::Override) return "from your focal length";
        if (pixelUm > 0 && FocalSource() == FocalFrom::Measured) return "from the focal length measured on Jupiter";
        return NominalArcsecPx() > 0 ? "derived from the camera and focal length" : "unknown";
    }

    double FovWidthDeg(int w = 0) const  { return (w > 0 ? w : sensorW) * ArcsecPx() / 3600.0; }
    double FovHeightDeg(int h = 0) const { return (h > 0 ? h : sensorH) * ArcsecPx() / 3600.0; }
    double FovDiagDeg() const {
        const double a = FovWidthDeg(), b = FovHeightDeg();
        return std::sqrt(a * a + b * b);
    }
    double FocalRatio(double apertureMm) const {
        return apertureMm > 0 ? EffectiveFocalMm() / apertureMm : 0.0;
    }

    // "Celestron 8SE  .  ZWO ASI678MC" for the audience screen.
    std::string RigLine() const {
        if (telescope.empty()) return camera;
        if (camera.empty()) return telescope;
        return telescope + "  \xc2\xb7  " + camera;
    }
    // One line for the log.
    std::string Describe() const {
        char b[400];
        snprintf(b, sizeof(b), "%s, %dx%d, %.2f um, %s; %.0f mm x %.2f, working %.0f mm (%s); %.3f\"/px (%s); field %.3f x %.3f deg",
                 camera.empty() ? "camera unknown" : camera.c_str(), sensorW, sensorH, pixelUm,
                 color ? "colour" : "mono", focalMm, reducer, EffectiveFocalMm(), FocalSourceWord(),
                 ArcsecPx(), ScaleSource(), FovWidthDeg(), FovHeightDeg());
        return b;
    }
};

}  // namespace raduk::core
