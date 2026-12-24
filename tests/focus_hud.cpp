// focus_hud: phase 174.7. The Focus and temperature window's four HUD lines;
// phase 174.8, its FOCUS line under them; and the window's header and the
// HUD agreeing on "since AF" (2026-12-14 screenshot: -33 steps against -0);
// phase 174.10, the one lower-right panel those and the old CAM/FOC chart
// became, with every line of telemetry in its own colour.
#include "core/FocusHud.h"
#include <clocale>
#include <cmath>
#include <cstdio>
#include <set>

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

    // 14. The lower-right panel (174.10): nothing to draw from nothing.
    {
        focusenv::History e;
        const auto p = focushud::BuildPanel(e);
        CHECK(!p.Any() && p.x.empty() && !p.focus.Valid() && !p.temp.Valid() && !p.air.Valid());
    }

    // 15. A night with every reading: three lanes on one axis, each line
    //     in a colour of its own, its reading in its key, the ranges in the
    //     Settings unit, the marks where they were.
    {
        focusenv::History w;
        w.auxName[0] = "dew_controller_air";
        const int64_t s0 = 1797200000LL * 1000;
        for (int i = 0; i <= 720; ++i) {              // 2 h at 10 s
            focusenv::Sample s; s.unixMs = s0 + i * 10000LL;
            s.focPos = 168000 + i; s.sharpPct = 40 + (i % 20);
            s.focC = 10.0 - i / 720.0; s.camC = 20.0; s.airC = 8.0; s.dewC = 2.0;
            s.humPct = 60; s.cloudPct = 10; s.aux[0] = 9.0;
            w.Push(s);
        }
        focusenv::Marker a; a.unixMs = s0 + 1800000; a.from = 168100; a.to = 168180; w.Mark(a);
        SetTempUnit(TempUnit::F);
        const auto p = focushud::BuildPanel(w);
        CHECK(p.focus.Valid() && p.temp.Valid() && p.air.Valid());
        CHECK(p.x.size() >= 100 && p.x.size() <= 241);
        CHECK(std::fabs(p.x.front()) < 1e-6 && std::fabs(p.x.back() - 1.0f) < 1e-6);
        std::set<uint32_t> colours;
        size_t n = 0;
        for (const auto* lane : { &p.focus, &p.temp, &p.air })
            for (const auto& s : lane->series) {
                CHECK(s.y.size() == p.x.size());
                for (float v : s.y) if (std::isfinite(v)) CHECK(v >= 0.0f && v <= 1.0f);
                colours.insert(s.rgb); ++n;
                std::printf("    %ls %ls %ls\n", lane->name.c_str(), s.key.c_str(), s.now.c_str());
            }
        CHECK(n == 9 && colours.size() == n);          // FOCUS SHARP | FOC AIR CAM DEW AUX1 | RH CLOUD
        CHECK(p.focus.series.size() == 2 && p.focus.series[0].key == L"FOCUS" && p.focus.series[0].now == L"168720");
        CHECK(p.focus.series[1].key == L"SHARP" && p.focus.series[1].stroke == focushud::Stroke::Dot);
        CHECK(p.temp.series.size() == 5);
        if (p.temp.series.size() == 5) {
            CHECK(p.temp.series[0].key == L"FOC" && p.temp.series[0].now == L"48°F");
            CHECK(p.temp.series[1].key == L"AIR" && p.temp.series[1].now == L"46.4°F");
            CHECK(p.temp.series[2].key == L"CAM" && p.temp.series[2].now == L"68°F");
            CHECK(p.temp.series[3].key == L"DEW" && p.temp.series[3].stroke == focushud::Stroke::Dash);
            CHECK(p.temp.series[4].key == L"AUX1" && p.temp.series[4].stroke == focushud::Stroke::Dot);
        }
        CHECK(Has(p.temp.range, L"°F") && Has(p.focus.range, L"-") && p.air.range == L"0-100%");
        CHECK(p.air.series.size() == 2 && p.air.series[0].now == L"60%" && p.air.series[1].key == L"CLOUD");
        CHECK(p.marks.size() == 1 && std::fabs(p.marks[0].x - 0.25f) < 0.01f);
        // The camera's line sits highest, the dew point lowest.
        CHECK(p.temp.series[2].y.back() > p.temp.series[0].y.back() &&
              p.temp.series[3].y.back() < p.temp.series[1].y.back());
        CHECK(focushud::TempSpan(-20.0, -10.0, TempUnit::C) == L"-20…-10°C" &&
              focushud::TempSpan(18.0, 22.0, TempUnit::C) == L"18-22°C");
        SetTempUnit(TempUnit::C);
        const auto pc = focushud::BuildPanel(w);
        CHECK(Has(pc.temp.range, L"°C") && pc.temp.series[0].now == L"9°C");
        SetTempUnit(TempUnit::F);
        // 2026-12-23: a named slot shows its own key (the dew heater's ring),
        // and a second source gets a colour of its own.
        w.auxKey[0] = L"RING";
        {
            const auto pr = focushud::BuildPanel(w);
            CHECK(pr.temp.series.size() == 5 && pr.temp.series[4].key == L"RING");
        }
        CHECK(focushud::colour::Aux != focushud::colour::Aux2);
        w.auxKey[0].clear();
        // Build carries the panel; an unnamed aux slot draws nothing.
        w.auxName[0].clear();
        CHECK(focushud::Build(w, nullptr, nullptr, s0 / 1000 + 7200, "").panel.temp.series.size() == 4);
    }

    // 16. Only a camera (no focuser, no weather): the TEMP lane alone,
    //     CAM in it, and no line left over from a sensor that never read.
    {
        focusenv::History c;
        const int64_t s0 = 1797200000LL * 1000;
        for (int i = 0; i <= 30; ++i) {
            focusenv::Sample s; s.unixMs = s0 + i * 10000LL; s.camC = 21.0 + 0.01 * i;
            c.Push(s);
        }
        const auto p = focushud::BuildPanel(c);
        CHECK(!p.focus.Valid() && p.temp.Valid() && !p.air.Valid());
        CHECK(p.temp.series.size() == 1 && p.temp.series[0].key == L"CAM");
        CHECK(p.focus.series.empty() && p.air.series.empty());
        CHECK(p.spanMs == 15 * 60000LL && p.x.back() < 0.4f);
    }

    // 17. The panel's lines: the run and since-AF as the HUD has them, then
    //     the trend and tube minus air; nothing the keys already say.
    {
        focustemp::Fit f; f.ok = true; f.confident = true; f.slope = -120.0;
        afrun::Run good2 = RunAt(t0 - 42 * 60, "good", 0.981);
        const auto rr = focushud::Build(h, &f, &good2, t0, "");
        const auto& L = rr.panel.lines;
        CHECK(L.size() == 4);   // 189.1: the mirror line comes last
        if (L.size() == 4) {
            CHECK(L[0].kind == focushud::Kind::Af && Has(L[0].text, L"AF 42 min ago"));
            CHECK(L[1].kind == focushud::Kind::SinceAf);
            CHECK(L[2].kind == focushud::Kind::Tube && Has(L[2].text, L"trend") &&
                  Has(L[2].text, L"Tube-air +3.6°F") && L[2].tone == focushud::Tone::Text);
            CHECK(L[3].kind == focushud::Kind::Thermal && Has(L[3].text, L"Mirror"));
            for (const auto& l : L) CHECK(!Has(l.text, L"FOCUS ") && !Has(l.text, L"Focuser "));
        }
        const auto dew = focushud::Build(h, &f, &good2, t0, "warning");
        CHECK(dew.panel.lines.size() == 4 && dew.panel.lines[2].tone == focushud::Tone::Warn &&
              Has(dew.panel.lines[2].text, L"DEW RISK"));
    }

    // 18. Phase 207.0: the tube against the air is said once. While the
    //     mirror line is learning it carries the figure, so the trend line
    //     keeps its trend and drops its "Tube-air" (the owner's screenshot,
    //     2026-12-19: "Tube-air +4.1°F" over "Mirror: learning, tube +4.2°F").
    {
        focusenv::History y;
        const int64_t s0 = 1797200000LL * 1000;
        for (int i = 0; i <= 12; ++i) {          // two minutes: too short to fit
            focusenv::Sample s; s.unixMs = s0 + i * 10000LL;
            s.focPos = 153948; s.focC = 18.3 - 0.01 * i; s.airC = 16.0;
            y.Push(s);
        }
        const auto rr = focushud::Build(y, nullptr, nullptr, s0 / 1000 + 120, "");
        CHECK(focushud::ThermalSaysTube(rr.thermal));
        int tubeFigures = 0;
        for (const auto& l : rr.panel.lines) {
            if (Has(l.text, L"Tube-air")) ++tubeFigures;
            if (l.kind == focushud::Kind::Thermal && Has(l.text, L"tube")) ++tubeFigures;
        }
        CHECK(tubeFigures == 1);
        CHECK(!rr.panel.lines.empty() && rr.panel.lines.back().kind == focushud::Kind::Thermal);
        // The values stay on screen: the mirror line still has the figure.
        CHECK(Has(rr.panel.lines.back().text, L"tube +"));
    }

    // 19. Phase 207.0: the clock under the lanes.
    {
        const int64_t base = 1797199200LL * 1000;   // a whole hour, UTC
        // 15 minutes, room for 6 labels: every 5 minutes, on the minute.
        auto k = focushud::TimeTicks(base + 2 * 60000, base + 17 * 60000, 0, 6);
        CHECK(k.size() == 3);
        if (k.size() == 3) {
            CHECK(k[0].label.size() == 5 && k[0].label.substr(3) == L"05");
            CHECK(k[1].label.substr(3) == L"10" && k[2].label.substr(3) == L"15");
            CHECK(k[0].x > 0.19f && k[0].x < 0.21f && k[2].x > 0.86f && k[2].x < 0.88f);
        }
        // Local time: Phoenix is 7 hours behind UTC, all year.
        auto p = focushud::TimeTicks(base, base + 60 * 60000, -7 * 60, 4);
        CHECK(!p.empty() && p.size() <= 5);
        for (size_t i = 1; i < p.size(); ++i) CHECK(p[i].x > p[i - 1].x);
        for (const auto& t : p) CHECK(t.x >= 0.0f && t.x <= 1.0f);
        const int hUtc = (int)((base / 3600000) % 24), hLoc = (hUtc + 24 - 7) % 24;
        wchar_t want[8]; std::swprintf(want, 8, L"%02d:00", hLoc);
        CHECK(!p.empty() && p[0].label == want);
        // Hours of history: whole hours or more.
        auto l = focushud::TimeTicks(base, base + 5LL * 3600000, 0, 4);
        CHECK(!l.empty() && l.size() <= 5);
        for (const auto& t : l) CHECK(t.label.substr(3) == L"00");
        // Nothing to label.
        CHECK(focushud::TimeTicks(base, base, 0, 4).empty());
        CHECK(focushud::TimeTicks(base, base + 60000, 0, 0).empty());
        // BuildPanel says when its axis starts and ends.
        focusenv::History c;
        for (int i = 0; i <= 30; ++i) { focusenv::Sample s; s.unixMs = base + i * 10000LL; s.camC = 21.0; c.Push(s); }
        const auto pn = focushud::BuildPanel(c);
        CHECK(pn.t0Ms == base && pn.t1Ms == base + 15 * 60000LL);
    }

    std::printf(fails ? "focus_hud: %d FAILURE(S)\n" : "focus_hud: PASS (0 failures)\n", fails);
    return fails ? 1 : 0;
}
