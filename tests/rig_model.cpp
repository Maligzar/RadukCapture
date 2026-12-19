// ============================================================
//  Phase 205.0: the rig model (core/RigModel.h)
//
//    1. Bands: median and 90th percentile per altitude band and side of
//       the meridian; the band past twice the best is flagged; a band
//       short of samples is never flagged.
//    2. Hardware only: an emulator session's rows are dropped and counted.
//    3. Bad values (altitude 200, error -1, the EAF's -273) are dropped.
//    4. Locked hours: a gap longer than three typical intervals is not
//       counted as held time.
//    5. Confidence: one night is "one night only", two are confident.
//    6. Error against azimuth rate: a planted 0.5" per 10 deg/h is
//       recovered; a narrow rate span is not confident.
//    7. Lock losses go to the band of the last locked sample before them;
//       one with no sample in the two minutes before is counted, not placed.
//    8. Cooling per night, the camera's lead, and focus steps per hour
//       only when both the focus slope and the cooling are confident.
//    9. Load: only SELECTs; a failed query leaves a note and the rest
//       loads; no align_point table reads as "not recorded"; an unreadable
//       session table fails the load.
//   10. The recorded night of 2026-12-11/12 (tests/data/rig_model, every
//       12th locked sample): the band figures match an independent
//       computation, west 50-60 needs help, and no term is confident.
// ============================================================

#include "core/RigModel.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace rm = raduk::core::rigmodel;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static bool Near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }
static std::string F(double v) { char b[32]; std::snprintf(b, sizeof b, "%.4f", v); return b; }

static const rm::Band* FindBand(const rm::Model& m, char side, int lo) {
    for (const auto& b : m.bands) if (b.side == side && b.lo == lo) return &b;
    return nullptr;
}

// Two hardware sessions on two evenings, a day apart; one emulator session.
static const int64_t kNight1 = 1797036446307LL;            // 2026-12-12 00:47 UTC
static const int64_t kNight2 = kNight1 + 86400000LL;
static const int64_t kEmu    = kNight1 + 3600000LL;

// n samples, 1 s apart from t0, at a fixed alt and an az that moves at azRate deg/h.
static void AddRun(rm::Inputs& in, int64_t session, int64_t t0, int n, double alt, double az0,
                   double azRate, double err) {
    for (int i = 0; i < n; ++i)
        in.track.push_back({session, t0 + i * 1000LL, alt, az0 + azRate * i / 3600.0, err});
}

static void TestBands() {
    printf("\n1-5. Bands, hardware only, bad values, locked hours, confidence\n");
    rm::Inputs in;
    in.hardware = {kNight1, kNight2};
    // East 40-50: 1.0" on both nights. West 60-70: 3.0" on night 1 only.
    AddRun(in, kNight1, kNight1 + 1000, 700, 45.0, 120.0, 10.0, 1.0);
    AddRun(in, kNight2, kNight2 + 1000, 700, 45.0, 120.0, 10.0, 1.0);
    AddRun(in, kNight1, kNight1 + 2000000, 700, 65.0, 200.0, 60.0, 3.0);
    // East 20-30: 5.0", too few samples to judge.
    AddRun(in, kNight1, kNight1 + 4000000, 50, 25.0, 100.0, 10.0, 5.0);
    // The emulator's rows, and bad values.
    AddRun(in, kEmu, kEmu + 1000, 300, 45.0, 120.0, 10.0, 9.0);
    in.track.push_back({kNight1, kNight1 + 5000000, 200.0, 100.0, 1.0});
    in.track.push_back({kNight1, kNight1 + 5000001, 45.0, 100.0, -1.0});
    // A gap: 100 samples an hour after the east run on night 2.
    AddRun(in, kNight2, kNight2 + 1000 + 700000 + 3600000, 100, 45.0, 121.0, 10.0, 1.0);

    rm::Model m = rm::Fit(in);
    const rm::Band* e40 = FindBand(m, 'E', 40);
    const rm::Band* w60 = FindBand(m, 'W', 60);
    const rm::Band* e20 = FindBand(m, 'E', 20);
    Check(e40 && w60 && e20, "the three bands are found");
    if (!e40 || !w60 || !e20) return;
    Check(e40->samples == 1500 && Near(e40->median, 1.0, 1e-9), "east 40-50: 1500 samples at 1.0\"", std::to_string(e40->samples));
    Check(Near(w60->median, 3.0, 1e-9) && Near(w60->p90, 3.0, 1e-9), "west 60-70: 3.0\" median and 90%");
    Check(m.dropped == 302, "300 emulator rows and 2 bad rows dropped", std::to_string(m.dropped));
    Check(e40->conf == rm::Confidence::Confident, "east 40-50 on two nights is confident");
    Check(w60->conf == rm::Confidence::OneNight, "west 60-70 on one night is one night only");
    Check(e20->conf == rm::Confidence::NotEnough && !e20->needsHelp, "50 samples: not enough, so not flagged even at 5\"");
    Check(w60->needsHelp && !e40->needsHelp, "west 60-70 at three times the best band needs help");
    // East 40-50 held 699 s on each night plus 99 s after the gap: the hour between is not held.
    Check(Near(e40->hours, (699 + 699 + 99) / 3600.0, 1e-6), "the hour-long gap is not counted as locked", F(e40->hours));
    Check(Near(e40->azRate, 10.0, 0.01) && Near(w60->azRate, 60.0, 0.01), "azimuth rates read from the samples",
          F(e40->azRate) + " " + F(w60->azRate));
    Check(m.nights == 2, "two nights (the emulator's is not one)", std::to_string(m.nights));
}

