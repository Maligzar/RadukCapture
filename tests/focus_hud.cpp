// focus_hud: phase 174.7. The Focus and temperature window's four HUD lines.
#include "core/FocusHud.h"
#include <clocale>
#include <cstdio>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
static bool Has(const std::wstring& s, const wchar_t* sub) { return s.find(sub) != std::wstring::npos; }

static afrun::Run RunAt(int64_t unix, const char* verdict, double r2, const char* why = "") {
    afrun::Run r;
    r.unixSec = unix; r.result = 168880; r.focC = 10.0; r.success = true;
    r.fit.verdict = verdict; r.fit.r2 = r2; r.fit.why = why;
    return r;
}

int main() {
    std::setlocale(LC_ALL, "C.UTF-8");
    const int64_t t0 = 1797200000;   // seconds
    focusenv::History h;
    // 1. Nothing yet: no lines.
    CHECK(focushud::Build(h, nullptr, nullptr, t0, "").lines.empty());

    // A cooling tube over an hour: 10 C to 9 C, focus at 168893.
    for (int i = 0; i <= 360; ++i) {
        focusenv::Sample s;
        s.unixMs = (t0 - 3600 + i * 10) * 1000;
        s.focPos = 168893; s.focC = i < 180 ? 10.0 : 9.0; s.airC = 7.0;
        h.Push(s);
    }
    focustemp::Fit fit; fit.ok = true; fit.confident = true; fit.slope = -120.0;

    // 2. A trusted run 42 minutes ago, before this session's marks: the
    //    run on record is the baseline.
    afrun::Run good = RunAt(t0 - 42 * 60, "good", 0.981);
    auto r = focushud::Build(h, &fit, &good, t0, "");
    CHECK(r.lines.size() == 4);
    if (r.lines.size() == 4) {
        CHECK(Has(r.lines[0].text, L"FOCUS 168893") && Has(r.lines[0].text, L"trend"));
        CHECK(Has(r.lines[1].text, L"AF 42 min ago") && Has(r.lines[1].text, L"best 168880") &&
              Has(r.lines[1].text, L"R² 0.98") && Has(r.lines[1].text, L"trusted"));
        CHECK(r.lines[1].tone == focushud::Tone::Text);
        CHECK(Has(r.lines[2].text, L"since AF -1.0°C (-1.8°F), about +120 steps"));
        CHECK(Has(r.lines[3].text, L"Focuser 9°C 48°F") && Has(r.lines[3].text, L"Air 7.0°C") &&
              Has(r.lines[3].text, L"Tube-air +2.0°C (+3.6°F)"));
        for (const auto& l : r.lines) CHECK(!l.shortText.empty() && l.shortText.size() <= l.text.size());
        std::printf("  HUD:\n");
        for (const auto& l : r.lines) std::printf("    %ls\n", l.text.c_str());
    }

    // 3. A poor run says so and why, in the warning colour.
    afrun::Run poor = RunAt(t0 - 300, "poor", 0.65, "R2 0.65 is under 0.80");
    r = focushud::Build(h, &fit, &poor, t0, "");
    CHECK(r.lines.size() >= 2 && r.lines[1].tone == focushud::Tone::Warn &&
          Has(r.lines[1].text, L"POOR: R2 0.65 is under 0.80") && Has(r.lines[1].shortText, L"POOR"));

    // 4. The model not trusted: the steps say so.
    focustemp::Fit unsure = fit; unsure.confident = false;
    r = focushud::Build(h, &unsure, &good, t0, "");
    CHECK(r.lines.size() == 4 && Has(r.lines[2].text, L"(model not trusted yet)") && Has(r.lines[2].shortText, L"?"));

    // 5. A run more than 12 h old is no baseline; this session's mark is.
    afrun::Run old = RunAt(t0 - 20 * 3600, "good", 0.99);
    r = focushud::Build(h, &fit, &old, t0, "");
    CHECK(r.lines.size() == 3);   // no "since AF" line
    focusenv::Marker m; m.unixMs = (t0 - 600) * 1000; m.focC = 9.0; h.Mark(m);
    r = focushud::Build(h, &fit, &old, t0, "");
    CHECK(r.lines.size() == 4 && Has(r.lines[2].text, L"since AF +0.0°C") && Has(r.lines[1].text, L"20.0 h ago"));

    // 6. Dew risk turns the temperature line amber and says so.
    r = focushud::Build(h, &fit, &good, t0, "elevated");
    CHECK(r.lines.back().tone == focushud::Tone::Warn && Has(r.lines.back().text, L"DEW RISK"));

    // 7. No run yet: focus and temperatures only.
    r = focushud::Build(h, &fit, nullptr, t0, "");
    CHECK(r.lines.size() == 3 && Has(r.lines[1].text, L"since AF"));

    std::printf(fails ? "focus_hud: %d FAILURE(S)\n" : "focus_hud: PASS (0 failures)\n", fails);
    return fails ? 1 : 0;
}
