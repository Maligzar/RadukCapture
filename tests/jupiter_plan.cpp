// ============================================================
//  Phase 144: Jupiter's events put to work (src/sky/JupiterPlan.h)
//
//    1. The Red Spot's distance from the meridian in minutes: zero at
//       the transit phase 137 finds, signed, and moving at System II's
//       rate; inside the window at +-40 min, outside at +-60.
//    2. What is on the disc: a shadow transit is prime, an occultation
//       alone is not, and the line says what is there.
//    3. When a prime spell ends: the Red Spot's window, or the latest
//       transit under way.
//    4. The assistant's lines: time order, and only what the site sees.
//    5. Phase 215.0, the Red Spot's next moment: a pass's five moments at
//       their offsets from the transit (the limbs 2h29m away, well placed
//       +-50 min); the next one after now; one the site cannot see (a
//       transit in daylight) skipped for the next it can; the dock's words.
// ============================================================

#include "sky/JupiterPlan.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::sky::jupiter;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static std::string F(double v, int d = 2) { char b[48]; snprintf(b, sizeof(b), "%.*f", d, v); return b; }
static constexpr double kMin = 1.0 / 1440.0;

int main() {
    printf("Jupiter plan (phase 144)\n");
    const GrsModel g;   // the defaults: 91 deg on 2026-06-01
    const double from = JdFromIsoDate("2026-12-01");
    const auto tr = GrsTransits(g, from, from + 1.0);
    if (tr.empty()) { printf("  [FAIL] no Red Spot transit found to work from\n"); return 1; }
    const double t = tr.front();

    printf("\n1. The Red Spot against the meridian\n");
    Check(std::fabs(GrsMinutesFromMeridian(g, t)) < 0.1, "zero at the transit", F(GrsMinutesFromMeridian(g, t), 3));
    Check(std::fabs(GrsMinutesFromMeridian(g, t + 30 * kMin) - 30) < 0.2, "+30 min half an hour after",
          F(GrsMinutesFromMeridian(g, t + 30 * kMin)));
    Check(std::fabs(GrsMinutesFromMeridian(g, t - 30 * kMin) + 30) < 0.2, "-30 min half an hour before",
          F(GrsMinutesFromMeridian(g, t - 30 * kMin)));
    const std::vector<Event> none;
    Check(OnDisc(t + 40 * kMin, g, none).grsNear && OnDisc(t - 40 * kMin, g, none).grsNear,
          "inside the window at +-40 min");
    Check(!OnDisc(t + 60 * kMin, g, none).grsNear && !OnDisc(t - 60 * kMin, g, none).grsNear,
          "outside it at +-60 min");
    Check(!OnDisc(t + 5 * 60 * kMin, g, none).Prime(), "half a rotation away, nothing prime");

    printf("\n2. What is on the disc\n");
    std::vector<Event> ev;
    ev.push_back({1, Kind::ShadowTransit, t + 120 * kMin, t + 240 * kMin});
    ev.push_back({2, Kind::Occultation,   t + 180 * kMin, t + 210 * kMin});
    ev.push_back({3, Kind::Transit,       t + 20 * kMin,  t + 70 * kMin});
    {
        const DiscState d = OnDisc(t + 195 * kMin, g, ev);
        Check(d.active.size() == 2 && d.Prime(), "a shadow transit with an occultation is prime");
        Check(DiscLine(d) == "Io shadow transit; Europa occultation", "the line names both", "'" + DiscLine(d) + "'");
    }
    {
        std::vector<Event> occ{ev[1]};
        Check(!OnDisc(t + 195 * kMin, g, occ).Prime(), "an occultation alone is not");
    }
    {
        const std::string l = DiscLine(OnDisc(t + 12 * kMin, g, none));
        Check(l == "Red Spot 12 min past the meridian", "the Red Spot's line", "'" + l + "'");
        const std::string b = DiscLine(OnDisc(t - 25 * kMin, g, none));
        Check(b == "Red Spot 25 min before the meridian", "and before it", "'" + b + "'");
        Check(DiscLine(OnDisc(t + 300 * kMin, g, none)).empty(), "empty when nothing is there");
    }

    printf("\n3. When a spell ends\n");
    Check(std::fabs((PrimeEndJd(t, g, none) - t) / kMin - 50) < 0.5, "the Red Spot's window: 50 min after the transit",
          F((PrimeEndJd(t, g, none) - t) / kMin, 1) + " min");
    Check(std::fabs((PrimeEndJd(t + 30 * kMin, g, ev) - t) / kMin - 70) < 0.01,
          "Ganymede's transit outlasts the Red Spot's window", F((PrimeEndJd(t + 30 * kMin, g, ev) - t) / kMin, 1) + " min");
    Check(std::fabs((PrimeEndJd(t + 150 * kMin, g, ev) - t) / kMin - 240) < 0.01, "Io's shadow ends the spell at 240 min");
    Check(PrimeEndJd(t + 300 * kMin, g, ev) == t + 300 * kMin, "not prime: the moment itself");

    printf("\n4. The assistant's lines\n");
    {
        const auto all = TonightLines(t - 120 * kMin, 12.0, g, ev, nullptr);
        // Two Red Spot transits (t and one rotation later) and three events.
        Check(all.size() == 5, "two transits and three events in 12 hours", std::to_string(all.size()));
        Check(!all.empty() && all.front().rfind("Red Spot on the meridian", 0) == 0, "time order: the Red Spot first");
        Check(all.size() > 1 && all[1].rfind("Ganymede transit", 0) == 0, "then Ganymede's transit", all.size() > 1 ? all[1] : "");
        const auto seen = TonightLines(t - 120 * kMin, 12.0, g, ev,
                                       [&](double jd) { return jd < t + 5.0 / 24.0; });
        Check(seen.size() == 4, "the second transit, Jupiter set, is left out", std::to_string(seen.size()));
        const auto later = TonightLines(t + 300 * kMin, 1.0, g, ev, nullptr);
        Check(later.empty(), "an empty hour gives no lines");
    }

    printf("\n5. The Red Spot's next moment (phase 215.0)\n");
    {
        // The same spot as g, measured 5 days ago, so no "old fix".
        GrsModel g5 = g; g5.epochJd = from - 5; g5.lonSysII = g.LongitudeAt(g5.epochJd);
        Check(std::fabs(GrsMinutesFromMeridian(g5, t)) < 0.01, "the same spot, a fresh fix: the same transit");
        Check(std::fabs(kGrsOnDiscMin - 148.9) < 0.1, "the limb a quarter turn from the meridian: 2h29m", F(kGrsOnDiscMin, 2) + " min");
        const auto ev5 = GrsEvents(g5, t - 200 * kMin, t + 200 * kMin);
        bool shape = ev5.size() == 5;
        const GrsStage want[5] = { GrsStage::IntoView, GrsStage::WellPlaced, GrsStage::Meridian, GrsStage::PastBest, GrsStage::OutOfView };
        const double off[5] = { -kGrsOnDiscMin, -50, 0, 50, kGrsOnDiscMin };
        for (size_t i = 0; shape && i < 5; ++i)
            shape = ev5[i].stage == want[i] && std::fabs((ev5[i].jd - t) / kMin - off[i]) < 0.01 && ev5[i].transitJd == t;
        Check(shape, "one pass: five moments, in order, at their offsets", std::to_string(ev5.size()));
        const auto edge = GrsEvents(g5, t + 100 * kMin, t + 160 * kMin);
        Check(edge.size() == 1 && edge[0].stage == GrsStage::OutOfView, "a window holding only the pass's end gives that end");

        const auto a = NextGrs(g5, t - 200 * kMin, nullptr);
        Check(a.nextSeen && a.next.stage == GrsStage::IntoView && std::fabs((a.next.jd - t) / kMin + kGrsOnDiscMin) < 0.01,
              "200 min before: next it comes into view");
        Check(GrsDockLine(a, t - 200 * kMin) == "GRS into view 0h51m", "the dock says so", GrsDockLine(a, t - 200 * kMin));
        const auto b = NextGrs(g5, t + 10 * kMin, nullptr);
        Check(b.nearNow && b.next.stage == GrsStage::PastBest && std::fabs((b.next.jd - t) / kMin - 50) < 0.01,
              "10 min past the meridian: next, past its best");
        Check(GrsDockLine(b, t + 10 * kMin) == "GRS CM +10m", "the dock still says where it is", GrsDockLine(b, t + 10 * kMin));
        const auto c = NextGrs(g5, t + 60 * kMin, nullptr);
        Check(c.next.stage == GrsStage::OutOfView && GrsDockLine(c, t + 60 * kMin) == "GRS out of view 1h29m",
              "60 min past: out of view next", GrsDockLine(c, t + 60 * kMin));
        Check(!c.nearNow && c.transitJd > t + 9 * 60 * kMin, "and the transit row moves to the next pass");
        const auto d = NextGrs(g5, t - 40 * kMin, nullptr);
        Check(d.next.stage == GrsStage::Meridian && GrsDockLine(d, t - 40 * kMin) == "GRS CM -40m",
              "40 min before: the meridian is next; the dock counts to it", GrsDockLine(d, t - 40 * kMin));

        // Dusk 40 minutes after the transit: the transit is in daylight.
        auto dusk = [&](double jd) { return jd > t + 40 * kMin; };
        const auto e = NextGrs(g5, t - 200 * kMin, dusk);
        Check(e.nextSeen && e.next.stage == GrsStage::PastBest && e.next.transitJd == t,
              "a transit in daylight: the next moment seen is past its best");
        Check(e.seen && e.transitJd > t + 9 * 60 * kMin, "and the next transit seen is the next pass");
        Check(GrsDockLine(e, t - 200 * kMin) == "GRS past best 4h10m", "the dock names it", GrsDockLine(e, t - 200 * kMin));
        // A whole pass in daylight: the next pass's first moment.
        auto day = [&](double jd) { return std::fabs(jd - t) > 160 * kMin; };
        const auto f = NextGrs(g5, t - 200 * kMin, day);
        Check(f.nextSeen && f.next.stage == GrsStage::IntoView && f.next.transitJd > t + 9 * 60 * kMin,
              "a whole pass in daylight: the next pass coming into view");
        // Never seen: none, said so, but the next at all still known.
        const auto n = NextGrs(g5, t - 200 * kMin, [](double) { return false; });
        Check(!n.nextSeen && n.next.jd > 0 && GrsDockLine(n, t - 200 * kMin) == "GRS none seen 3d",
              "none seen in three days: said so", GrsDockLine(n, t - 200 * kMin));
        // The +- from the database rides along.
        GrsModel gd = g5; gd.err68 = { {0, 2.0}, {400, 2.0} };   // 2 deg: 3.3 min
        Check(GrsDockLine(NextGrs(gd, t - 200 * kMin, nullptr), t - 200 * kMin) == "GRS into view 0h51m \xC2\xB1" "3m",
              "with the database's +-", GrsDockLine(NextGrs(gd, t - 200 * kMin, nullptr), t - 200 * kMin));
    }

    printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
