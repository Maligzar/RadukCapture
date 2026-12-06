// jupiter_sanity: events no moon can do are left out (2026-12-06).
//
// At 11:23 UTC on 2026-12-06 the log said all four shadows were on the
// disc "until about 03:12 UTC": each ran to the cache's far edge, three
// days on, and seven focus sweeps were put off for it. The app's own
// code on fresh Horizons data gives the right events, so the cache was
// bad; this checks such a set is refused and that the time says its day.
#include "sky/JupiterPlan.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

using namespace raduk::sky::jupiter;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
    std::printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what, got.c_str());
    if (!ok) ++g_fail;
}
static Event Ev(int moon, Kind k, double a, double b, bool sk = true, bool ek = true) {
    Event e; e.moon = moon; e.kind = k; e.startJd = a; e.endJd = b; e.startKnown = sk; e.endKnown = ek; return e;
}

int main() {
    std::printf("Jupiter events no moon can do are left out (2026-12-06)\n");
    const double now = 2461380.97431;            // 2026-12-06 11:23 UTC
    const double cover = 2461383.63333;          // 03:12 UTC, 2026-12-09
    {
        // What the log showed: four shadows, started earlier, all ending at the edge.
        std::vector<Event> bad = {
            Ev(1, Kind::ShadowTransit, now - 0.05, cover, true, false),
            Ev(2, Kind::ShadowTransit, now - 0.10, cover, true, false),
            Ev(3, Kind::ShadowTransit, now - 0.20, cover, true, false),
            Ev(4, Kind::ShadowTransit, now - 0.30, cover, true, false),
        };
        Check(OnDisc(now, GrsModel{}, bad).active.size() == 4, "the bad set: four shadows on the disc, as the log said");
        int dropped = 0;
        const auto ok = SaneEvents(bad, &dropped);
        Check(ok.empty() && dropped == 4, "all four are left out", std::to_string(dropped));
        Check(PrimeEndJd(now, GrsModel{}, ok) == now, "so nothing puts the focus off");
    }
    {
        // Real ones: Io's shadow that night (JPL, 2.3 h), and the longest each moon can do.
        std::vector<Event> real = {
            Ev(1, Kind::ShadowTransit, 2461381.0839, 2461381.1788),
            Ev(4, Kind::Transit, 2461382.0, 2461382.0 + 4.8 / 24),
            Ev(3, Kind::Eclipse, 2461382.5, 2461382.5 + 5.0 / 24),
            Ev(2, Kind::ShadowTransit, cover - 0.02, cover, true, false),   // cut at the edge
            Ev(1, Kind::Occultation, now - 0.1, now - 0.05, false, true),   // cut at the start
        };
        int dropped = 0;
        Check(SaneEvents(real, &dropped).size() == real.size() && dropped == 0,
              "real events are all kept, those cut at the table's edges too");
    }
    {
        int dropped = 0;
        const double nan = std::numeric_limits<double>::quiet_NaN();
        SaneEvents({ Ev(1, Kind::ShadowTransit, now, now + 4.0 / 24), Ev(2, Kind::Transit, now, now - 0.01),
                     Ev(3, Kind::Transit, nan, now), Ev(5, Kind::Transit, now, now + 0.01) }, &dropped);
        Check(dropped == 4, "Io for 4 h, a reversed span, a NaN and a fifth moon: all left out", std::to_string(dropped));
    }
    {
        int y, m, d;
        UtDate(2451545.0, y, m, d);
        Check(y == 2000 && m == 1 && d == 1, "J2000.0 is 2000-01-01");
        UtDate(now, y, m, d);
        Check(y == 2026 && m == 12 && d == 6, "the night's moment is 2026-12-06");
        Check(WhenUtc(now + 0.05, now) == "12:35 UTC", "today: the time alone", WhenUtc(now + 0.05, now));
        Check(WhenUtc(cover, now) == "03:12 UTC on 2026-12-09", "another day: with its date", WhenUtc(cover, now));
        const double lateDay = 2461381.5 - 5.0 / 86400;   // 23:59:55 on the 6th
        Check(WhenUtc(lateDay, now) == "00:00 UTC on 2026-12-07", "a time that rounds to midnight takes the next day",
              WhenUtc(lateDay, now));
    }

    if (g_fail) { std::printf("jupiter_sanity: %d FAILED\n", g_fail); return 1; }
    std::printf("jupiter_sanity: all passed\n");
    return 0;
}