static void TestRateFit() {
    printf("\n6. Error against azimuth rate\n");
    rm::Inputs in;
    in.hardware = {kNight1, kNight2};
    // Minutes at rates 5..95 deg/h, error 1 + 0.05 x rate.
    int k = 0;
    for (int64_t s : {kNight1, kNight2})
        for (int rate = 5; rate <= 95; rate += 2, ++k)
            AddRun(in, s, s + k * 120000LL, 60, 50.0, 100.0, rate, 1.0 + 0.05 * rate);
    rm::Model m = rm::Fit(in);
    Check(m.rate.minutes >= 60, "enough locked minutes", std::to_string(m.rate.minutes));
    Check(Near(m.rate.Per10(), 0.5, 0.01), "0.5\" per 10 deg/h recovered", F(m.rate.Per10()));
    Check(Near(m.rate.intercept, 1.0, 0.02), "1.0\" at zero rate recovered", F(m.rate.intercept));
    Check(m.rate.conf == rm::Confidence::Confident, "two nights, wide span: confident", m.rate.why);

    rm::Inputs narrow;
    narrow.hardware = {kNight1, kNight2};
    k = 0;
    for (int64_t s : {kNight1, kNight2})
        for (int i = 0; i < 40; ++i, ++k)
            AddRun(narrow, s, s + k * 120000LL, 60, 50.0, 100.0, 10.0 + (i % 5), 1.0);
    rm::Model n = rm::Fit(narrow);
    Check(n.rate.conf == rm::Confidence::NotEnough && n.rate.why.find("spans") != std::string::npos,
          "a 4 deg/h span is not enough", n.rate.why);
}

static void TestLosses() {
    printf("\n7. Lock losses\n");
    rm::Inputs in;
    in.hardware = {kNight1};
    AddRun(in, kNight1, kNight1 + 1000, 700, 65.0, 200.0, 60.0, 3.0);
    in.losses.push_back({kNight1, kNight1 + 1000 + 699000 + 30000, "lost"});      // 30 s after the last sample
    in.losses.push_back({kNight1, kNight1 + 1000 + 699000 + 600000, "abandoned"}); // ten minutes after
    in.losses.push_back({kNight1, kNight1 + 500, "yielded"});                      // not a loss
    in.losses.push_back({kEmu, kEmu + 1000, "lost"});                              // the emulator's
    rm::Model m = rm::Fit(in);
    const rm::Band* w60 = FindBand(m, 'W', 60);
    Check(m.lost == 1 && m.abandoned == 1, "one lost, one abandoned counted");
    Check(w60 && w60->losses == 1, "only the loss within two minutes is placed in its band");
    Check(w60 && Near(w60->lossesPerHour, 1.0 / (699 / 3600.0), 1e-6), "losses per locked hour");
}

static std::string Sweep(const std::string& id, int64_t unix, double tempC, int settled) {
    char b[400];
    std::snprintf(b, sizeof b,
        "{\"kind\":\"sweep\",\"id\":\"%s\",\"unix\":%lld,\"at\":{\"target\":\"Jupiter\",\"filter\":\"UV/IR cut\","
        "\"focuser_temp_c\":%.1f,\"rig\":\"sky\"},\"start\":%d,\"result\":%d}\n"
        "{\"kind\":\"followup\",\"sweep\":\"%s\",\"settled\":%d,\"moved_from_result\":10}\n",
        id.c_str(), (long long)unix, tempC, settled, settled, id.c_str(), settled);
    return b;
}

