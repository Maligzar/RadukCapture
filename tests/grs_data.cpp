// grs_data: the Great Red Spot's longitude from a database of published
// measurements, and its transits with the moons' events in one list
// (phase 225, backlog 1.5, PL-13).
//
//   1. A zip read from memory: a deflated .mea and a stored file, by name.
//   2. The .mea records: a centre (RC, and DC in older work with no system
//      digit), the midpoint of the two ends at one moment, across 0/360;
//      another feature left out.
//   3. The table: a line out and back; JUPOS's newest archive found on its
//      page.
//   4. The fit: daily medians (one per UT day, across 0/360); a drift
//      found through scatter, with mislabelled days thrown out; too little
//      data said so.
//   5. The backtest: a steady drift predicts well; the error grows with
//      the horizon; the model's +- read from it, between and past its
//      points, and in minutes (1.65 a degree).
//   6. One answer for two screens: the object panel's RED SPOT row and the
//      main view's dock line read the same NextGrs (215.0: the dock shows
//      the next moment of a pass, the panel the same under its transit); near the
//      meridian, both say so; an old fix said on both; the source line.
//   7. The timeline: the Red Spot, a moon's shadow and a mutual event in
//      time order, overlaps named; what the site cannot see left out.
//   8. The wiring in main.cpp: the dock line and the object panel take the
//      same model from the same place.
#include "sky/GrsData.h"
#include "sky/JupiterTimeline.h"
#include "core/TargetProfile.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace G = raduk::sky::grs;
namespace J = raduk::sky::jupiter;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

static const unsigned char kZip[] = {
    0x50, 0x4b, 0x03, 0x04, 0x14, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x21, 0x00, 0xa7, 0x84, 0xa0, 0x65, 0x65, 0x00,
    0x00, 0x00, 0x12, 0x01, 0x00, 0x00, 0x11, 0x00, 0x00, 0x00, 0x6d, 0x65, 0x61, 0x73, 0x75, 0x72, 0x65, 0x72, 0x73, 0x2f,
    0x41, 0x42, 0x43, 0x2e, 0x6d, 0x65, 0x61, 0xf3, 0x70, 0x09, 0xf2, 0x40, 0x42, 0x0c, 0x0c, 0x0c, 0x0a, 0x1c, 0xc7, 0x9d,
    0x1c, 0x39, 0x83, 0x9c, 0x8d, 0x82, 0x82, 0x15, 0x14, 0x14, 0x14, 0x98, 0x5c, 0x8d, 0x19, 0x18, 0x14, 0x1c, 0x19, 0x18,
    0x76, 0x3a, 0x31, 0x30, 0x2c, 0x70, 0x64, 0x80, 0x80, 0x05, 0x10, 0x45, 0x01, 0xe8, 0x8a, 0x56, 0x60, 0x51, 0xe4, 0x86,
    0xae, 0xe8, 0x0c, 0xb2, 0x22, 0x05, 0x4e, 0x90, 0x22, 0x17, 0x67, 0x05, 0x34, 0x45, 0xbb, 0x50, 0x4c, 0x02, 0x2b, 0x0a,
    0x77, 0x36, 0xf2, 0x0f, 0x73, 0x72, 0x44, 0x52, 0xe4, 0xe1, 0x8c, 0x6c, 0x12, 0x17, 0x56, 0x37, 0x35, 0x6c, 0xc4, 0xa2,
    0x08, 0xc3, 0x4d, 0x0f, 0x1c, 0x60, 0x8a, 0x00, 0x50, 0x4b, 0x03, 0x04, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x21, 0x00, 0xb5, 0x01, 0xaf, 0x0f, 0x0b, 0x00, 0x00, 0x00, 0x0b, 0x00, 0x00, 0x00, 0x0a, 0x00, 0x00, 0x00, 0x72, 0x65,
    0x61, 0x64, 0x6d, 0x65, 0x2e, 0x74, 0x78, 0x74, 0x73, 0x74, 0x6f, 0x72, 0x65, 0x64, 0x20, 0x74, 0x65, 0x78, 0x74, 0x50,
    0x4b, 0x01, 0x02, 0x14, 0x00, 0x14, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x21, 0x00, 0xa7, 0x84, 0xa0, 0x65, 0x65,
    0x00, 0x00, 0x00, 0x12, 0x01, 0x00, 0x00, 0x11, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x6d, 0x65, 0x61, 0x73, 0x75, 0x72, 0x65, 0x72, 0x73, 0x2f, 0x41, 0x42, 0x43, 0x2e, 0x6d,
    0x65, 0x61, 0x50, 0x4b, 0x01, 0x02, 0x14, 0x00, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0x00, 0xb5, 0x01,
    0xaf, 0x0f, 0x0b, 0x00, 0x00, 0x00, 0x0b, 0x00, 0x00, 0x00, 0x0a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x80, 0x01, 0x94, 0x00, 0x00, 0x00, 0x72, 0x65, 0x61, 0x64, 0x6d, 0x65, 0x2e, 0x74, 0x78, 0x74, 0x50, 0x4b,
    0x05, 0x06, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x02, 0x00, 0x77, 0x00, 0x00, 0x00, 0xc7, 0x00, 0x00, 0x00, 0x00, 0x00,
};

