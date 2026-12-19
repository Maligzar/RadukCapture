#pragma once
// ============================================================
// FocusPreset.h -- 2026-12-12: the exposure autofocus focuses at
//
// The owner, 2026-12-12: "Exposure should be dialed in first. Not
// refined. Simply set to the best parameters for the planet. When auto
// focus is used, exposure is set to the standard for that planet based on
// historical and industry noted best practices. Then focus is dialed in."
//
// Until now AUTO FOCUS turned auto-exposure on and waited up to 20 s for
// it to settle. On 2026-12-11 (REPORT 20261211_191603) it had not settled
// when the 20 s ran out, the brightness halved part way through REFINE,
// REFINE refused, and the focuser went back to a number that the knob's
// slack no longer made the same focus. A fixed exposure set before the
// first probe cannot drift.
//
// So for a named body autofocus now sets this exposure and gain, turns
// auto-exposure's hands off, and focuses at it. A target with no preset
// here (a deep-sky object, an unnamed planet) settles AE as before.
//
// 2026-12-12, star focus (the owner chose it after the planets): the Star
// profile has a preset too, its own 1 ms at gain 150, which puts a
// magnitude 1-2 star's core at about 20-40% of full scale on this f/10
// rig, the profile's histogram aim, so the core never clips while HFD is
// measured. That figure is an estimate from photon counts, not a
// measurement; it is marked so. A fainter star wants FocusPresets=Star:..
// and a brighter one may clip. The fine pass on a star scores its
// half-flux diameter, not the edge metric (app/AutofocusFeed.h).
//
// Each preset sits inside the target's automation range (TargetRanges.h),
// which is where the sources are: BAA Winchester Weekend 2025 (Jupiter,
// 10 ms at f/20 with 2.9 um pixels, about 5 ms on this f/10 rig with
// 2.0 um pixels), Sky at Night (Uranus and Neptune at 10-20 ms with high
// gain; Saturn dimmer than Jupiter, so longer; Mars may need gain), and
// ZWO's ASI678MC data (HCG from gain 182). Where a figure is scaled from a
// source rather than taken from it, the basis says so. Gain is in ZWO
// units of 0.1 dB, so 50 more is about 1.8 times the signal.
//
// The rig.ini key FocusPresets overrides any of them, as
//   FocusPresets=Jupiter:5:300,Saturn:12:350
// (name:milliseconds:gain, comma separated). An override is still held
// inside the target's range, and the log says when it was.
// UNVERIFIED(item 96): each planet's focus preset gives a disc bright enough to focus on and short of clipping
// ============================================================

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "TargetRanges.h"

namespace raduk::profiles {

struct FocusPreset {
    bool        known = false;
    double      exposureMs = 0.0;
    int         gain = 0;
    std::string basis;     // where the figure came from
    std::string note;      // an override, or a value held to the range
};

namespace detail {
inline std::string Lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}
}  // namespace detail

// The built-in figure for a body, by profile name. Unknown: no preset.
inline FocusPreset BuiltInFocusPreset(const std::string& name) {
    auto P = [](double ms, int g, const char* why) {
        FocusPreset p; p.known = true; p.exposureMs = ms; p.gain = g; p.basis = why; return p;
    };
    const std::string n = detail::Lower(name);
    if (n == "jupiter") return P(5.0,  300, "10 ms at f/20 with 2.9 um pixels (BAA 2025) is about 5 ms at f/10 with 2.0 um");
    if (n == "saturn")  return P(12.0, 350, "dimmer than Jupiter, so longer frames (Sky at Night); about 4x Jupiter's signal, scaled, not measured");
    if (n == "mars")    return P(4.0,  300, "small and bright near opposition, gain allowed high (Sky at Night); scaled from Jupiter");
    if (n == "venus")   return P(1.0,  100, "brilliant: about a millisecond at low gain, inside its 0.1-5 ms range");
    if (n == "mercury") return P(2.0,  150, "bright and low in twilight, inside its 0.5-8 ms range");
    if (n == "uranus")  return P(15.0, 400, "10-20 ms with high gain (Sky at Night): the middle of it");
    if (n == "neptune") return P(20.0, 450, "10-20 ms with high gain (Sky at Night): the top of it, the dimmest planet");
    if (n == "moon")    return P(2.0,  100, "brilliant extended surface: short frames, low gain");
    // UNVERIFIED(item 97): a magnitude 1-2 star at the Star preset gives an unclipped core that autofocus can measure
    if (n == "star")    return P(1.0,  150, "the Star profile's own setting: a magnitude 1-2 star's core at 20-40% of full scale at f/10, estimated, not measured");
    return FocusPreset{};
}