static void TestCoolingAndWalk() {
    printf("\n8. Cooling, and focus steps per hour\n");
    rm::Inputs in;
    in.hardware = {kNight1, kNight2};
    for (int64_t s : {kNight1, kNight2})
        for (int i = 0; i <= 240; ++i) {          // four hours, a reading a minute, 1 C per hour down
            const int64_t t = s + i * 60000LL;
            in.temps.push_back({s, t, "focuser", 15.0 - i / 60.0});
            in.temps.push_back({s, t, "camera", 20.0 - i / 60.0});
        }
    in.temps.push_back({kNight1, kNight1 + 1, "focuser", -273.0});   // the EAF that cannot read
    // Focus: -100 steps per C, three points a night over 2-3 C, two nights.
    const int64_t u1 = kNight1 / 1000, u2 = kNight2 / 1000;
    for (int i = 0; i < 3; ++i) {
        in.focusHistory += Sweep("a" + std::to_string(i), u1 + i * 3600, 15.0 - i, 150000 + 100 * i);
        in.focusHistory += Sweep("b" + std::to_string(i), u2 + i * 3600, 14.0 - i, 152000 + 100 * i);
    }
    rm::Model m = rm::Fit(in);
    Check(m.cooling.nights.size() == 2 && Near(m.cooling.ratePerHour, -1.0, 0.02), "1 C per hour of cooling on each night",
          F(m.cooling.ratePerHour));
    Check(Near(m.cooling.cameraLead, 5.0, 1e-6), "the camera 5 C above the focuser", F(m.cooling.cameraLead));
    Check(m.cooling.conf == rm::Confidence::Confident, "two nights of cooling: confident");
    Check(m.dropped == 1, "the -273 reading dropped", std::to_string(m.dropped));
    Check(m.focus.size() == 1 && m.focus[0].confident && Near(m.focus[0].slope, -100.0, 1e-6),
          "FocusTempModel: -100 steps per C, confident", m.focus.empty() ? "" : F(m.focus[0].slope) + " " + m.focus[0].why);
    Check(Near(m.stepsPerHour, 100.0, 2.0), "focus walks about 100 steps per hour", F(m.stepsPerHour));

    // A second target, confident, at three times the slope and the other sign: no slope is usable.
    rm::Inputs two = in;
    for (int i = 0; i < 3; ++i) {
        std::string a = Sweep("c" + std::to_string(i), u1 + i * 3600 + 60, 15.0 - i, 150000 - 300 * i);
        std::string b = Sweep("d" + std::to_string(i), u2 + i * 3600 + 60, 14.0 - i, 152000 - 300 * i);
        for (std::string* x : {&a, &b}) { size_t p = x->find("Jupiter"); x->replace(p, 7, "Saturn"); }
        two.focusHistory += a + b;
    }
    rm::Model t2 = rm::Fit(two);
    Check(t2.focus.size() == 2 && !t2.focusDisagree.empty() && !std::isfinite(t2.stepsPerHour),
          "two targets at -100 and +300 steps per C: neither used", t2.focusDisagree);

    rm::Inputs one = in;
    one.temps.erase(std::remove_if(one.temps.begin(), one.temps.end(),
                                   [](const rm::TempRow& t) { return t.session == kNight2; }), one.temps.end());
    rm::Model n = rm::Fit(one);
    Check(n.cooling.conf == rm::Confidence::OneNight && !std::isfinite(n.stepsPerHour),
          "one night of cooling: no steps per hour");
}

// A database behind a Query: each table's rows, chosen by the FROM clause.
struct FakeDb {
    std::vector<std::string> asked;
    std::map<std::string, rm::Rows> tables;
    std::set<std::string> failing;
    bool Query(const std::string& sql, rm::Rows& out) {
        asked.push_back(sql);
        out.clear();
        for (const auto& [name, rows] : tables) {
            if (sql.find("FROM " + name + " ") == std::string::npos && sql.find("FROM " + name + ";") == std::string::npos) continue;
            if (failing.count(name)) return false;
            out = rows;
            return true;
        }
        if (sql.find("sqlite_master") != std::string::npos) {
            for (const auto& [name, rows] : tables) out.push_back({name});
            return true;
        }
        return !failing.count("*");
    }
};

