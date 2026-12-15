// focus_hud: phase 174.7. The Focus and temperature window's four HUD lines;
// phase 174.8, its FOCUS line under them; and the window's header and the
// HUD agreeing on "since AF" (2026-12-14 screenshot: -33 steps against -0).
#include "core/FocusHud.h"
#include <clocale>
#include <cmath>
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
        CHECK(Has(r.lines[2].text, L"since AF -1.8°F, about +120 steps"));
        CHECK(Has(r.lines[3].text, L"Focuser 48°F") && Has(r.lines[3].text, L"Air 44.6°F") &&
              Has(r.lines[3].text, L"Tube-air +3.6°F"));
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
    CHECK(r.lines.size() == 4 && Has(r.lines[2].text, L"since AF +0.0°F") && Has(r.lines[1].text, L"20.0 h ago"));

    // 6. Dew risk turns the temperature line amber and says so.
    r = focushud::Build(h, &fit, &good, t0, "elevated");
    CHECK(r.lines.back().tone == focushud::Tone::Warn && Has(r.lines.back().text, L"DEW RISK"));

    // 7. No run yet: focus and temperatures only.
    r = focushud::Build(h, &fit, nullptr, t0, "");
    CHECK(r.lines.size() == 3 && Has(r.lines[1].text, L"since AF"));

    // 8. The graph: nothing until two points of focus.
    {
        focusenv::History e;
        CHECK(!focushud::BuildGraph(e).Valid());
        focusenv::Sample s; s.unixMs = 1000; s.focPos = 100; e.Push(s);
        CHECK(!focushud::BuildGraph(e).Valid());
    }

    // 9. A walking focuser over two hours: the line rises left to right,
    //    ends at now, stays inside 0..1, keeps at most 200 points, and
    //    marks a good run, a poor one and a keeper move where they were.
    {
        focusenv::History w;
        const int64_t s0 = 1797200000LL * 1000;
        for (int i = 0; i <= 720; ++i) {              // 2 h at 10 s
            focusenv::Sample s; s.unixMs = s0 + i * 10000LL;
            s.focPos = 168000 + i;                    // +720 steps
            w.Push(s);
        }
        focusenv::Marker a; a.unixMs = s0 + 1800000; a.from = 168100; a.to = 168180; w.Mark(a);
        focusenv::Marker p; p.unixMs = s0 + 3600000; p.ok = false; p.from = 168360; p.to = 168360; w.Mark(p);
        focusenv::Marker k; k.unixMs = s0 + 5400000; k.kind = focusenv::MarkKind::Keep; k.from = 168540; k.to = 168560; w.Mark(k);
        const auto g = focushud::BuildGraph(w);
        CHECK(g.Valid());
        CHECK(g.x.size() == g.y.size() && g.x.size() <= 201 && g.x.size() >= 100);
        CHECK(g.lo <= 168000 && g.hi >= 168720);
        CHECK(std::fabs(g.x.front()) < 1e-6 && std::fabs(g.x.back() - 1.0f) < 1e-6);
        CHECK(g.y.front() < 0.05f && g.y.back() > 0.95f);
        bool inside = true, rising = true;
        for (size_t i = 0; i < g.y.size(); ++i) {
            inside = inside && g.y[i] >= 0.0f && g.y[i] <= 1.0f && g.x[i] >= 0.0f && g.x[i] <= 1.0f;
            if (i) rising = rising && g.y[i] >= g.y[i - 1] && g.x[i] > g.x[i - 1];
        }
        CHECK(inside && rising);
        CHECK(g.marks.size() == 3);
        if (g.marks.size() == 3) {
            CHECK(g.marks[0].tone == focushud::MarkTone::AfGood && std::fabs(g.marks[0].x - 0.25f) < 0.01f);
            CHECK(g.marks[1].tone == focushud::MarkTone::AfPoor && std::fabs(g.marks[1].x - 0.5f) < 0.01f);
            CHECK(g.marks[2].tone == focushud::MarkTone::Keep && std::fabs(g.marks[2].x - 0.75f) < 0.01f);
        }
        CHECK(focushud::SpanText(g.spanMs) == L"last 2.0 h");
        // Build carries the same graph.
        CHECK(focushud::Build(w, nullptr, nullptr, s0 / 1000 + 7200, "").graph.x.size() == g.x.size());
    }

    // 10. A short, steady session: the axis is 15 minutes at least, the
    //     range 200 steps at least (jitter is not a walk), a gap stays a gap.
    {
        focusenv::History q;
        const int64_t s0 = 1797200000LL * 1000;
        for (int i = 0; i <= 30; ++i) {               // 5 minutes
            focusenv::Sample s; s.unixMs = s0 + i * 10000LL;
            s.focPos = (i == 10) ? NAN : 168893 + (i % 2);
            q.Push(s);
        }
        const auto g = focushud::BuildGraph(q);
        CHECK(g.Valid() && g.spanMs == 15 * 60000LL && g.hi - g.lo >= 200.0);
        CHECK(g.x.back() < 0.4f);                     // 5 of 15 minutes
        bool gap = false;
        for (float v : g.y) gap = gap || !std::isfinite(v);
        CHECK(gap);
        for (float v : g.y) if (std::isfinite(v)) CHECK(v > 0.4f && v < 0.6f);
        CHECK(focushud::SpanText(g.spanMs) == L"last 15 min");
    }

    // 11. A change reads as one number in the chosen unit, and never "-0".
    {
        using raduk::core::TempDelta; using raduk::core::TempRate; using raduk::core::TempUnit;
        CHECK(TempDelta(0.04, 1, TempUnit::C) == L"+0.0°C");
        CHECK(TempDelta(-0.04, 1, TempUnit::C) == L"+0.0°C");
        CHECK(TempDelta(-0.02, 1, TempUnit::F) == L"+0.0°F");
        CHECK(TempDelta(0.1, 1, TempUnit::F) == L"+0.2°F");
        CHECK(TempDelta(-1.0, 1, TempUnit::C) == L"-1.0°C" && TempDelta(-1.0, 1, TempUnit::F) == L"-1.8°F");
        CHECK(TempRate(-0.02, 1, TempUnit::C) == L"+0.0°C/h");
    }
    CHECK(focusenv::StepsText(0.0) == L"0 steps" && focusenv::StepsText(-33) == L"-33 steps");

    // 12. A focuser 0.04 C off its autofocus reading, a steep model: the
    //     window and the HUD both say +0.0 and 0 steps; at 0.06 both say
    //     +0.1 and the same step count.
    {
        focusenv::History e;
        const int64_t s0 = 1797200000LL * 1000;
        { focusenv::Sample s; s.unixMs = s0 - 60000; s.focPos = 168000; s.focC = 18.0; e.Push(s); }
        focusenv::Marker m; m.unixMs = s0; m.focC = 18.00; e.Mark(m);
        focustemp::Fit steep; steep.ok = true; steep.confident = false; steep.slope = -700.0;
        int64_t tick = s0;
        for (double off : {0.04, -0.04, 0.06}) {
            tick += 20000;
            focusenv::Sample s; s.unixMs = tick; s.focPos = 168000; s.focC = 18.0 + off; s.airC = 9.5;
            e.Push(s);
            const auto hud = focushud::Build(e, &steep, nullptr, tick / 1000, "");
            const std::wstring head = focusenv::HeaderFocus(e, &steep);
            const wchar_t* want = off < 0.05 ? L"+0.0°F, about 0 steps" : L"+0.2°F, about -70 steps";
            bool hudHas = false;
            for (const auto& l : hud.lines) hudHas = hudHas || Has(l.text, want);
            CHECK(hudHas);
            CHECK(Has(head, want));
            if (!Has(head, want)) std::printf("    off %.2f: %ls\n", off, head.c_str());
            CHECK(!Has(head, L"-0 ") && !Has(head, L"-0.0"));
        }
    }

    // 13. After a restart (no run this session), the window's header uses
    //     the same recent run as the HUD; a run over 12 h old is neither's.
    {
        focusenv::History e;
        const int64_t now = 1797200000LL;
        focusenv::Sample s; s.unixMs = now * 1000; s.focPos = 168000; s.focC = 9.0; e.Push(s);
        focustemp::Fit f; f.ok = true; f.confident = true; f.slope = -120.0;
        afrun::Run recent = RunAt(now - 3600, "good", 0.95);   // focC 10.0
        const double base = focushud::RunBaseC(&recent, now);
        CHECK(base == 10.0);
        CHECK(Has(focusenv::HeaderFocus(e, &f, base), L"Since autofocus -1.8°F, about +120 steps"));
        const auto hud = focushud::Build(e, &f, &recent, now, "");
        bool hudHas = false;
        for (const auto& l : hud.lines) hudHas = hudHas || Has(l.text, L"since AF -1.8°F, about +120 steps");
        CHECK(hudHas);
        afrun::Run stale = RunAt(now - 13 * 3600, "good", 0.95);
        CHECK(!std::isfinite(focushud::RunBaseC(&stale, now)));
        CHECK(!Has(focusenv::HeaderFocus(e, &f, focushud::RunBaseC(&stale, now)), L"Since autofocus"));
    }

    std::printf(fails ? "focus_hud: %d FAILURE(S)\n" : "focus_hud: PASS (0 failures)\n", fails);
    return fails ? 1 : 0;
}
