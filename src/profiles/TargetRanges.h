#pragma once
// ============================================================
// TargetRanges.h -- phase 198.0b: every target's exposure and gain range
//
// The owner, 2026-12-06: "Exposure and gain need to stay within limits for
// the object that they are set on. Using the wrong exposure or gain with
// Saturn vs Jupiter vs Uranus will cause critical errors. All viewable
// object types need their own autofocus range based on the type ... Each
// will have a specific gain and exposure bounded range." And: "These
// bounded limits are well known in the field and we should leverage expert
// advice."
//
// These are the bounds AUTOMATION may use: auto-exposure, REFINE and the
// in-run keeper. A profile's own exposure band (phase 140.2) narrows them
// further; it can never widen them, so a saved profile .ini with an old,
// wider band is held inside these. A human setting a value by hand still
// gets a warning, not a clamp (CameraRails' advisory rule).
//
// The rig: 8-inch SCT at f/10 (2032 mm), ZWO ASI678MC (2.0 um pixels,
// 12-bit, read noise 0.6-2.7 e, full well 11.27 ke, HCG from gain 182).
//
// Where the figures come from:
//  - Short exposures freeze the seeing; gain is cheap on a low-noise
//    sensor. BAA, Winchester Weekend 2025, Jupiter imaging: 10 ms frames
//    at f/20 with 2.9 um pixels; 15 ms at high gain gave finer detail than
//    60 ms at low gain over the same accumulated time. At f/10 with 2.0 um
//    pixels each pixel collects about 1.9x the light of f/20 with 2.9 um
//    (4x per unit area, times 0.48 the pixel area), so the same signal
//    arrives in about half the time: ~5 ms for that 10 ms.
//    https://britastro.org/wp-content/uploads/2025/04/BAA-Winchester-Weekend-2025-Jupiter-Imaging.pdf
//  - Uranus and Neptune: "much more reasonable exposures of 10-20msec"
//    with high gain on a modern low-noise camera (Sky at Night).
//    https://skyatnightmagazine.com/astrophotography/astrophoto-tips/how-take-photo-uranus-neptune
//  - Saturn is dimmer than Jupiter, so longer exposures and lower frame
//    rates; Mars may need gain pushed high (Sky at Night).
//    https://www.skyatnightmagazine.com/astrophotography/how-to-photograph-planets
//  - The camera's figures: ZWO ASI678MC product data (HCG at gain 182).
//
// Not sourced, and said so: the GAIN CEILINGS are engineering judgement
// (above about 400 on a 12-bit sensor whose read noise has already
// flattened in HCG, gain mainly costs dynamic range), and the exposure
// figures are scaled to this rig from the sources above, not measured on
// it. Clear-night item 55 (the exposure ladder) is how they get measured.
// UNVERIFIED(item 55): each target's exposure and gain range suits this rig on a real night
// ============================================================

#include <string>

namespace raduk::profiles {

struct TargetRange {
    bool        known = false;
    double      expMinMs = 0.0, expMaxMs = 0.0;
    int         gainMin = 0, gainMax = 570;
    const char* basis = "";
};

// By profile name first (the planets differ by orders of magnitude in
// brightness), then by target type.
inline TargetRange RangeFor(const std::string& name, const std::string& targetType) {
    auto R = [](double a, double b, int g0, int g1, const char* why) {
        TargetRange r; r.known = true; r.expMinMs = a; r.expMaxMs = b; r.gainMin = g0; r.gainMax = g1; r.basis = why;
        return r;
    };
    if (name == "Jupiter") return R(3.0, 12.0, 182, 400, "bright; 10 ms at f/20 (BAA 2025) is ~5 ms here");
    if (name == "Saturn")  return R(6.0, 20.0, 182, 450, "dimmer than Jupiter, longer frames; capped where seeing blurs (BAA 2025)");
    if (name == "Mars")    return R(2.0, 10.0, 182, 450, "small and bright near opposition; gain may go high (Sky at Night)");
    if (name == "Venus")   return R(0.1, 5.0,    0, 300, "brilliant: sub-ms to a few ms, gain below HCG allowed");
    if (name == "Mercury") return R(0.5, 8.0,    0, 350, "bright, low in twilight");
    if (name == "Uranus")  return R(8.0, 30.0, 250, 570, "10-20 ms with high gain (Sky at Night); 30 ms ceiling");
    if (name == "Neptune") return R(10.0, 35.0, 300, 570, "10-20 ms with high gain (Sky at Night); dimmest planet");
    if (name == "Moon")    return R(0.2, 10.0,   0, 300, "brilliant extended surface: short frames, low gain");
    if (targetType == "planet") return R(0.5, 30.0, 0, 570, "a planet with no range of its own");
    if (targetType == "moon")   return R(0.2, 10.0, 0, 300, "the Moon");
    if (targetType == "star")   return R(0.2, 50.0, 0, 450, "a focusing or metrics star: short frames");
    if (targetType == "dso")    return R(1000.0, 300000.0, 0, 400, "deep sky subs, 1 s to 5 min");
    if (targetType == "neo")    return R(10.0, 5000.0, 0, 450, "a moving NEO or comet: frames short enough that it trails little");
    return TargetRange{};   // unknown: no opinion, the hardware rails apply
}

}  // namespace raduk::profiles
