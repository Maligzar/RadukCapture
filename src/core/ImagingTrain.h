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
//  2026-12-14, auto focal length: an SCT's focal length moves with back
//  focus, so 2032 mm is the design figure, not this train's. The working
//  focal length is, in this order:
//    1. the owner's own figure (FocalLengthOverrideMm), which stands until
//       he clears it;
//    2. one implied by a plate scale measured on the sky;
//    3. one measured on Jupiter's disc (DiscFocalLength.h), when it is
//       good to 1% and was measured with the same reducer or Barlow;
//    4. the nominal FocalLengthMm x FocalReducer.
//  The scale, the field, the focal ratio (and with it the autofocus zone)
//  and the records all follow the working figure; FocalLine() says which
//  one it is, so it is never in use without being shown.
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
    double overrideFocalMm = 0.0;  // rig.ini FocalLengthOverrideMm; 0 = none
    double discFocalMm = 0.0;      // rig.ini FocalLengthMeasuredMm; 0 = not measured
    double discSigmaMm = 0.0;      // FocalLengthMeasuredSigmaMm, 1 sigma
    double discReducer = 1.0;      // FocalLengthMeasuredReducer: the reducer it was measured with
    std::string discUtc;           // FocalLengthMeasuredUtc, "2026-12-12 10:36 UTC"
    std::string discFrom;          // FocalLengthMeasuredFrom, the SER's file name

    enum class FocalFrom { Override, PlateSolve, Jupiter, Nominal, Unknown };

    static constexpr double kDiscMaxRelSigma = 0.01;   // a disc measurement is used when good to 1%
    static constexpr double kFlagPct = 3.0;            // and flagged when it is this far from nominal

    double NominalFocalMm() const { return focalMm * (reducer > 0 ? reducer : 1.0); }

    // Why the Jupiter measurement is not in use, or empty when it can be.
    std::string DiscUnusedWhy() const {
        if (!(discFocalMm > 0)) return "not measured";
        if (!(discSigmaMm > 0) || discSigmaMm > kDiscMaxRelSigma * discFocalMm) {
            char b[96];
            snprintf(b, sizeof(b), "too uncertain (+/- %.0f mm, more than 1%%)", discSigmaMm);
            return b;
        }
        const double r = reducer > 0 ? reducer : 1.0, dr = discReducer > 0 ? discReducer : 1.0;
        if (std::fabs(r / dr - 1.0) > 0.01) {
            char b[96];
            snprintf(b, sizeof(b), "measured with reducer %.2f, the rig now has %.2f", dr, r);
            return b;
        }
        return {};
    }
    bool DiscUsable() const { return DiscUnusedWhy().empty(); }

    FocalFrom FocalSource() const {
        if (overrideFocalMm > 0) return FocalFrom::Override;
        if (measuredArcsecPx > 0 && pixelUm > 0) return FocalFrom::PlateSolve;
        if (DiscUsable()) return FocalFrom::Jupiter;
        return NominalFocalMm() > 0 ? FocalFrom::Nominal : FocalFrom::Unknown;
    }
    // The working focal length, mm.
    double EffectiveFocalMm() const {
        switch (FocalSource()) {
            case FocalFrom::Override:   return overrideFocalMm;
            case FocalFrom::PlateSolve: return 206.264806 * pixelUm / measuredArcsecPx;
            case FocalFrom::Jupiter:    return discFocalMm;
            default:                    return NominalFocalMm();
        }
    }
    // A word for the log: which focal length a calculation used.
    const char* FocalSourceWord() const {
        switch (FocalSource()) {
            case FocalFrom::Override:   return "your setting";
            case FocalFrom::PlateSolve: return "plate solve";
            case FocalFrom::Jupiter:    return "measured on Jupiter";
            case FocalFrom::Nominal:    return "nominal";
            default:                    return "unknown";
        }
    }
    // Percent from nominal, signed; 0 when either is missing.
    double PctFromNominal(double f) const {
        const double n = NominalFocalMm();
        return (n > 0 && f > 0) ? 100.0 * (f / n - 1.0) : 0.0;
    }
    // The line the rig dialog and the log show:
    // "2071 mm, measured on Jupiter 2026-12-12 10:36 UTC, +/- 9 mm (nominal 2032 mm, +1.9%)"
    std::string FocalLine() const {
        const double f = EffectiveFocalMm();
        if (!(f > 0)) return "unknown";
        char b[320];
        const double pct = PctFromNominal(f);
        const char* flag = std::fabs(pct) > kFlagPct ? "; CHECK IT" : "";
        switch (FocalSource()) {
            case FocalFrom::Override:
                snprintf(b, sizeof(b), "%.0f mm, your setting (nominal %.0f mm, %+.1f%%%s)", f, NominalFocalMm(), pct, flag);
                break;
            case FocalFrom::PlateSolve:
                snprintf(b, sizeof(b), "%.0f mm, from the plate scale measured on the sky (nominal %.0f mm, %+.1f%%%s)",
                         f, NominalFocalMm(), pct, flag);
                break;
            case FocalFrom::Jupiter:
                snprintf(b, sizeof(b), "%.0f mm +/- %.0f, measured on Jupiter %s (nominal %.0f mm, %+.1f%%%s)",
                         f, discSigmaMm, discUtc.empty() ? "" : discUtc.c_str(), NominalFocalMm(), pct, flag);
                break;
            default:
                snprintf(b, sizeof(b), "%.0f mm, nominal (not measured yet)", f);
        }
        return b;
    }

    // UNVERIFIED(item 3): plate-solve one frame and compare the solved scale with this derived figure
    double NominalArcsecPx() const {
        const double f = NominalFocalMm();
        return (pixelUm > 0 && f > 0) ? 206.264806 * pixelUm / f : 0.0;
    }
    double ArcsecPx() const {
        if (overrideFocalMm > 0) return pixelUm > 0 ? 206.264806 * pixelUm / overrideFocalMm : 0.0;
        if (measuredArcsecPx > 0) return measuredArcsecPx;
        const double f = EffectiveFocalMm();
        return (pixelUm > 0 && f > 0) ? 206.264806 * pixelUm / f : 0.0;
    }
    const char* ScaleSource() const {
        if (overrideFocalMm > 0 && pixelUm > 0) return "from your focal length setting";
        if (measuredArcsecPx > 0) return "measured";
        if (FocalSource() == FocalFrom::Jupiter && pixelUm > 0) return "from the focal length measured on Jupiter";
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
