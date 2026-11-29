// Phase 178.1: core/TextFit.h, and the scenario language's `fit` step.
#include "core/TextFit.h"
#include "core/Scenario.h"
#include <cstdio>
#include <string>

using namespace raduk::core::textfit;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static Item I(const char* text, int tw, int th, int bw, int bh, bool wraps = false, const char* kind = "static") {
    Item it; it.window = "MOUNT CONTROL"; it.id = 7; it.kind = kind; it.text = text;
    it.textW = tw; it.textH = th; it.boxW = bw; it.boxH = bh; it.wraps = wraps;
    return it;
}

int main() {
    std::printf("\n=== Phase 178.1: text fit ===\n");
    CHECK(!Judge(I("RA 13h 39m", 80, 14, 120, 16)).clipped);
    CHECK(!Judge(I("edge", 101, 16, 100, 16)).clipped);            // one pixel is slack
    { auto v = Judge(I("seeing x1.24 vs zenith descending", 210, 16, 180, 16));
      CHECK(v.clipped && v.overW == 30 && v.overH == 0); }
    // The 2026-11-28 screenshot: a wrapped block of three lines in a box of two.
    { auto v = Judge(I("MARGINAL\n44 deg 1.44 air\nseeing x1.24 vs zenith descending", 170, 48, 180, 32, true));
      CHECK(v.clipped && v.overW == 0 && v.overH == 16); }
    // A wrapping label is never clipped for being wide: it wraps.
    CHECK(!Judge(I("long words that wrap", 400, 30, 100, 32, true)).clipped);
    CHECK(!Judge(I("", 999, 99, 1, 1)).clipped);
    CHECK(!Judge(I("x", 10, 10, 0, 0)).clipped);                   // a hidden, zero-size control
    CHECK(InsetW("button") > 0 && InsetW("checkbox") > InsetW("button") && InsetW("static") == 0);

    const auto s = Check({I("ok", 10, 10, 50, 20), I("too long", 90, 10, 50, 20), I("", 0, 0, 0, 0)});
    CHECK(s.checked == 2 && s.clipped == 1 && s.lines.size() == 1);
    std::printf("  %s\n", s.lines[0].c_str());
    CHECK(s.lines[0].find("[FIT] clipped: MOUNT CONTROL | static 7 | \"too long\"") == 0);
    CHECK(s.lines[0].find("over 40 px wide") != std::string::npos);
    { auto l = Line(I("a\nb", 1, 1, 1, 1), Verdict{}); CHECK(l.find('\n') == std::string::npos); }

    // The scenario step: parsed, and handed over as a Fit action.
    raduk::core::ScenarioRunner r;
    std::string why;
    CHECK(r.Load("name Fit\nfit tabcamera\nwait 1\n", why));
    const auto a = r.Tick(0.0);
    CHECK(a.kind == raduk::core::ScenarioAction::Kind::Fit && a.arg == "tabcamera");
    raduk::core::ScenarioRunner r2;
    CHECK(!r2.Load("name Fit\nfit\n", why));                       // needs a name

    std::printf("text_fit: %s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
