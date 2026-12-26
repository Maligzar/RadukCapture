// target_profile: the target's profile on the object panel, all at once
// (phase 221, roadmap row 10, the owner's pick of 2026-12-24).
//
//   1. The words: compass points, "in 2 h 05 min".
//   2. Any target: where it is in words, rising or setting; nothing when
//      the sky position is not known.
//   3. Mercury, Venus, Mars: how much of the disc is lit; not for Saturn.
//   4. Jupiter: the central meridians (Meeus, as 137 computes them); the
//      Red Spot on the meridian now, or its next transit, the first the
//      site sees; a stale longitude said in amber.
//   4b. Phase 215.0: under it, the next moment of a pass the site sees
//      when that is not the transit (comes into view, well placed, past
//      its best, goes out of view); none near the meridian; after the
//      amber note; a transit in daylight skipped.
//   5. Jupiter's moons: not fetched said in amber; crossing now with when
//      it ends; the next two, in time order, those the site sees.
#include "core/TargetProfile.h"

#include <cstdio>
#include <string>

using namespace raduk::core;
namespace J = raduk::sky::jupiter;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

static std::vector<ProfileRow> g_keep;
static const ProfileRow* Find(std::vector<ProfileRow> rowsIn, const std::string& label, int nth = 0) {
    g_keep = std::move(rowsIn);
    for (const auto& r : g_keep)
        if (r.label == label && nth-- == 0) return &r;
    return nullptr;
}
static std::string All(const std::vector<ProfileRow>& rows) {
    std::string s;
    for (const auto& r : rows) s += (r.label.empty() ? "      " : r.label) + ": " + r.text + (r.amber ? " [amber]" : "") + "\n";
    return s;
}