// rig.ini FocusPresets, for one name. Returns whether the text names it;
// `problem` says what was wrong with an entry for it that could not be read.
inline bool PresetOverride(const std::string& text, const std::string& name,
                           double& ms, int& gain, std::string& problem) {
    const std::string want = detail::Lower(detail::Trim(name));
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find(',', start);
        if (end == std::string::npos) end = text.size();
        const std::string entry = detail::Trim(text.substr(start, end - start));
        start = end + 1;
        if (entry.empty()) continue;
        const size_t c1 = entry.find(':');
        if (c1 == std::string::npos) continue;
        if (detail::Lower(detail::Trim(entry.substr(0, c1))) != want) continue;
        const size_t c2 = entry.find(':', c1 + 1);
        if (c2 == std::string::npos) { problem = "'" + entry + "' needs name:ms:gain"; return false; }
        const std::string sMs = detail::Trim(entry.substr(c1 + 1, c2 - c1 - 1));
        const std::string sG  = detail::Trim(entry.substr(c2 + 1));
        char* e1 = nullptr; char* e2 = nullptr;
        const double m = std::strtod(sMs.c_str(), &e1);
        const long   g = std::strtol(sG.c_str(), &e2, 10);
        if (sMs.empty() || sG.empty() || *e1 || *e2 || !(m > 0.0) || g < 0) {
            problem = "'" + entry + "' is not name:ms:gain with a positive time";
            return false;
        }
        ms = m; gain = (int)g;
        return true;
    }
    return false;
}

// The exposure autofocus uses for this profile: rig.ini's override, else
// the built-in figure, held inside the target's range either way.
inline FocusPreset FocusPresetFor(const std::string& name, const std::string& targetType,
                                  const std::string& overrides) {
    FocusPreset p = BuiltInFocusPreset(name);
    // 2026-12-12: any star profile, whatever its name, takes the Star
    // preset and the Star override unless it has its own.
    if (!p.known && targetType == "star") p = BuiltInFocusPreset("star");
    double ms = 0.0; int g = 0; std::string problem;
    bool over = PresetOverride(overrides, name, ms, g, problem);
    if (!over && problem.empty() && targetType == "star" && detail::Lower(name) != "star")
        over = PresetOverride(overrides, "Star", ms, g, problem);
    if (over) {
        p.known = true; p.exposureMs = ms; p.gain = g;
        p.basis = "FocusPresets in rig.ini";
    } else if (!problem.empty()) {
        p.note = "FocusPresets " + problem + ": the built-in figure is used";
    }
    if (!p.known) return p;
    const TargetRange r = RangeFor(name, targetType);
    if (r.known) {
        const double ms0 = p.exposureMs; const int g0 = p.gain;
        p.exposureMs = (std::min)((std::max)(p.exposureMs, r.expMinMs), r.expMaxMs);
        p.gain       = (std::min)((std::max)(p.gain, r.gainMin), r.gainMax);
        if (p.exposureMs != ms0 || p.gain != g0) {
            char b[200];
            std::snprintf(b, sizeof(b), "%.3g ms gain %d held to the target's range %.3g-%.3g ms, gain %d-%d",
                          ms0, g0, r.expMinMs, r.expMaxMs, r.gainMin, r.gainMax);
            p.note = p.note.empty() ? std::string(b) : p.note + "; " + b;
        }
    }
    return p;
}