static void TestLoad() {
    printf("\n9. Load\n");
    FakeDb db;
    const std::string s1 = std::to_string(kNight1), sE = std::to_string(kEmu);
    db.tables["session"] = {{s1}};
    db.tables["track_sample"] = {{s1, std::to_string(kNight1 + 1000), "45.0", "120.0", "1.5"},
                                 {s1, std::to_string(kNight1 + 2000), "45.0", "120.003", "1.7"}};
    db.tables["lock_event"] = {{s1, std::to_string(kNight1 + 3000), "lost"}};
    db.tables["temperature"] = {{s1, std::to_string(kNight1 + 1000), "focuser", "12"}};
    db.tables["pointing"] = {{s1, std::to_string(kNight1 + 1000), "Saturn", "{\"miss_deg\": \"0.0112\", \"kind\": \"arrive\"}"},
                             {sE, std::to_string(kNight1 + 1000), "Saturn", "not json"}};
    db.tables["focus_sweep"] = {{sE, "{\"kind\":\"sweep\",\"id\":\"emu\"}"}};
    db.tables["focus_followup"] = {};
    db.failing = {"focus_followup"};
    rm::Inputs in;
    std::string why;
    auto q = [&db](const std::string& sql, rm::Rows& out) { return db.Query(sql, out); };
    const bool ok = rm::Load(q, in, why);
    Check(ok, "loads", why);
    bool onlySelect = true;
    for (const auto& s : db.asked) if (s.rfind("SELECT ", 0) != 0) onlySelect = false;
    Check(onlySelect && !db.asked.empty(), "every statement is a SELECT", std::to_string(db.asked.size()));
    Check(in.hardware.size() == 1 && in.track.size() == 2 && in.losses.size() == 1 && in.temps.size() == 1,
          "sessions, samples, losses and temperatures read");
    Check(in.gotos.size() == 1 && Near(in.gotos[0].missDeg, 0.0112, 1e-9), "the arrival's miss read from its row; bad JSON skipped");
    Check(in.focusHistory.empty(), "the emulator session's sweep is not in the history");
    Check(in.notes.size() == 1 && in.notes[0].find("focus_followup") != std::string::npos, "the failed query is noted, the rest loaded");
    Check(in.alignPoints == -1, "no align_point table: not recorded");

    db.tables["align_point"] = {{"7"}};
    rm::Inputs in2;
    rm::Load(q, in2, why);
    Check(in2.alignPoints == 7, "with align_point: its count", std::to_string(in2.alignPoints));

    FakeDb dead;
    dead.failing = {"*"};
    rm::Inputs in3;
    auto q3 = [&dead](const std::string& sql, rm::Rows& out) { return dead.Query(sql, out); };
    Check(!rm::Load(q3, in3, why) && !why.empty(), "an unreadable session table fails the load", why);
}

// ── The recorded night ──────────────────────────────────────

static std::vector<std::vector<std::string>> Csv(const std::string& name) {
    std::filesystem::path p = std::filesystem::path(__FILE__).parent_path() / "data" / "rig_model" / name;
    std::ifstream f(p);
    std::vector<std::vector<std::string>> rows;
    std::string line;
    bool header = true;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (header) { header = false; continue; }
        std::vector<std::string> r;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) r.push_back(cell);
        rows.push_back(r);
    }
    return rows;
}

