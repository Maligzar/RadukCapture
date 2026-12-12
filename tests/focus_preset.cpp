// ============================================================
//  2026-12-12: the exposure autofocus focuses at (profiles/FocusPreset.h)
//
//    1. All seven viewable planets and the Moon have a preset, each inside
//       its target range; a star or a deep-sky object has none.
//    2. rig.ini FocusPresets overrides one body, case-insensitive, and a
//       figure outside the range is held to it, with a note.
//    3. A malformed entry is ignored with a note; the built-in stands.
// ============================================================

#include "profiles/FocusPreset.h"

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
    Check(!FocusPresetFor("Vega", "star", "").known, "a star has no planet preset");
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

    if (g_fail) { printf("focus_preset: %d FAILED\n", g_fail); return 1; }
    printf("focus_preset: all passed\n");
    return 0;
}