int main() {
    printf("The target's profile on the object panel (phase 221)\n");
    const double jd0 = 2461400.0;   // 2026-12-25 12:00 UT

    printf("  1. the words\n");
    Check(std::string(CompassPoint(0)) == "N" && std::string(CompassPoint(157)) == "SSE" &&
          std::string(CompassPoint(359)) == "N" && std::string(CompassPoint(270)) == "W" &&
          std::string(CompassPoint(-90)) == "W", "compass points, sixteen of them");
    Check(InHowLong(jd0, jd0 + 125.0 / 1440.0) == "in 2 h 05 min" && InHowLong(jd0, jd0 + 25.0 / 1440.0) == "in 25 min" &&
          InHowLong(jd0, jd0 - 0.01) == "now", "how long until");

    printf("  2. where, for any target\n");
    {
        ProfileInput in; in.target = "Saturn"; in.jd = jd0;
        in.haveSky = true; in.altDeg = 42; in.azDeg = 157; in.climbDegPerMin = 0.1;
        auto r = TargetProfileRows(in);
        const auto* w = Find(r, "WHERE");
        Check(w && w->text == "in the SSE, rising", "rising in the SSE", w ? w->text : "");
        in.altDeg = 15; in.azDeg = 250; in.climbDegPerMin = -0.1;
        w = Find(TargetProfileRows(in), "WHERE");
        Check(w && w->text == "low in the WSW, setting", "low and setting in the WSW", w ? w->text : "");
        in.altDeg = 78; in.climbDegPerMin = 0;
        w = Find(TargetProfileRows(in), "WHERE");
        Check(w && w->text == "high in the WSW", "high, with no trend known: no way said", w ? w->text : "");
        in.haveSky = false;
        Check(TargetProfileRows(in).empty(), "no sky position, and Saturn: nothing to add");
    }

    printf("  3. how it is lit\n");
    {
        ProfileInput in; in.target = "mars"; in.jd = jd0;
        const auto* l = Find(TargetProfileRows(in), "LIT");
        const auto ph = raduk::sky::PlanetPhaseAt("Mars", jd0);
        char want[64]; std::snprintf(want, sizeof want, "%.0f%% of the disc", ph.illuminated * 100.0);
        Check(l && l->text.rfind(want, 0) == 0 && ph.illuminated < 1.0, "Mars: the share lit, from the ephemeris", l ? l->text : "");
        in.target = "Venus";
        Check(Find(TargetProfileRows(in), "LIT") != nullptr, "Venus too");
        in.target = "Saturn";
        Check(Find(TargetProfileRows(in), "LIT") == nullptr, "not Saturn (always above 99%)");
    }

    printf("  4. Jupiter: meridians and the Red Spot\n");
    J::GrsModel g;
    g.lonSysII = 91.0; g.epochJd = jd0 - 10.0; g.driftDegPerMonth = 1.75;
    {
        ProfileInput in; in.target = "Jupiter"; in.jd = jd0; in.grs = g; in.eventsCoverToJd = jd0 + 2;
        auto r = TargetProfileRows(in);
        const auto m = J::CentralMeridians(jd0);
        char want[80]; std::snprintf(want, sizeof want, "System I %.1f\xC2\xB0   II %.1f\xC2\xB0   III %.1f\xC2\xB0", m.sysI, m.sysII, m.sysIII);
        const auto* cm = Find(r, "CENTRAL MERIDIAN");
        Check(cm && cm->text == want, "the three central meridians, as 137 computes them", cm ? cm->text : "");
        const auto t = J::GrsTransits(g, jd0, jd0 + 1.0);
        const auto* rs = Find(r, "RED SPOT");
        const bool near = std::fabs(J::GrsMinutesFromMeridian(g, jd0)) <= J::kGrsWindowMin;
        if (near) {
            Check(rs && rs->text.find("meridian") != std::string::npos, "the Red Spot near the meridian now", rs ? rs->text : "");
        } else {
            Check(rs && !t.empty() && rs->text.find("next on the meridian " + J::HhMm(t[0]) + " UTC") == 0,
                  "the Red Spot's next transit, its time", rs ? rs->text : "");
        }
        bool anyAmber = false;
        for (const auto& x : r) anyAmber = anyAmber || x.amber;
        Check(!anyAmber, "a 10-day-old longitude: no stale note");

        // Shifted so the spot is near the meridian at jd0.
        J::GrsModel gn = g;
        gn.lonSysII = m.sysII - 1.75 * 10.0 / J::GrsModel::kMonthDays + 12.0 * J::kSysIIDegPerMin;
        in.grs = gn;
        rs = Find(TargetProfileRows(in), "RED SPOT");
        Check(rs && rs->text.find("12 min before the meridian") == 0, "12 minutes before the meridian, said so", rs ? rs->text : "");

        // The first transit not seen here: the next one the site sees.
        in.grs = g;
        if (t.size() >= 2) {
            const double skip = t[0];
            in.up = [skip](double x) { return std::fabs(x - skip) > 1e-6; };
            rs = Find(TargetProfileRows(in), "RED SPOT");
            Check(rs && (near || rs->text.find(J::HhMm(t[1])) != std::string::npos),
                  "a transit in daylight is skipped for the next one seen", rs ? rs->text : "");
        }
        in.up = [](double) { return false; };
        rs = Find(TargetProfileRows(in), "RED SPOT");
        Check(rs && (near || rs->text.find("not up here") != std::string::npos), "none seen within a day: said so", rs ? rs->text : "");
        in.up = nullptr;

        J::GrsModel old = g; old.epochJd = jd0 - 75.0;
        in.grs = old;
        auto ro = TargetProfileRows(in);
        const ProfileRow* st = nullptr;
        for (size_t i = 1; i < ro.size(); ++i)
            if (ro[i].amber && ro[i - 1].label == "RED SPOT") st = &ro[i];
        Check(st && st->label.empty() && st->text.find("75 days old") != std::string::npos,
              "a 75-day-old longitude: amber, under the transit row", st ? st->text : "");
    }

    printf("  4b. the Red Spot's next moment (phase 215.0)\n");
    {
        const auto m = J::CentralMeridians(jd0);
        J::GrsModel g5; g5.epochJd = jd0 - 5; g5.driftDegPerMonth = 0;
        auto spotAt = [&](double minBefore) {   // the transit minBefore minutes after jd0
            J::GrsModel x = g5;
            x.lonSysII = J::Norm360(m.sysII + minBefore * J::kSysIIDegPerMin);
            return x;
        };
        ProfileInput in; in.target = "Jupiter"; in.jd = jd0; in.eventsCoverToJd = jd0 + 2;
        auto nextRow = [](const std::vector<ProfileRow>& r, size_t* at) -> const ProfileRow* {
            for (size_t i = 0; i < r.size(); ++i) if (r[i].text.rfind("next: ", 0) == 0) { if (at) *at = i; return &r[i]; }
            return nullptr;
        };
        in.grs = spotAt(200);
        const double t = jd0 + 200.0 / 1440.0;
        auto r = TargetProfileRows(in);
        size_t at = 0;
        const ProfileRow* n = nextRow(r, &at);
        Check(n && n->label.empty() && !n->amber && at > 0 && r[at - 1].label == "RED SPOT" &&
              n->text == "next: comes into view " + J::HhMm(t - J::kGrsOnDiscMin / 1440.0) + " UTC, in 51 min",
              "200 min out: 'next: comes into view', under the transit", All(r));
        Check(at + 1 < r.size() && r[at + 1].text.rfind("from ", 0) == 0, "then the source line");
        in.grs = spotAt(100);
        r = TargetProfileRows(in); n = nextRow(r, nullptr);
        Check(n && n->text.rfind("next: well placed " + J::HhMm(jd0 + 50.0 / 1440.0) + " UTC, in 50 min", 0) == 0,
              "100 min out: well placed next", n ? n->text : "");
        in.grs = spotAt(-70);   // 70 min past the meridian
        r = TargetProfileRows(in); n = nextRow(r, nullptr);
        Check(n && n->text.rfind("next: goes out of view", 0) == 0, "70 min past: goes out of view next", n ? n->text : "");
        in.grs = spotAt(-20);   // inside the window, past the meridian
        r = TargetProfileRows(in); n = nextRow(r, nullptr);
        Check(n && n->text.rfind("next: past its best " + J::HhMm(jd0 + 30.0 / 1440.0), 0) == 0, "20 min past: past its best next",
              n ? n->text : "");
        in.grs = spotAt(12);    // 12 min before: the transit is next, already said
        r = TargetProfileRows(in);
        Check(nextRow(r, nullptr) == nullptr, "12 min before the meridian: no second line for the transit", All(r));
        // Stale: the amber note first, then the next moment.
        J::GrsModel old = spotAt(200); old.epochJd = jd0 - 75;
        in.grs = old;
        r = TargetProfileRows(in);
        n = nextRow(r, &at);
        Check(n && at >= 2 && r[at - 1].amber && r[at - 2].label == "RED SPOT", "stale: RED SPOT, the amber note, then next", All(r));
        // Dusk 40 minutes after the transit: the transit row moves on a
        // pass, and the next moment seen is the spot past its best.
        in.grs = spotAt(200);
        in.up = [t](double x) { return x > t + 40.0 / 1440.0; };
        r = TargetProfileRows(in);
        const auto* rs = Find(r, "RED SPOT");
        n = nextRow(g_keep, nullptr);
        Check(rs && rs->text.find(J::HhMm(t)) == std::string::npos && n && n->text.rfind("next: past its best " + J::HhMm(t + 50.0 / 1440.0), 0) == 0,
              "a transit in daylight: the next seen pass on the row, past its best under it", All(g_keep));
        in.up = nullptr;
    }

    printf("  5. Jupiter's moons\n");
    {
        ProfileInput in; in.target = "Jupiter"; in.jd = jd0; in.grs = g;
        in.eventsCoverToJd = jd0 - 0.1;
        auto r = TargetProfileRows(in);
        const auto* mo = Find(r, "MOONS");
        Check(mo && mo->amber && Find(r, "ON THE DISC") == nullptr, "not fetched: said in amber, nothing claimed", mo ? mo->text : "");

        in.eventsCoverToJd = jd0 + 2.0;
        r = TargetProfileRows(in);
        const auto* od = Find(r, "ON THE DISC");
        Check(od && od->text == "no moon or shadow crossing now" && !Find(r, "NEXT"), "fetched, nothing on: said so", od ? od->text : "");

        auto ev = [&](int moon, J::Kind k, double fromMin, double toMin) {
            J::Event e; e.moon = moon; e.kind = k; e.startJd = jd0 + fromMin / 1440.0; e.endJd = jd0 + toMin / 1440.0; return e;
        };
        in.events = { ev(1, J::Kind::ShadowTransit, -30, 60), ev(2, J::Kind::Occultation, -10, 20),
                      ev(3, J::Kind::Transit, 300, 420), ev(4, J::Kind::Eclipse, 90, 200), ev(1, J::Kind::Transit, 50, 130) };
        r = TargetProfileRows(in);
        od = Find(r, "ON THE DISC");
        Check(od && od->text == "Io shadow transit until " + J::HhMm(jd0 + 60.0 / 1440.0) + " UTC",
              "Io's shadow on the disc, until when; an occultation is not on the disc", od ? od->text : "");
        const auto* n1 = Find(r, "NEXT");
        size_t at = 0;
        for (size_t i = 0; i < g_keep.size(); ++i) if (&g_keep[i] == n1) at = i;
        Check(n1 && n1->text.find("Io transit") == 0 && n1->text.find("in 50 min") != std::string::npos,
              "next: Io's transit in 50 minutes, first in time", n1 ? n1->text : "");
        Check(n1 && at + 1 < g_keep.size() && g_keep[at + 1].label.empty() && g_keep[at + 1].text.find("Callisto eclipse") == 0 &&
              (at + 2 == g_keep.size()),
              "then Callisto's eclipse; two at most", at + 1 < g_keep.size() ? g_keep[at + 1].text : "");
        in.up = [&](double x) { return x > jd0 + 140.0 / 1440.0; };   // Io's transit (50 to 130 min) all before
        r = TargetProfileRows(in);
        n1 = Find(r, "NEXT");
        Check(n1 && n1->text.find("Callisto eclipse") == 0, "an event the site cannot see is left out", n1 ? n1->text : "");
        printf("%s", All(r).c_str());
    }

    printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