static void TestRecordedNight() {
    printf("\n10. The recorded night of 2026-12-11/12\n");
    rm::Inputs in;
    for (const auto& r : Csv("session.csv")) if (r.size() >= 2 && r[1] == "sky") in.hardware.insert(rm::ToI(r[0]));
    for (const auto& r : Csv("track_locked.csv"))
        if (r.size() >= 5) in.track.push_back({rm::ToI(r[0]), rm::ToI(r[1]), rm::ToD(r[2]), rm::ToD(r[3]), rm::ToD(r[4])});
    for (const auto& r : Csv("lock_loss.csv")) if (r.size() >= 3) in.losses.push_back({rm::ToI(r[0]), rm::ToI(r[1]), r[2]});
    for (const auto& r : Csv("temperature.csv"))
        if (r.size() >= 4) in.temps.push_back({rm::ToI(r[0]), rm::ToI(r[1]), r[2], rm::ToD(r[3])});
    for (const auto& r : Csv("goto_arrive.csv"))
        if (r.size() >= 4) in.gotos.push_back({rm::ToI(r[0]), rm::ToI(r[1]), r[2], rm::ToD(r[3])});
    {
        std::ifstream f(std::filesystem::path(__FILE__).parent_path() / "data" / "rig_model" / "focus_history.jsonl");
        std::stringstream ss; ss << f.rdbuf(); in.focusHistory = ss.str();
    }
    Check(in.track.size() > 2000, "the fixture loaded", std::to_string(in.track.size()));

    // The fixture keeps every 12th sample, so the sample minimums are scaled to match.
    rm::Rules r;
    r.bandSamples = 50;
    r.minuteSamples = 4;
    rm::Model m = rm::Fit(in, r);

    // Expected figures from an independent computation on the same fixture (numpy).
    struct Want { char side; int lo; int n; double hours, median, p90; int losses; };
    const Want want[] = {
        {'E', 40, 247, 0.858, 1.444, 3.213, 0}, {'E', 50, 718, 2.497, 1.892, 4.535, 8},
        {'E', 30, 168, 0.591, 1.815, 4.446, 12}, {'W', 40, 184, 0.639, 1.252, 2.538, 1},
        {'W', 50, 70, 0.238, 3.106, 6.955, 2},  {'W', 60, 16, 0.056, 5.705, 12.544, 1},
    };
    for (const auto& w : want) {
        const rm::Band* b = FindBand(m, w.side, w.lo);
        char what[96];
        std::snprintf(what, sizeof what, "%s %d-%d: n, hours, median, 90%%, losses", w.side == 'E' ? "east" : "west", w.lo, w.lo + 10);
        Check(b && b->samples == w.n && Near(b->hours, w.hours, 0.002) && Near(b->median, w.median, 0.002) &&
              Near(b->p90, w.p90, 0.002) && b->losses == w.losses, what,
              b ? (std::to_string(b->samples) + " " + F(b->hours) + " " + F(b->median) + " " + F(b->p90) + " " + std::to_string(b->losses)) : "missing");
    }
    const rm::Band* w50 = FindBand(m, 'W', 50);
    const rm::Band* w60 = FindBand(m, 'W', 60);
    const rm::Band* e50 = FindBand(m, 'E', 50);
    Check(e50 && w60 && Near(e50->azRate, 22.64, 0.05) && Near(w60->azRate, 41.61, 0.05),
          "azimuth rates from each minute's ends match (22.6 and 41.6 deg/h)", e50 && w60 ? F(e50->azRate) + " " + F(w60->azRate) : "");
    Check(w50 && w50->needsHelp, "west 50-60 needs help (over twice west 40-50's 1.25\")");
    Check(w60 && w60->conf == rm::Confidence::NotEnough && !w60->needsHelp, "west 60-70: 16 samples in the fixture, not judged");
    int flagged = 0;
    for (const auto& b : m.bands) if (b.needsHelp) ++flagged;
    Check(flagged == 1, "no other band is flagged", std::to_string(flagged));
    Check(m.lost == 23 && m.abandoned == 4, "23 lost and 4 abandoned");
    Check(m.rate.conf == rm::Confidence::OneNight && m.rate.minutes == 438, "the rate fit is one night only", std::to_string(m.rate.minutes));
    bool anyConfident = m.rate.conf == rm::Confidence::Confident || m.cooling.conf == rm::Confidence::Confident ||
                        m.pointing.conf == rm::Confidence::Confident;
    for (const auto& b : m.bands) anyConfident = anyConfident || b.conf == rm::Confidence::Confident;
    for (const auto& f : m.focus) anyConfident = anyConfident || f.confident;
    Check(!anyConfident, "nothing is confident on one night");
    Check(m.cooling.conf == rm::Confidence::OneNight && m.cooling.ratePerHour < 0.0, "the focuser probe cooled that night",
          F(m.cooling.ratePerHour));
    Check(m.pointing.arrivals == 17 && m.pointing.alignPoints == -1, "17 GoTo arrivals with a miss", std::to_string(m.pointing.arrivals));

    const std::string md = rm::ReportMarkdown(m);
    Check(md.find("| West | 50-60 |") != std::string::npos && md.find("needs help") != std::string::npos,
          "the report names west 50-60 as needing help");
    Check(md.find("## 5. GoTo arrival") != std::string::npos && md.find("not recorded by this database") != std::string::npos,
          "the report has every section");
    Check(rm::NightDate(rm::NightOfSession(1797036446307LL)) == "2026-12-11", "night numbers read as the evening's date",
          rm::NightDate(rm::NightOfSession(1797036446307LL)));
    Check(md.find("nan") == std::string::npos, "no nan in the report");
    printf("\n%s\n", md.c_str());
}

int main() {
    printf("Phase 205.0: the rig model\n");
    TestBands();
    TestRateFit();
    TestLosses();
    TestCoolingAndWalk();
    TestLoad();
    TestRecordedNight();
    printf("\n%s (%d failure(s))\n", g_fail ? "FAILED" : "ALL PASSED", g_fail);
    return g_fail ? 1 : 0;
}