// A synthetic table: lon = base + drift * days, scatter, some mislabels.
static std::vector<G::Measure> Synthetic(double fromJd, int days, double base, double degPerDay,
                                         double scatter, int everyBad = 0) {
    std::vector<G::Measure> v;
    unsigned s = 12345;
    auto rnd = [&]() { s = s * 1103515245u + 12345u; return ((s >> 8) & 0xFFFF) / 65535.0 - 0.5; };
    for (int d = 0; d < days; d += 2) {
        for (int k = 0; k < 3; ++k) {
            G::Measure m;
            m.jd = fromJd + d + 0.1 * k;
            m.lon2 = G::Norm360d(base + degPerDay * (m.jd - fromJd) + scatter * rnd());
            m.kind = "centre"; m.source = "test"; m.who = "x";
            v.push_back(m);
        }
        if (everyBad && (d / 2) % everyBad == 0) {   // a whole day mislabelled
            for (auto it = v.end() - 3; it != v.end(); ++it) it->lon2 = G::Norm360d(it->lon2 + 40.0);
        }
    }
    return v;
}

int main() {
    printf("The Red Spot from a database of measurements (phase 225)\n");

    printf("  1. a zip from memory\n");
    const auto ents = raduk::core::zip::List(kZip, sizeof kZip);
    Check(ents.size() == 2 && ents[0].name == "measurers/ABC.mea" && ents[0].method == 8 &&
          ents[1].name == "readme.txt" && ents[1].method == 0, "two entries: one deflated, one stored");
    std::vector<uint8_t> body;
    Check(ents.size() == 2 && raduk::core::zip::Extract(kZip, sizeof kZip, ents[1], body) &&
          std::string(body.begin(), body.end()) == "stored text", "the stored one's bytes");
    Check(ents.size() == 2 && raduk::core::zip::Extract(kZip, sizeof kZip, ents[0], body) && body.size() == ents[0].size,
          "the deflated one inflates to its size");
    Check(raduk::core::zip::List(kZip, 100).empty(), "cut short: not read as a zip");

    printf("  2. the .mea records\n");
    const auto ms = G::ParseMea(body.data(), body.size(), "JUPOS", "ABC.mea");
    for (const auto& m : ms) printf("      %.2f %.2f %s\n", m.jd, m.lon2, m.kind.c_str());
    Check(ms.size() == 4, "four Red Spot figures; the oval's left out", std::to_string(ms.size()));
    if (ms.size() == 4) {
        Check(ms[0].kind == "centre" && std::fabs(ms[0].lon2 - 92.5) < 1e-4 && std::fabs(ms[0].jd - 2461200.25) < 1e-9,
              "a centre (RC), as measured");
        Check(ms[1].kind == "ends" && std::fabs(ms[1].lon2 - 93.0) < 1e-4, "the ends' midpoint: 84 and 102 give 93");
        Check(ms[2].kind == "centre" && std::fabs(ms[2].lon2 - 93.0) < 1e-4, "an old DC record, no system digit");
        Check(ms[3].kind == "ends" && std::fabs(ms[3].lon2 - 1.0) < 1e-4, "ends across 0/360: 355 and 7 give 1");
    }
    const std::string zs((const char*)kZip, sizeof kZip);
    int files = 0;
    const auto fa = G::FromArchive(zs, "JUPOS", &files);
    Check(files == 1 && fa.size() == 4 && fa[0].who == "ABC.mea" && fa[0].source == "JUPOS",
          "the archive: one .mea file, its measurer's name kept");

    printf("  3. the table\n");
    if (!ms.empty()) {
        G::Measure back;
        const std::string line = G::CsvLine(ms[0]);
        Check(G::ParseCsvLine(line, back) && std::fabs(back.jd - ms[0].jd) < 1e-5 && std::fabs(back.lon2 - 92.5) < 0.01 &&
              back.kind == "centre" && back.source == "JUPOS" && back.who == "ABC.mea", "a line out and back", line);
        Check(line.find(",2026-06-08,") != std::string::npos, "the date in words beside the JD", line);
    }
    G::Measure junk;
    Check(!G::ParseCsvLine("jd,date,lon2,kind,source,who", junk) && !G::ParseCsvLine("# note", junk) &&
          !G::ParseCsvLine("12,x,500,centre,JUPOS", junk), "header, comments and nonsense are not rows");
    Check(G::NewestArchive("<a href=\"etc/PosDataMEA-2025-11-02.zip\">old</a> <a href=\"etc/PosDataMEA-2026-08-14.zip\">MEA archive</a>") ==
          "PosDataMEA-2026-08-14.zip", "the newest archive on JUPOS's page");
    Check(G::NewestArchive("<p>nothing here</p>").empty(), "a page without one: none");

    printf("  4. the fit\n");
    {
        std::vector<G::Measure> wrap = { {2461000.3, 359.0, "centre", "t", "a"}, {2461000.4, 1.0, "centre", "t", "b"},
                                         {2461000.45, 2.0, "centre", "t", "c"} };
        const auto d = G::DailyMedians(wrap);
        Check(d.size() == 1 && std::fabs(d[0].lon2 - 1.0) < 1e-9 && d[0].n == 3, "a day's median across 0/360: 1");
        const double drift = 1.7 / J::GrsModel::kMonthDays;
        const auto syn = Synthetic(2461000.5, 300, 350.0, drift, 2.0, 7);
        const auto f = G::FitDrift(syn);
        printf("      days %d kept %d drift %.3f deg/month sd %.2f\n", f.days, f.kept, f.b * J::GrsModel::kMonthDays, f.sd);
        Check(f.ok && std::fabs(f.b * J::GrsModel::kMonthDays - 1.7) < 0.1, "the drift through scatter and 0/360: 1.7 a month");
        Check(f.ok && f.kept < f.days && f.sd < 1.5, "the mislabelled days thrown out");
        const double expect = G::Norm360d(350.0 + drift * (f.x0 - 2461000.5));
        Check(f.ok && std::fabs(G::Wrap180(G::FitLongitude(f, f.x0) - expect)) < 0.5, "the longitude at the newest day");
        const auto few = G::FitDrift(Synthetic(2461000.5, 20, 90.0, drift, 1.0));
        Check(!few.ok && !few.why.empty(), "ten days: no fit, said why", few.why);
        Check(!G::FitDrift({}).ok, "nothing: no fit");
    }

    printf("  5. the backtest and the +-\n");
    {
        const double drift = 1.7 / J::GrsModel::kMonthDays;
        // Ten years, the drift wandering slowly, as the real spot's does.
        std::vector<G::Measure> v;
        unsigned s = 7;
        auto rnd = [&]() { s = s * 1103515245u + 12345u; return ((s >> 8) & 0xFFFF) / 65535.0 - 0.5; };
        double lon = 40.0;
        for (int d = 0; d < 3650; d += 3) {
            lon += 3.0 * (drift + 0.02 * std::sin(d / 400.0));
            v.push_back({ 2457000.5 + d, G::Norm360d(lon + 1.5 * rnd()), "centre", "t", "x" });
        }
        const auto err = G::Backtest(v);
        for (const auto& e : err) printf("      %3.0f days ahead: %.2f deg\n", e.first, e.second);
        Check(err.size() == 6 && err.front().first == 30 && err.back().first == 180, "30 to 180 days ahead");
        Check(err.size() == 6 && err.back().second > err.front().second, "the error grows with the horizon");
        const auto f = G::FitDrift(v);
        auto g = G::ModelFromFit(f, err, "JUPOS");
        Check(g.epochJd == f.x0 && g.err68.size() == 7 && g.err68[0].first == 0, "the model: at the newest day, the table with 0 days first");
        if (g.err68.size() == 7) {
            const double mid = 0.5 * (g.err68[1].second + g.err68[2].second);
            Check(std::fabs(g.Sigma68Deg(g.epochJd + 45) - mid) < 1e-9, "45 days: between 30 and 60");
            Check(g.Sigma68Deg(g.epochJd + 400) >= g.err68.back().second, "past 180 days: not less than at 180");
            Check(std::fabs(g.Sigma68Min(g.epochJd + 30) - g.err68[1].second * 595.677 / 360.0) < 1e-9, "in minutes: 1.65 a degree");
        }
        J::GrsModel rig;   // the owner's figure: no +-
        Check(rig.Sigma68Deg(rig.epochJd + 10) == 0 && J::PlusMinus(0).empty(), "rig.ini's figure: no +- claimed");
        Check(J::PlusMinus(4.6) == "\xC2\xB1" "5 min", "+-5 min");
        Check(G::SourceLine(g).find("JUPOS, 1,217 measurements, newest ") == 0, "the source line", G::SourceLine(g));
        Check(G::SourceLine(rig).find("rig.ini") == 0, "rig.ini's figure named as such", G::SourceLine(rig));
    }

    printf("  6. one answer for the panel and the dock\n");
    {
        const double jd0 = 2461400.0;   // 2026-12-25 12:00 UT
        J::GrsModel g;
        g.epochJd = jd0 - 10; g.lonSysII = 95; g.driftDegPerMonth = 1.7;
        g.source = "JUPOS"; g.measurements = 6311;
        g.err68 = { {0, 0.7}, {30, 1.2}, {60, 1.4}, {90, 1.7} };
        // Move the spot so it is two hours before the meridian.
        const auto m = J::CentralMeridians(jd0);
        g.lonSysII += G::Wrap180(m.sysII + 120.0 * J::kSysIIDegPerMin - g.LongitudeAt(jd0));
        const auto o = J::NextGrs(g, jd0, nullptr);
        Check(!o.nearNow && o.transitJd > jd0 && std::fabs((o.transitJd - jd0) * 1440.0 - 120.0) < 1.0, "next transit two hours on");
        raduk::core::ProfileInput in; in.target = "Jupiter"; in.jd = jd0; in.grs = g; in.eventsCoverToJd = jd0 + 2;
        const auto rows = raduk::core::TargetProfileRows(in);
        std::string rs, nx, src;
        for (size_t i = 0; i < rows.size(); ++i) {
            if (rows[i].label == "RED SPOT") rs = rows[i].text;
            if (rows[i].text.rfind("next: ", 0) == 0) nx = rows[i].text;
            if (rows[i].text.rfind("from ", 0) == 0) src = rows[i].text;
        }
        const std::string dock = J::GrsDockLine(o, jd0);
        Check(rs.find("next on the meridian " + J::HhMm(o.transitJd) + " UTC \xC2\xB1" "1 min, in 2 h 00 min") == 0,
              "the panel: NextGrs's time, its +-", rs);
        // Phase 215.0: two hours before the transit the spot is already on
        // the disc, so the next moment is "well placed", 70 minutes on;
        // the dock and the panel's next line name the same one.
        Check(o.nextSeen && o.next.stage == J::GrsStage::WellPlaced && std::fabs((o.next.jd - jd0) * 1440.0 - 70.0) < 1.0,
              "215.0: the next moment, well placed 70 min on");
        Check(dock == "GRS well placed 1h10m \xC2\xB1" "1m", "the dock: that moment, the same +-", dock);
        Check(nx == "next: well placed " + J::HhMm(o.next.jd) + " UTC \xC2\xB1" "1 min, in 1 h 10 min",
              "the panel's next line: the same moment", nx);
        Check(src == "from JUPOS, 6,311 measurements, newest " + G::IsoDate(g.epochJd), "the panel names the source", src);
        // At the meridian 12 minutes ago.
        J::GrsModel gn = g;
        gn.lonSysII += G::Wrap180(m.sysII - 12.0 * J::kSysIIDegPerMin - gn.LongitudeAt(jd0));
        const auto on = J::NextGrs(gn, jd0, nullptr);
        in.grs = gn;
        std::string rs2;
        for (const auto& r : raduk::core::TargetProfileRows(in)) if (r.label == "RED SPOT") rs2 = r.text;
        Check(on.nearNow && rs2.find("12 min past the meridian") == 0 && J::GrsDockLine(on, jd0).find("GRS CM +12m") == 0,
              "past the meridian: both say 12 minutes", rs2 + " | " + J::GrsDockLine(on, jd0));
        // Not seen within kGrsLookDays (215.0: three days, not one).
        const auto none = J::NextGrs(g, jd0, [](double) { return false; });
        Check(!none.seen && !none.nextSeen && J::GrsDockLine(none, jd0) == "GRS none seen 3d", "none seen: the dock says so", J::GrsDockLine(none, jd0));
        // Ninety days old: amber on the panel, "old fix" on the dock.
        J::GrsModel old = g; old.epochJd = jd0 - 90;
        old.lonSysII += G::Wrap180(g.LongitudeAt(jd0) - old.LongitudeAt(jd0));
        in.grs = old;
        bool amber = false;
        for (const auto& r : raduk::core::TargetProfileRows(in)) amber = amber || (r.amber && r.text.find("90 days old") != std::string::npos);
        const auto oo = J::NextGrs(old, jd0, nullptr);
        Check(amber && oo.stale && J::GrsDockLine(oo, jd0).find(" old fix") != std::string::npos, "90 days old: said on both",
              J::GrsDockLine(oo, jd0));
        Check(J::GrsPassLine(g, o.transitJd).find("(well placed " + J::HhMm(o.transitJd - 50.0 / 1440.0)) != std::string::npos &&
              J::GrsPassLine(g, o.transitJd).find("on the disc " + J::HhMm(o.transitJd - J::kGrsOnDiscMin / 1440.0)) != std::string::npos,
              "the pass: well placed, on the disc", J::GrsPassLine(g, o.transitJd));
    }

    printf("  7. one timeline\n");
    {
        const double jd0 = 2461400.0;
        J::GrsModel g;
        const auto m = J::CentralMeridians(jd0);
        g.epochJd = jd0; g.driftDegPerMonth = 0;
        g.lonSysII = G::Norm360d(m.sysII + 60.0 * J::kSysIIDegPerMin);   // transit an hour on
        const double t = J::NextGrs(g, jd0, nullptr).transitJd;
        J::Event io; io.moon = 1; io.kind = J::Kind::ShadowTransit; io.startJd = t - 20.0 / 1440.0; io.endJd = t + 100.0 / 1440.0;
        J::Event eu; eu.moon = 2; eu.kind = J::Kind::Transit; eu.startJd = jd0 + 5.0 / 24.0; eu.endJd = jd0 + 7.0 / 24.0;
        raduk::sky::phemu::Pick p;
        p.ev.kind = "Occultation"; p.ev.by = 501; p.ev.of = 502; p.ev.greatestJd = jd0 + 6.0 / 24.0;
        p.ev.beginJd = p.ev.greatestJd - 2.0 / 1440.0; p.ev.endJd = p.ev.greatestJd + 2.0 / 1440.0; p.ev.durationMin = 4;
        p.ev.dropPct = 38;
        const auto tl = J::Timeline(jd0, jd0 + 8.0 / 24.0, g, { io, eu }, { p }, nullptr);
        for (const auto& i : tl) printf("      %s\n", J::TimelineLine(i).c_str());
        Check(tl.size() >= 4, "the Red Spot, two moons' events and a mutual event", std::to_string(tl.size()));
        bool ordered = true;
        for (size_t i = 1; i < tl.size(); ++i) ordered = ordered && tl[i - 1].jd <= tl[i].jd;
        Check(ordered, "in time order");
        const J::TimelineItem* grs = nullptr; const J::TimelineItem* mu = nullptr;
        for (const auto& i : tl) {
            if (i.src == J::TimelineItem::Src::RedSpot && !grs) grs = &i;
            if (i.src == J::TimelineItem::Src::Mutual) mu = &i;
        }
        Check(grs && J::TimelineLine(*grs).find("[with: Io shadow transit]") != std::string::npos,
              "the Red Spot's window names Io's shadow on the disc", grs ? J::TimelineLine(*grs) : "");
        Check(mu && mu->text.find("Mutual event: ") == 0 && J::TimelineLine(*mu).find("Europa transit") != std::string::npos,
              "the mutual event, during Europa's transit", mu ? J::TimelineLine(*mu) : "");
        const auto dark = J::Timeline(jd0, jd0 + 8.0 / 24.0, g, { io, eu }, {}, [&](double x) { return x > jd0 + 4.0 / 24.0; });
        bool grsLeft = false;
        for (const auto& i : dark) grsLeft = grsLeft || i.src == J::TimelineItem::Src::RedSpot;
        Check(!grsLeft && !dark.empty(), "a transit the site cannot see is left out; the later ones stay");
    }

    printf("  8. the wiring\n");
    {
        std::string s;
        for (const char* p : { "../src/main.cpp", "src/main.cpp", "../../src/main.cpp", "../../../src/main.cpp" }) {
            std::ifstream in(p, std::ios::binary);
            if (!in) continue;
            s.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            break;
        }
        Check(!s.empty(), "main.cpp read");
        const size_t dock = s.find("preview.SetGrsText(raduk::core::ToWide(raduk::sky::jupiter::GrsDockLine(o, jd))");
        const size_t next = s.rfind("const auto o = raduk::sky::jupiter::NextGrs(grsModel(), jd, up);", dock);
        Check(dock != std::string::npos && next != std::string::npos && dock - next < 400,
              "the dock line: GrsDockLine of NextGrs on grsModel()");
        Check(s.find("pin.grs = grsModel();") != std::string::npos, "the object panel from grsModel() too (TargetProfileRows calls NextGrs)");
        Check(s.find("grsDesk.Have()") != std::string::npos && s.find("grsDesk.Model()") != std::string::npos,
              "grsModel() prefers the database");
    }

    printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
