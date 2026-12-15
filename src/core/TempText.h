#pragma once
// ============================================================
// TempText.h -- a temperature, in the unit the owner chose
// ============================================================
//
// 2026-11-24 the owner asked for every temperature in both Celsius and
// Fahrenheit. 2026-12-15 he replaced that, for reading noise: "Instead of
// showing temp in both Celsius and Fahrenheit; add a settings button. The
// settings button will allow the changing for the entire app between the
// two different types of temperature readings... Default is Fahrenheit.
// Impacts the entire app."
//
// So there is one unit for the whole app, chosen in Settings (the PREFS
// button) and kept in rig.ini as [Rig] TempUnit=F or C. Every temperature
// the app shows (the focuser, the camera sensor, the air, the dew point,
// differences and trends) goes through here, so no display is left in the
// other unit and the two never disagree.
//
// Only what is shown changes. Everything stored stays in Celsius: the
// logs, telemetry.db, the focus history and its temperature model, the
// sidecars and the reports. Readings are converted at the moment they are
// put on screen.
//
// Pure: no windows.h. tests/temp_text.cpp.
// ============================================================

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <string>

namespace raduk::core {

inline double CToF(double c) { return c * 9.0 / 5.0 + 32.0; }
inline double FToC(double f) { return (f - 32.0) * 5.0 / 9.0; }

// ── The app-wide unit ──────────────────────────────────────

enum class TempUnit { F, C };

namespace temp_detail {
inline std::atomic<int>& Store() {
    static std::atomic<int> u{(int)TempUnit::F};   // the owner's default
    return u;
}
}  // namespace temp_detail

// The unit every display uses now. Any thread may read it.
inline TempUnit CurrentTempUnit() { return (TempUnit)temp_detail::Store().load(std::memory_order_relaxed); }
inline void SetTempUnit(TempUnit u) { temp_detail::Store().store((int)u, std::memory_order_relaxed); }

// rig.ini's TempUnit: "C" (or anything starting with c/C, "Celsius") is
// Celsius; everything else, a missing key included, is Fahrenheit.
inline TempUnit ParseTempUnit(const std::string& s) {
    for (char ch : s) {
        if (ch == ' ' || ch == '\t') continue;
        return (ch == 'C' || ch == 'c') ? TempUnit::C : TempUnit::F;
    }
    return TempUnit::F;
}
inline const char* TempUnitKey(TempUnit u) { return u == TempUnit::C ? "C" : "F"; }
inline const char* TempUnitName(TempUnit u) { return u == TempUnit::C ? "Celsius" : "Fahrenheit"; }
inline const wchar_t* TempUnitSymbol(TempUnit u) { return u == TempUnit::C ? L"°C" : L"°F"; }

// A reading, a difference and a rate, in a unit. A difference scales
// without the offset: a 2 degree C change is 3.6 degrees F.
inline double TempIn(double c, TempUnit u) { return u == TempUnit::C ? c : CToF(c); }
inline double TempDeltaIn(double dC, TempUnit u) { return u == TempUnit::C ? dC : dC * 1.8; }

// ── Text ───────────────────────────────────────────────────

// "62.6°F" or "17.0°C"; "--" when not a reading.
inline std::wstring Temp(double c, int decimals = 1, TempUnit u = CurrentTempUnit()) {
    if (!std::isfinite(c)) return L"--";
    wchar_t b[32];
    std::swprintf(b, 32, L"%.*f%ls", decimals, TempIn(c, u), TempUnitSymbol(u));
    return b;
}

// A change, always signed: "+3.6°F" or "+2.0°C". Rounded to what is shown
// first, so a change too small to show reads "+0.0", never "-0.0" (phase
// 174.9's fix, kept in the one unit).
inline std::wstring TempDelta(double dC, int decimals = 1, TempUnit u = CurrentTempUnit()) {
    if (!std::isfinite(dC)) return L"--";
    const double p = std::pow(10.0, decimals);
    double v = std::round(TempDeltaIn(dC, u) * p) / p;
    if (v == 0.0) v = 0.0;   // -0 becomes +0
    wchar_t b[32];
    std::swprintf(b, 32, L"%+.*f%ls", decimals, v, TempUnitSymbol(u));
    return b;
}

// A rate per hour: "-2.2°F/h".
inline std::wstring TempRate(double cPerHour, int decimals = 1, TempUnit u = CurrentTempUnit()) {
    if (!std::isfinite(cPerHour)) return L"--";
    return TempDelta(cPerHour, decimals, u) + L"/h";
}

// A range, for a chart's axis: "41…77°F".
inline std::wstring TempRange(double loC, double hiC, TempUnit u = CurrentTempUnit()) {
    if (!std::isfinite(loC) || !std::isfinite(hiC)) return L"--";
    wchar_t b[48];
    std::swprintf(b, 48, L"%.0f…%.0f%ls", TempIn(loC, u), TempIn(hiC, u), TempUnitSymbol(u));
    return b;
}

// Plain ASCII, for the char-based displays (the Status window and the
// weather window): "63 F" or "17.0 C", with `sep` between number and unit.
inline std::string TempPlain(double c, int decimals = 0, TempUnit u = CurrentTempUnit(), const char* sep = " ") {
    if (!std::isfinite(c)) return "--";
    char b[32];
    std::snprintf(b, sizeof b, "%.*f%s%s", decimals, TempIn(c, u), sep, TempUnitKey(u));
    return b;
}

}  // namespace raduk::core