// ── 2026-12-19: the standard fitted to tonight's light ─────────
// On 2026-12-17 (REPORT 20261218_061347) Jupiter's runs were at 2 ms,
// gain 300, with the disc's peak at 200 of 255. AUTO FOCUS set the
// standard 5 ms at the same gain, 2.5 times the light: about 500, far
// past clipping. The owner: autofocus "is still causing auto exposure to
// blow out the exposures". A published standard is for someone else's
// sky, scope and camera; the frames on screen are this rig's.
//
// So before the standard goes on, the target's highlight at the exposure
// and gain in use now predicts its highlight at the standard (signal is
// linear in exposure, and gain is in ZWO's 0.1 dB, a factor of
// 10^(dGain/200)). A prediction past kFitCeilingDN shortens the standard
// until it lands at kFitAimDN; gain is not touched. A standard that fits
// is used as it is: this only ever lowers the light, never raises it.
// When the target is clipped now, its real highlight is unknown, nothing
// can be predicted, and the check after the standard is on decides
// (app/AutofocusController.h).
// UNVERIFIED(item 136): fitting Jupiter's standard from the frames on screen leaves the focusing disc unclipped
inline constexpr double kFitCeilingDN = 230.0;   // 90% of full scale
inline constexpr double kFitAimDN     = 180.0;   // 70%: room for seeing's bright moments
inline constexpr double kFitClipPct   = 1.0;     // as AfReadiness.h's kAfMaxClipPct
inline constexpr double kFitMinMs     = 0.05;    // a floor no camera here goes under

struct LightNow {
    bool   measured = false;    // a target found in a recent frame
    double highlightDN = 0.0;   // its highlight, 0-255
    double clipPct = 0.0;       // share of its pixels clipped
    double exposureMs = 0.0;    // the camera's exposure for that frame
    int    gain = 0;
};

struct FittedExposure {
    double exposureMs = 0.0;
    int    gain = 0;
    bool   lowered = false;
    double predictedDN = -1.0;  // at the standard; -1 when it could not be predicted
    std::string note;           // what was decided, for the log
};

// The highlight `light` predicts at (ms, gain); -1 when it cannot.
inline double PredictHighlight(const LightNow& light, double ms, int gain) {
    if (!light.measured || !(light.exposureMs > 0) || !(light.highlightDN > 0) || !(ms > 0)) return -1.0;
    if (light.clipPct > kFitClipPct || light.highlightDN >= 250.0) return -1.0;   // the true peak is hidden
    return light.highlightDN * (ms / light.exposureMs) * std::pow(10.0, (gain - light.gain) / 200.0);
}

inline FittedExposure FitToLight(double ms, int gain, const LightNow& light) {
    FittedExposure f;
    f.exposureMs = ms;
    f.gain = gain;
    char b[240];
    if (!light.measured) { f.note = "no target measured before it: checked once it is on"; return f; }
    f.predictedDN = PredictHighlight(light, ms, gain);
    if (f.predictedDN < 0) {
        std::snprintf(b, sizeof b, "the target is clipped now (%.0f%% at %.3g ms, gain %d): checked once it is on",
                      light.clipPct, light.exposureMs, light.gain);
        f.note = b;
        return f;
    }
    if (f.predictedDN <= kFitCeilingDN) {
        std::snprintf(b, sizeof b, "fits: peak about %.0f of 255 predicted from %.0f at %.3g ms, gain %d",
                      f.predictedDN, light.highlightDN, light.exposureMs, light.gain);
        f.note = b;
        return f;
    }
    f.exposureMs = (std::max)(kFitMinMs, ms * kFitAimDN / f.predictedDN);
    f.lowered = true;
    std::snprintf(b, sizeof b, "would clip (peak about %.0f of 255, from %.0f at %.3g ms, gain %d): %.3g ms instead",
                  f.predictedDN, light.highlightDN, light.exposureMs, light.gain, f.exposureMs);
    f.note = b;
    return f;
}

}  // namespace raduk::profiles
