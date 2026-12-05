#pragma once
// ============================================================
// WinJuposPackage.h -- phase 192.0: names and a sidecar that WinJUPOS
// reads without hand edits
//
// Every Jupiter imager who derotates renames files by hand so WinJUPOS
// can read the time from the name. Its conventions (SOURCED: WinJUPOS
// version history, grischa-hahn.hier-im-netz.de/astro/winjupos/history.txt,
// versions 7.2.2, 8.0.0, 9.1.20 and 10.0.20):
//
//   WinJUPOS:  yyyy-mm-dd-hhmm_t-Observer-Info.ext
//              t is the tenth of a minute (".t" is accepted too; "_t"
//              since 9.1.20 for Registax).
//   PVOL:      pyyyy-mm-dd_hh-mm-ss_Filter_Observer_Info.ext
//              p is the planet's letter (j Jupiter, s Saturn, ...;
//              RECALLED from PVOL's own rules, to check before 192.1
//              offers it).
//
// The time is the recording's MIDPOINT in UT, which is what a stack
// stands for. Fields are cleaned of the separators each convention
// uses, so an observer typed as "J. Smith" cannot break the parse.
//
// The sidecar is a plain key=value file beside the run: midpoint,
// span, central meridians (I, II, III from phase 137's arithmetic) for
// Jupiter, filter, telescope, camera, observer, and the rotation the
// span allows (phase 108's limit, passed in).
//
// tests/winjupos_package.cpp pins the names, the rounding and its
// carries, and the sidecar.
// ============================================================

#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

namespace raduk::core {

struct UtParts { int y = 0, mo = 0, d = 0, h = 0, mi = 0; double s = 0.0; };

// Meeus ch. 7, Gregorian dates.
inline UtParts UtFromJd(double jd) {
    const double z0 = jd + 0.5;
    const double Z = std::floor(z0);
    const double F = z0 - Z;
    double A = Z;
    if (Z >= 2299161) { const double al = std::floor((Z - 1867216.25) / 36524.25); A = Z + 1 + al - std::floor(al / 4); }
    const double B = A + 1524;
    const double C = std::floor((B - 122.1) / 365.25);
    const double D = std::floor(365.25 * C);
    const double E = std::floor((B - D) / 30.6001);
    UtParts u;
    u.d = (int)(B - D - std::floor(30.6001 * E));
    u.mo = (int)(E < 14 ? E - 1 : E - 13);
    u.y = (int)(u.mo > 2 ? C - 4716 : C - 4715);
    double secs = F * 86400.0;
    u.h = (int)(secs / 3600); secs -= u.h * 3600;
    u.mi = (int)(secs / 60); secs -= u.mi * 60;
    u.s = secs;
    return u;
}

namespace winjupos_detail {
// Keeps letters, digits and dots; drops everything else, so neither
// convention's separators ('-' and '_') nor spaces survive.
inline std::string Clean(const std::string& in) {
    std::string o;
    for (unsigned char c : in)
        if (std::isalnum(c) || c == '.') o += (char)c;
    return o;
}
inline char PlanetLetter(const std::string& planet) {
    return planet.empty() ? 'x' : (char)std::tolower((unsigned char)planet[0]);
}
} // namespace winjupos_detail

// The midpoint rounded to a tenth of a minute (6 s), with carries
// through the hour, the day, the month and the year.
inline std::string WinJuposName(double jdMidUt, const std::string& observer, const std::string& info,
                                const std::string& ext) {
    using namespace winjupos_detail;
    const double tenthDays = 6.0 / 86400.0;
    const double jr = std::round(jdMidUt / tenthDays) * tenthDays + 1e-7;   // nudge off the boundary
    const UtParts u = UtFromJd(jr);
    const int tenth = (int)std::floor(u.s / 6.0 + 1e-6);
    char b[64];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d-%02d%02d_%d", u.y, u.mo, u.d, u.h, u.mi, tenth);
    std::string s = b;
    const std::string ob = Clean(observer), in = Clean(info);
    if (!ob.empty()) s += "-" + ob;
    if (!in.empty()) s += "-" + in;
    return s + "." + ext;
}

inline std::string PvolName(const std::string& planet, double jdMidUt, const std::string& filter,
                            const std::string& observer, const std::string& info, const std::string& ext) {
    using namespace winjupos_detail;
    const double sec = 1.0 / 86400.0;
    const UtParts u = UtFromJd(std::round(jdMidUt / sec) * sec + 1e-7);
    char b[64];
    std::snprintf(b, sizeof b, "%c%04d-%02d-%02d_%02d-%02d-%02d", PlanetLetter(planet), u.y, u.mo, u.d, u.h, u.mi,
                  (int)std::floor(u.s + 1e-6));
    std::string s = b;
    s += "_" + (Clean(filter).empty() ? std::string("L") : Clean(filter));
    s += "_" + (Clean(observer).empty() ? std::string("Anon") : Clean(observer));
    if (!Clean(info).empty()) s += "_" + Clean(info);
    return s + "." + ext;
}

struct WinJuposRun {
    std::string planet, filter, telescope, camera, observer;
    double firstJd = 0.0, lastJd = 0.0;     // first frame's start, last frame's end, UT
    bool   haveMeridians = false;
    double cmI = 0, cmII = 0, cmIII = 0;    // degrees, at the midpoint
    double allowedSec = 0.0;                // phase 108's derotation-free span, 0 unknown
};

inline double MidJd(const WinJuposRun& r) { return 0.5 * (r.firstJd + r.lastJd); }

inline std::string WinJuposSidecar(const WinJuposRun& r) {
    char b[160];
    std::string s = "# RadukCapture run for WinJUPOS (phase 192)\n";
    const double mid = MidJd(r);
    const UtParts u = UtFromJd(mid);
    std::snprintf(b, sizeof b, "MidUT=%04d-%02d-%02dT%02d:%02d:%04.1fZ\n", u.y, u.mo, u.d, u.h, u.mi, u.s);
    s += b;
    const double span = (r.lastJd - r.firstJd) * 86400.0;
    std::snprintf(b, sizeof b, "SpanSec=%.1f\n", span);
    s += b;
    s += "Planet=" + r.planet + "\nFilter=" + r.filter + "\nTelescope=" + r.telescope + "\nCamera=" + r.camera +
         "\nObserver=" + r.observer + "\n";
    if (r.haveMeridians) {
        std::snprintf(b, sizeof b, "CM_I=%.1f\nCM_II=%.1f\nCM_III=%.1f\n", r.cmI, r.cmII, r.cmIII);
        s += b;
    }
    if (r.allowedSec > 0) {
        std::snprintf(b, sizeof b, "DerotationFreeSec=%.0f\nNeedsDerotation=%s\n", r.allowedSec,
                      span > r.allowedSec ? "yes" : "no");
        s += b;
    }
    s += "WinJUPOSName=" + WinJuposName(mid, r.observer, r.filter, "ser") + "\n";
    return s;
}

} // namespace raduk::core
