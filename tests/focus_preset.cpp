// ============================================================
//  2026-12-12: the exposure autofocus focuses at (profiles/FocusPreset.h)
//
//    1. All seven viewable planets and the Moon have a preset, each inside
//       its target range; the Star profile has one too (2026-12-12);
//       a deep-sky object has none.
//    2. rig.ini FocusPresets overrides one body, case-insensitive, and a
//       figure outside the range is held to it, with a note.
//    3. A malformed entry is ignored with a note; the built-in stands.
// ============================================================

#include "profiles/FocusPreset.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::profiles;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

int main() {
    printf("Focus presets (2026-12-12)\n");
    const char* bodies[] = {"Mercury", "Venus", "Mars", "Jupiter", "Saturn", "Uranus", "Neptune", "Moon"};
    for (const char* b : bodies) {
        const std::string type = std::string(b) == "Moon" ? "moon" : "planet";
        const FocusPreset p = FocusPresetFor(b, type, "");
        const TargetRange r = RangeFor(b, type);
        char d[120]; std::snprintf(d, sizeof(d), "%.3g ms gain %d", p.exposureMs, p.gain);
        Check(p.known && !p.basis.empty() && p.note.empty() &&
              p.exposureMs >= r.expMinMs && p.exposureMs <= r.expMaxMs &&
              p.gain >= r.gainMin && p.gain <= r.gainMax,
              std::string(b) + ": a preset inside its range, with its basis", d);
    }
    {
        const FocusPreset v = FocusPresetFor("Vega", "star", "");
        Check(v.known && v.exposureMs == 1.0 && v.gain == 150, "any star profile takes the Star preset");
        const FocusPreset vo = FocusPresetFor("Vega", "star", "Star:3:200");
        Check(vo.known && vo.exposureMs == 3.0 && vo.gain == 200, "and the Star override");
        const FocusPreset vn = FocusPresetFor("Vega", "star", "Star:3:200,Vega:2:100");
        Check(vn.known && vn.exposureMs == 2.0 && vn.gain == 100, "its own name's override wins");
    }
    {
        const FocusPreset st = FocusPresetFor("Star", "star", "");
        Check(st.known && st.exposureMs == 1.0 && st.gain == 150 && st.note.empty(),
              "the Star profile: its own 1 ms at gain 150, inside the star range");
        const FocusPreset so = FocusPresetFor("Star", "star", "Star:4:250");
        Check(so.known && so.exposureMs == 4.0 && so.gain == 250, "FocusPresets=Star:4:250 overrides it");
    }
    Check(!FocusPresetFor("M13", "dso", "").known, "a deep-sky object has none");

    FocusPreset j = FocusPresetFor("Jupiter", "planet", "Saturn:15:400, jupiter : 6 : 320");
    Check(j.exposureMs == 6.0 && j.gain == 320 && j.basis == "FocusPresets in rig.ini" && j.note.empty(),
          "an override for one body, any case, spaces allowed");
    FocusPreset s = FocusPresetFor("Saturn", "planet", "Saturn:15:400, jupiter : 6 : 320");
    Check(s.exposureMs == 15.0 && s.gain == 400, "and the other body's own override");
    FocusPreset m = FocusPresetFor("Mars", "planet", "Saturn:15:400");
    Check(m.exposureMs == 4.0 && m.gain == 300, "a body not named keeps its built-in figure");

    FocusPreset far = FocusPresetFor("Saturn", "planet", "Saturn:50:600");
    Check(far.exposureMs == 20.0 && far.gain == 450 && far.note.find("held to the target's range") != std::string::npos,
          "an override outside the range is held to it, and says so", far.note);

    FocusPreset bad = FocusPresetFor("Uranus", "planet", "Uranus:fast:400");
    Check(bad.exposureMs == 15.0 && bad.gain == 400 && bad.note.find("not name:ms:gain") != std::string::npos,
          "a malformed entry: the built-in stands, with a note", bad.note);
    FocusPreset half = FocusPresetFor("Neptune", "planet", "Neptune:20");
    Check(half.known && half.exposureMs == 20.0 && half.note.find("needs name:ms:gain") != std::string::npos,
          "an entry missing its gain: the built-in stands, with a note", half.note);

    // 2026-12-19: the standard fitted to tonight's light (REPORT
    // 20261218_061347: Jupiter at 2 ms, gain 300, peak 200).
    {
        LightNow l; l.measured = true; l.highlightDN = 200; l.clipPct = 0; l.exposureMs = 2.0; l.gain = 300;
        Check(std::fabs(PredictHighlight(l, 5.0, 300) - 500.0) < 1e-9, "5 ms predicts 2.5x the peak: 500");
        Check(std::fabs(PredictHighlight(l, 2.0, 350) - 200.0 * std::pow(10.0, 0.25)) < 1e-9,
              "50 more gain: about 1.78x (0.1 dB units)");
        FittedExposure f = FitToLight(5.0, 300, l);
        Check(f.lowered && std::fabs(f.exposureMs - 1.8) < 1e-9 && f.gain == 300,
              "Jupiter's 5 ms would clip: 1.8 ms, gain untouched", f.note);
        l.highlightDN = 80;   // predicts 200
        f = FitToLight(5.0, 300, l);
        Check(!f.lowered && f.exposureMs == 5.0, "a standard under 230 DN stays as it is", f.note);
        l.highlightDN = 20;   // predicts 50: faint, but never raised
        f = FitToLight(5.0, 300, l);
        Check(!f.lowered && f.exposureMs == 5.0, "a faint prediction is never raised");
        l.highlightDN = 255; l.clipPct = 8;
        f = FitToLight(5.0, 300, l);
        Check(!f.lowered && f.predictedDN < 0 && f.note.find("clipped now") != std::string::npos,
              "clipped now: nothing predicted, left to the check at the standard", f.note);
        LightNow none;
        f = FitToLight(5.0, 300, none);
        Check(!f.lowered && f.note.find("no target measured") != std::string::npos, "no light: nothing predicted");
        l.highlightDN = 240; l.clipPct = 0; l.exposureMs = 100.0;
        f = FitToLight(0.06, 300, l);
        Check(f.exposureMs >= kFitMinMs, "never under the floor");
    }

    if (g_fail) { printf("focus_preset: %d FAILED\n", g_fail); return 1; }
    printf("focus_preset: all passed\n");
    return 0;
}
