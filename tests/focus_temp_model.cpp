// focus_temp_model: Phase 174.1. Settled focus against focuser temperature,
// fitted robustly per target and filter, trusted only on enough data.
// Phase 174.4: and what the Focus and temperature window draws from it
// (core/FocusEnv.h), section 10, kept in this suite because the scatter
// is the model's own points and line.
#include "core/FocusTempModel.h"
#include "core/FocusEnv.h"
#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::core::focustemp;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

// One sweep and its followup, as the app writes them.
static std::string Pair(const char* id, long long unix, const char* target, const char* filter,
                        const char* temp, int result, int settled) {
    char b[1024];
    std::snprintf(b, sizeof(b),
        "{\"kind\":\"sweep\",\"format\":1,\"id\":\"%s\",\"unix\":%lld,\"at\":{\"target\":\"%s\",\"filter\":\"%s\",\"focuser_temp_c\":%s},\"result\":%d}\n"
        "{\"kind\":\"followup\",\"format\":1,\"sweep\":\"%s\",\"settled\":%d}\n",
        id, unix, target, filter, temp, result, id, settled);
    return b;
}

int main() {
    const long long night1 = 1795300223;           // 2026-11-22 evening
    const long long night2 = night1 + 86400;
    const long long night3 = night1 + 2 * 86400;

    // 1. A clean -120 steps per C, read in whole degrees as the EAF does,
    //    over three nights of 3 C each. Each night sits thousands of steps
    //    from the others (the mirror, the train), which must not matter.
    //    One bad point (a sweep through cloud the owner fixed far off).
    std::string h;
    int k = 0;
    auto add = [&](long long unix, double t, int settled, const char* tgt = "Saturn") {
        char id[32], ts[16];
        std::snprintf(id, sizeof(id), "s%d", ++k);
        std::snprintf(ts, sizeof(ts), "%.2f", t);
        h += Pair(id, unix, tgt, "UV/IR cut", ts, settled, settled);
    };
    const long long nightStart[] = {night1, night2, night3};
    const int nightOffset[] = {170000, 152600, 181000};
    int i = 0;
    for (int n = 0; n < 3; ++n)
        for (int s = 0; s < 4; ++s, ++i) {
            const double t = 16.0 - n - s;             // 16..13, 15..12, 14..11
            add(nightStart[n] + s * 3600, t, (int)(nightOffset[n] - 120 * (t - 10.0)) + (i % 2 ? 15 : -15));
        }
    add(night2 + 5 * 3600, 12.0, 140000);   // the outlier
    const auto pts = PointsFromHistory(h);
    CHECK(pts.size() == 13);
    const Fit f = FitPoints(KeyOf("Saturn", "UV/IR cut"), pts);
    std::printf("  saturn: %d points, %d nights, %d pairs, %.1f C in a night, slope %.1f steps/C, scatter %.0f, %s\n",
                f.points, f.nights, f.pairs, f.nightSpanC, f.slope, f.scatter, f.confident ? "confident" : f.why.c_str());
    CHECK(f.ok && f.confident);
    CHECK(f.nights == 3);
    CHECK(std::fabs(f.slope + 120.0) < 15.0);
    CHECK(std::fabs(f.Shift(14.0, 13.0) - 120.0) < 15.0);
    // Predict is tonight's (night3's) line, not an average of nights.
    CHECK(std::fabs(f.Predict(13.0) - (181000 - 360)) < 60.0);
    CHECK(f.scatter < 60.0);          // neither the offsets nor the outlier inflate it

    // 2. A refocus is suggested only past the critical focus zone.
    CHECK(!RefocusSuggested(f, 14.0, 13.5, 100.0));   // 60 steps: inside the zone
    CHECK(RefocusSuggested(f, 14.0, 12.5, 100.0));    // 180 steps: outside
    CHECK(!RefocusSuggested(f, 14.0, 12.5, 0.0));     // no zone known: never
    CHECK(!RefocusSuggested(f, NAN, 12.5, 100.0));

    // 3. One night only: it fits, and says it is not to be trusted.
    std::string one;
    for (int i = 0; i < 6; ++i) {
        char id[16], ts[16]; std::snprintf(id, sizeof(id), "n%d", i); std::snprintf(ts, sizeof(ts), "%.1f", 15.0 - i * 0.6);
        one += Pair(id, night1 + i * 900, "Jupiter", "UV/IR cut", ts, 168000 + i * 70, 168000 + i * 70);
    }
    const Fit g = FitPoints(KeyOf("Jupiter", "UV/IR cut"), PointsFromHistory(one));
    CHECK(g.ok && !g.confident);
    CHECK(g.why.find("nights") != std::string::npos);
    CHECK(!RefocusSuggested(g, 15.0, 10.0, 10.0));

    // 4. Without a followup or a temperature there is no point: no guessing.
    std::string partial =
        "{\"kind\":\"sweep\",\"id\":\"a\",\"unix\":1,\"at\":{\"target\":\"Mars\",\"filter\":\"\",\"focuser_temp_c\":12},\"result\":5}\n"
        "{\"kind\":\"sweep\",\"id\":\"b\",\"unix\":1,\"at\":{\"target\":\"Mars\",\"filter\":\"\",\"focuser_temp_c\":null},\"result\":5}\n"
        "{\"kind\":\"followup\",\"sweep\":\"b\",\"settled\":7}\n"
        "not json\n";
    CHECK(PointsFromHistory(partial).empty());
    const Fit e = FitPoints("Mars|", PointsFromHistory(partial));
    CHECK(!e.ok && !e.confident && e.points == 0);

    // 5. Same temperature every time: no slope can be drawn.
    std::string flat;
    for (int i = 0; i < 6; ++i) {
        char id[16]; std::snprintf(id, sizeof(id), "f%d", i);
        flat += Pair(id, night1 + i * 86400, "Moon", "", "9.0", 150000 + i, 150000 + i);
    }
    const Fit fl = FitPoints("Moon|", PointsFromHistory(flat));
    CHECK(!fl.ok && fl.points == 6);

    // 6. Keys stay apart: Saturn's data does not move Jupiter's line.
    const auto all = FitAll(PointsFromHistory(h + one));
    CHECK(all.size() == 2);

    // 7. The night boundary: 02:00 belongs to the evening before.
    CHECK(NightOf(night1) == NightOf(night1 + 4 * 3600));

    // 8. The 2026-12-12 regression, from that night's history (Jupiter,
    //    settled positions and whole-degree temperatures as recorded). The
    //    old fit pooled nights and asked for 2,947 steps per degree.
    {
        std::string jh;
        int j = 0;
        auto jp = [&](long long unix, const char* t, int settled) {
            char id[32]; std::snprintf(id, sizeof(id), "j%d", ++j);
            jh += Pair(id, unix, "Jupiter", "UV/IR cut", t, settled, settled);
        };
        jp(1795988460, "15", 167424); jp(1795990740, "15", 174840);    // 2026-11-24, before the T-adapter
        jp(1796551200, "9", 174459);                                     // 2026-12-06
        jp(1797064200, "10", 152649); jp(1797064860, "10", 152649); jp(1797065460, "10", 152669);
        jp(1797067620, "10", 152689); jp(1797068220, "10", 152689);
        jp(1797070740, "9", 152689); jp(1797073200, "9", 152689);       // 2026-12-12
        const Fit jf = FitPoints(KeyOf("Jupiter", "UV/IR cut"), PointsFromHistory(jh));
        std::printf("  jupiter 2026-12-12: %d points, %d nights, slope %.1f, %s\n",
                    jf.points, jf.nights, jf.slope, jf.confident ? "confident" : jf.why.c_str());
        CHECK(!jf.confident);                      // one night with a change, and only 1 C of it
        CHECK(!(std::fabs(jf.slope) > 100.0));     // whatever it drew is small, not thousands
        CHECK(!RefocusSuggested(jf, 10.0, 9.0, 65.0));
    }

    // 9. The emulator's sweeps are not the rig's: by "rig", and by the
    //    emulator's fixed readings on older lines.
    {
        std::string eh =
            "{\"kind\":\"sweep\",\"id\":\"e1\",\"unix\":1795461977,\"at\":{\"target\":\"Venus\",\"filter\":\"\",\"focuser_temp_c\":18.26,\"sensor_temp_c\":22.4},\"result\":1}\n"
            "{\"kind\":\"followup\",\"sweep\":\"e1\",\"settled\":168003}\n"
            "{\"kind\":\"sweep\",\"id\":\"e2\",\"unix\":1795461977,\"at\":{\"target\":\"Venus\",\"filter\":\"\",\"focuser_temp_c\":12,\"sensor_temp_c\":15,\"rig\":\"emulator\"},\"result\":1}\n"
            "{\"kind\":\"followup\",\"sweep\":\"e2\",\"settled\":168003}\n"
            "{\"kind\":\"sweep\",\"id\":\"e3\",\"unix\":1795461977,\"at\":{\"target\":\"Venus\",\"filter\":\"\",\"focuser_temp_c\":18.3,\"sensor_temp_c\":22.4,\"rig\":\"hardware\"},\"result\":1}\n"
            "{\"kind\":\"followup\",\"sweep\":\"e3\",\"settled\":168003}\n"
            "{\"kind\":\"sweep\",\"id\":\"e4\",\"unix\":1795461977,\"at\":{\"target\":\"Venus\",\"filter\":\"\",\"focuser_temp_c\":18,\"sensor_temp_c\":21.0},\"result\":1}\n"
            "{\"kind\":\"followup\",\"sweep\":\"e4\",\"settled\":168003}\n";
        const auto ep = PointsFromHistory(eh);
        CHECK(ep.size() == 2);                     // e3 (says hardware) and e4 (real readings)
        CHECK(EmulatorSweep("", 18.3, 22.4) && !EmulatorSweep("", 18.0, 22.4) && !EmulatorSweep("hardware", 18.3, 22.4));
        // The EAF's "cannot read" value is no temperature.
        CHECK(PointsFromHistory(Pair("x", 1, "Mars", "", "-273", 5, 5)).empty());
    }


    // 10. Focus and temperature window (core/FocusEnv.h).
    {
        namespace fe = raduk::core::focusenv;
        // A closed device, the EAF's hand-move -273 and nonsense are gaps, not 0 C.
        CHECK(std::isnan(fe::CleanC(0.0, false)) && std::isnan(fe::CleanC(-273.0)) &&
              std::isnan(fe::CleanC(NAN)) && fe::CleanC(9.0) == 9.0 && fe::CleanC(-12.5) == -12.5);

        // One point kept every 10 s; Now() is always the newest; the cap holds.
        fe::History hist(10000, 6);
        fe::Sample s;
        int kept = 0;
        for (int i = 0; i < 40; ++i) {          // 2 Hz for 20 s
            s.unixMs = 1000000 + i * 500; s.focC = 10.0;
            kept += hist.Push(s) ? 1 : 0;
        }
        CHECK(kept == 2 && hist.Points().size() == 2 && hist.Now().unixMs == 1000000 + 39 * 500);
        for (int i = 0; i < 20; ++i) { s.unixMs = 1030000 + i * 10000; hist.Push(s); }
        CHECK(hist.Points().size() == 6);
        // A marker older than the oldest point falls away with it.
        hist.Mark({hist.Points().front().unixMs - 1, fe::MarkKind::Sweep, 1, 2, true, 10.0});
        s.unixMs += 10000; hist.Push(s);
        CHECK(hist.Markers().empty());
        // The clock going back starts again rather than drawing backwards.
        s.unixMs = 10; hist.Push(s);
        CHECK(hist.Points().size() == 1);

        // Ranges: finite values only, a floor that centres a flat line.
        const fe::Range r1 = fe::RangeOf({9.0, NAN, 9.0, 9.0}, 2.0);
        CHECK(r1.Valid() && std::fabs(r1.lo - 8.0) < 1e-9 && std::fabs(r1.hi - 10.0) < 1e-9);
        CHECK(!fe::RangeOf({NAN, NAN}, 2.0).Valid());
        const fe::Range r2 = fe::RangeOf({0.0, 100.0}, 2.0);
        CHECK(r2.lo < 0.0 && r2.hi > 100.0);

        // Trend: -3 C/h read in whole degrees comes out near -3 over the
        // hour's window; a flat hour reads 0; under half the window, nothing.
        fe::History th(10000, 4320);
        for (int i = 0; i <= 720; ++i) {          // two hours
            fe::Sample t; t.unixMs = 5000000 + (int64_t)i * 10000;
            t.focC = std::round(15.2 - i * 30.0 / 3600.0);   // -3 C/h, whole degrees
            th.Push(t);
        }
        const double rate = fe::RateCPerHour(th.Points(), &fe::Sample::focC);
        std::printf("  focus env: whole-degree -3.0 C/h reads %.2f C/h\n", rate);
        CHECK(std::fabs(rate + 3.0) < 0.6);
        fe::History flat(10000, 4320);
        for (int i = 0; i <= 400; ++i) { fe::Sample t; t.unixMs = i * 10000LL; t.focC = 9.0; flat.Push(t); }
        CHECK(std::fabs(fe::RateCPerHour(flat.Points(), &fe::Sample::focC)) < 1e-9);
        fe::History shortH(10000, 4320);
        for (int i = 0; i < 60; ++i) { fe::Sample t; t.unixMs = i * 10000LL; t.focC = 10.0 - i * 0.01; shortH.Push(t); }
        CHECK(std::isnan(fe::RateCPerHour(shortH.Points(), &fe::Sample::focC)));   // 10 min of an hour's window

        // Scatter: two nights thousands of steps apart, -100 steps/C, both
        // land on the latest night's line once shifted.
        std::string sh;
        int q = 0;
        auto sp = [&](long long unix, const char* t, int settled) {
            char id[32]; std::snprintf(id, sizeof(id), "q%d", ++q);
            sh += Pair(id, unix, "Mars", "UV/IR cut", t, settled, settled);
        };
        sp(night1, "14", 160000); sp(night1 + 3600, "12", 160200); sp(night1 + 7200, "11", 160300);
        sp(night2, "13", 150100); sp(night2 + 3600, "11", 150300); sp(night2 + 7200, "10", 150400);
        const auto mp = PointsFromHistory(sh);
        const Fit mf = FitPoints(KeyOf("Mars", "UV/IR cut"), mp);
        const fe::Scatter sc = fe::BuildScatter(mp, mf);
        CHECK(sc.line && sc.pts.size() == 6 && sc.night == mf.latestNight);
        double worst = 0.0;
        for (const auto& p : sc.pts) worst = std::max(worst, std::fabs(p.pos - mf.Predict(p.tempC)));
        CHECK(worst < 1.0);
        CHECK(sc.pts[0].paired && !sc.pts[0].latest && sc.pts[5].latest);
        CHECK(mf.confident && fe::NightText(mf.latestNight) == "2026-11-22");   // NightOf: UTC less 12 h
        // No slope: the latest night as it was, and why.
        const auto jp1 = PointsFromHistory(Pair("z1", night1, "Mars", "UV/IR cut", "10", 5, 152649));
        const fe::Scatter sn = fe::BuildScatter(jp1, FitPoints(KeyOf("Mars", "UV/IR cut"), jp1));
        CHECK(!sn.line && sn.pts.size() == 1 && sn.caption.find(L"No line yet") == 0);

        // Header: the shift since autofocus, flagged while the model is not trusted.
        fe::History hh;
        fe::Sample a; a.unixMs = 1000; a.focC = 10.0; a.focPos = 152649; a.airC = 8.5; a.dewC = 2.0;
        a.humPct = 64; a.cloudPct = 5;
        hh.Push(a);
        hh.Mark({1000, fe::MarkKind::Sweep, 152600, 152649, true, 10.0});
        a.unixMs = 600000; a.focC = 9.0; hh.Push(a);
        const std::wstring air = fe::HeaderAir(hh.Now(), {"internal", 240, ""});
        const std::wstring foc = fe::HeaderFocus(hh, &mf);
        CHECK(air.find(L"Tube-air +0.9°F") != std::wstring::npos && air.find(L"internal, 4 min") != std::wstring::npos);
        CHECK(air.find(L"RH 64%") != std::wstring::npos && air.find(L"°F") != std::wstring::npos);
        CHECK(foc.find(L"Since autofocus -1.8°F") != std::wstring::npos && foc.find(L"+100 steps") != std::wstring::npos);
        CHECK(foc.find(L"not trusted") == std::wstring::npos);   // mf is confident
        raduk::core::SetTempUnit(raduk::core::TempUnit::C);     // the Settings choice
        CHECK(fe::HeaderAir(hh.Now(), {"internal", 240, ""}).find(L"Tube-air +0.5°C") != std::wstring::npos);
        CHECK(fe::HeaderFocus(hh, &mf).find(L"Since autofocus -1.0°C") != std::wstring::npos);
        CHECK(fe::HeaderAir(hh.Now(), {"internal", 240, ""}).find(L"°F") == std::wstring::npos);
        raduk::core::SetTempUnit(raduk::core::TempUnit::F);
        std::vector<Point> onePts;                // the first night alone: a slope, not trusted
        for (const auto& p : mp) if (p.night == mp.front().night) onePts.push_back(p);
        const Fit oneFit = FitPoints(KeyOf("Mars", "UV/IR cut"), onePts);
        CHECK(oneFit.ok && !oneFit.confident && fe::HeaderFocus(hh, &oneFit).find(L"not trusted") != std::wstring::npos);
        const std::wstring noWx = fe::HeaderAir(fe::Sample{}, {"", -1, "offline"});
        CHECK(noWx.find(L"Air -- (offline)") != std::wstring::npos);
    }

    std::printf("focus_temp_model: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
