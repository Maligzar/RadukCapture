// temp_text: one temperature unit for the whole app (2026-12-15).
//
// 2026-11-24 every temperature showed both units; 2026-12-15 the owner
// asked for one, chosen in Settings, Fahrenheit by default. This pins the
// default, the rig.ini spelling, and that a reading, a change, a rate and
// a range each come out in the one unit and never the other.
#include "core/TempText.h"
#include <cstdio>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static bool Has(const std::wstring& s, const wchar_t* part) { return s.find(part) != std::wstring::npos; }

int main() {
    CHECK(std::fabs(CToF(0) - 32) < 1e-9 && std::fabs(CToF(100) - 212) < 1e-9 && std::fabs(CToF(-40) + 40) < 1e-9);
    CHECK(std::fabs(FToC(62.6) - 17.0) < 1e-9);

    // The default is Fahrenheit, before anything reads rig.ini.
    CHECK(CurrentTempUnit() == TempUnit::F);

    // rig.ini: C or Celsius is Celsius; F, nothing, or anything else is the default.
    CHECK(ParseTempUnit("C") == TempUnit::C && ParseTempUnit("c") == TempUnit::C);
    CHECK(ParseTempUnit(" Celsius") == TempUnit::C);
    CHECK(ParseTempUnit("F") == TempUnit::F && ParseTempUnit("") == TempUnit::F);
    CHECK(ParseTempUnit("fahrenheit") == TempUnit::F && ParseTempUnit("kelvin") == TempUnit::F);
    CHECK(std::string(TempUnitKey(TempUnit::C)) == "C" && std::string(TempUnitKey(TempUnit::F)) == "F");
    CHECK(ParseTempUnit(TempUnitKey(TempUnit::C)) == TempUnit::C);   // written, then read back

    // A reading.
    CHECK(Temp(17.0) == L"62.6°F");
    CHECK(Temp(17.0, 1, TempUnit::C) == L"17.0°C");
    CHECK(Temp(-5.25, 0, TempUnit::C) == L"-5°C" && Temp(-5.0, 0) == L"23°F");
    CHECK(Temp(NAN) == L"--" && Temp(INFINITY, 1, TempUnit::C) == L"--");

    // A change scales without the offset; a rate is a change per hour.
    CHECK(TempDelta(2.0) == L"+3.6°F" && TempDelta(2.0, 1, TempUnit::C) == L"+2.0°C");
    CHECK(TempDelta(-1.0) == L"-1.8°F");
    CHECK(TempRate(-1.2) == L"-2.2°F/h" && TempRate(-1.2, 1, TempUnit::C) == L"-1.2°C/h");
    CHECK(TempDelta(NAN) == L"--" && TempRate(NAN) == L"--");

    // A chart's range.
    CHECK(TempRange(5.0, 25.0) == L"41…77°F" && TempRange(5.0, 25.0, TempUnit::C) == L"5…25°C");

    // The char-based displays.
    CHECK(TempPlain(10.0) == "50 F" && TempPlain(10.0, 1, TempUnit::C) == "10.0 C");
    CHECK(TempPlain(8.9, 0, TempUnit::F, "") == "48F" && TempPlain(NAN) == "--");

    // Never both units in one string, either way.
    for (TempUnit u : {TempUnit::F, TempUnit::C}) {
        const wchar_t* other = u == TempUnit::F ? L"°C" : L"°F";
        CHECK(!Has(Temp(17.0, 1, u), other) && !Has(TempDelta(2.0, 1, u), other) &&
              !Has(TempRate(1.0, 1, u), other) && !Has(TempRange(0, 10, u), other));
    }

    // The app-wide choice follows Settings, and the defaults follow it.
    SetTempUnit(TempUnit::C);
    CHECK(CurrentTempUnit() == TempUnit::C && Temp(17.0) == L"17.0°C" && TempDelta(2.0) == L"+2.0°C");
    SetTempUnit(TempUnit::F);
    CHECK(Temp(17.0) == L"62.6°F");

    std::printf("temp_text: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
