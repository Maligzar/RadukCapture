// ============================================================
//  Phase 223.0: every fetched layer says how old it is (src/core/DataAge.h)
//
//    1. Ages in words, at each boundary.
//    2. A layer's line: fetched, stale, offline, never fetched, a clock
//       set back.
//    3. The sky map's summary, as an offline start shows it.
//    4. A cache file's own time is its fetch time.
//    5. The object panel's FETCHED row, and its MOONS row when the cache
//       has run out (core/TargetProfile.h).
//    6. The weather window's age, fresh and kept (app/WeatherView.h).
// ============================================================

#include "core/DataAge.h"
#include "core/TargetProfile.h"
#include "app/WeatherView.h"

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

int main() {
    printf("Data ages (phase 223.0)\n");

    // 1. Words.
    Check(AgeWords(0) == "under a minute" && AgeWords(59) == "under a minute", "under a minute", AgeWords(59));
    Check(AgeWords(60) == "1 min" && AgeWords(119 * 60 + 59) == "119 min", "minutes up to two hours", AgeWords(119 * 60 + 59));
    Check(AgeWords(2 * 3600) == "2.0 h" && AgeWords(47 * 3600 + 1800) == "47.5 h", "hours up to two days", AgeWords(47 * 3600 + 1800));
    Check(AgeWords(48 * 3600) == "2 days" && AgeWords(10 * 86400 + 3 * 3600) == "10 days", "days after that", AgeWords(10 * 86400 + 3 * 3600));

    // 2. One layer.
    const int64_t now = 1798000000;   // 2026-12-24
    {
        DataAge d{ "moon events", now - 5 * 3600, 36.0 };
        Check(AgeLine(d, now, false) == "moon events 5.0 h old", "fetched: its age", AgeLine(d, now, false));
        Check(!AgeStale(d, now), "inside its refresh period: not stale");
        Check(AgeLine(d, now, true) == "moon events 5.0 h old", "offline but fresh: no offline note", AgeLine(d, now, true));
        d.fetchedUnix = now - 3 * 86400;
        Check(AgeStale(d, now), "past its stale limit: stale");
        Check(AgeLine(d, now, true) == "moon events 3 days old; offline, so not refreshed",
              "stale and offline: says why it is not refreshed", AgeLine(d, now, true));
        Check(AgeLine(d, now, false) == "moon events 3 days old", "stale online: the age alone", AgeLine(d, now, false));
        DataAge none{ "NEOs", 0, 12.0 };
        Check(!AgeKnown(none) && AgeStale(none, now), "never fetched: unknown, and stale");
        Check(AgeLine(none, now, true) == "NEOs not fetched yet (offline)", "never fetched, offline", AgeLine(none, now, true));
        Check(AgeLine(none, now, false) == "NEOs not fetched yet", "never fetched, online", AgeLine(none, now, false));
        DataAge ahead{ "launches", now + 600, 2.0 };
        Check(AgeLine(ahead, now, false) == "launches under a minute old" && !AgeStale(ahead, now),
              "a clock set back reads as just fetched", AgeLine(ahead, now, false));
        DataAge never{ "x", now - 400 * 86400, 0.0 };
        Check(!AgeStale(never, now), "no stale limit: never stale");
        Check(UnixFromJd(2440587.5) == 0 && UnixFromJd(0) == 0 && UnixFromJd(2440588.5) == 86400, "Julian dates as Unix seconds");
    }

    // 3. The sky map's line, the way an offline start with old elements reads.
    {
        const std::vector<DataAge> ages = {
            { "satellite elements", now - 4 * 86400, 72.0 }, { "NEOs", 0, 12.0 },
            { "launches", 0, 2.0 }, { "Roadster table", 0, 36.0 } };
        const std::string s = AgeSummary(ages, now, true);
        Check(s == "satellite elements 4 days old; offline, so not refreshed \xC2\xB7 NEOs not fetched yet (offline) \xC2\xB7 "
                   "launches not fetched yet (offline) \xC2\xB7 Roadster table not fetched yet (offline)",
              "the sky map's summary, offline", s);
        Check(!Has(s, "error") && !Has(s, "could not") && !Has(s, "failed"), "and no word of an error in it");
        Check(AgeSummary({}, now, false).empty(), "nothing to say: empty");
        const std::string strip = AgeStrip(ages, { "elements", "NEOs", "launches", "Roadster" }, now, true);
        Check(strip == "Fetched, offline: elements 4 days \xC2\xB7 NEOs none \xC2\xB7 launches none \xC2\xB7 Roadster none",
              "the map's one-line strip, offline", strip);
        Check(AgeStrip({ { "x", now - 600, 1.0 } }, {}, now, false) == "Fetched: x 10 min",
              "online, and a layer with no short name", AgeStrip({ { "x", now - 600, 1.0 } }, {}, now, false));
    }

    // 4. A cache file's time.
    {
        namespace fs = std::filesystem;
        const std::string p = (fs::temp_directory_path() / "raduk_data_age_test.txt").string();
        { std::ofstream f(p); f << "cache\n"; }
        const int64_t t = FileFetchedUnix(p);
        const int64_t wall = (int64_t)time(nullptr);
        Check(t > 0 && t <= wall + 2 && t >= wall - 60, "a file just written: fetched now",
              std::to_string(wall - t) + " s");
        std::error_code ec;
        fs::last_write_time(p, fs::last_write_time(p) - std::chrono::hours(30), ec);
        const int64_t t2 = FileFetchedUnix(p);
        Check(!ec && t - t2 >= 30 * 3600 - 2 && t - t2 <= 30 * 3600 + 2, "a file 30 h old reads 30 h old",
              std::to_string((t - t2) / 3600.0));
        fs::remove(p, ec);
        Check(FileFetchedUnix(p) == 0, "no file: nothing fetched");
    }

    // 5. The object panel.
    {
        ProfileInput in;
        in.target = "Jupiter";
        in.jd = 2461398.5 + 4.0 / 24.0;           // 2026-12-24 04:00 UT
        in.nowUnix = UnixFromJd(in.jd);
        in.eventsCoverToJd = in.jd + 2.0;
        in.eventsAge = { "moon events", in.nowUnix - 6 * 3600, 36.0 };
        auto rows = TargetProfileRows(in);
        const ProfileRow* f = nullptr;
        for (const auto& r : rows) if (r.label == "FETCHED") f = &r;
        Check(f && f->text == "moon events (JPL Horizons) 6.0 h old" && !f->amber, "FETCHED: the events' age",
              f ? f->text : "missing");
        in.eventsAge.fetchedUnix = in.nowUnix - 2 * 86400;
        in.offline = true;
        rows = TargetProfileRows(in);
        f = nullptr;
        for (const auto& r : rows) if (r.label == "FETCHED") f = &r;
        Check(f && f->amber && Has(f->text, "2 days old; offline, so not refreshed"), "stale and offline: amber, says why",
              f ? f->text : "missing");
        in.eventsCoverToJd = in.jd - 0.5;         // the cache has run out
        rows = TargetProfileRows(in);
        const ProfileRow* m = nullptr;
        for (const auto& r : rows) if (r.label == "MOONS") m = &r;
        Check(m && Has(m->text, "events run out: moon events 2 days old") && m->amber, "run out: MOONS says how old",
              m ? m->text : "missing");
        in.eventsAge = {};
        rows = TargetProfileRows(in);
        m = nullptr;
        for (const auto& r : rows) if (r.label == "MOONS") m = &r;
        Check(m && Has(m->text, "not fetched yet (offline"), "never fetched, offline: says offline", m ? m->text : "missing");
        bool anyFetched = false;
        for (const auto& r : rows) anyFetched = anyFetched || r.label == "FETCHED";
        Check(!anyFetched, "and no FETCHED row with nothing fetched");
        ProfileInput mars; mars.target = "Mars"; mars.jd = in.jd;
        bool marsFetched = false;
        for (const auto& r : TargetProfileRows(mars)) marsFetched = marsFetched || r.label == "FETCHED";
        Check(!marsFetched, "Mars: nothing fetched, no FETCHED row");
    }

    // 6. The weather window.
    {
        namespace wx = raduk::core::sky;
        wx::SiteWeather w;
        w.configured = true; w.fresh = true; w.source = "internal";
        w.fetchedUnix = now - 3 * 3600;
        auto v = raduk::app::BuildWeatherView(w, wx::WeatherMode::Internal, false, now);
        bool found = false;
        for (const auto& l : v.lines) found = found || Has(l.text, "From this PC (Open-Meteo, 7Timer), 3.0 h old");
        Check(found, "a fresh reading: where from and how old");
        w.fresh = false; w.state = "offline";
        w.fetchedUnix = now - 3 * 86400;
        v = raduk::app::BuildWeatherView(w, wx::WeatherMode::Internal, true, now);
        found = false;
        for (const auto& l : v.lines) found = found || l.text == "Last reading 3 days old";
        Check(found, "a kept reading, offline: how old it is");
        w.fetchedUnix = 0;
        v = raduk::app::BuildWeatherView(w, wx::WeatherMode::Internal, true, now);
        found = false;
        for (const auto& l : v.lines) found = found || l.text == "No reading fetched yet";
        Check(found, "none ever: says so");
    }

    if (g_fail) { printf("data_age: %d FAILED\n", g_fail); return 1; }
    printf("data_age: all passed\n");
    return 0;
}
