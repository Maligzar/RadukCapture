// ============================================================
//  Phase 195.0: the sky self-test's catalog, schedule and evidence
//  (core/SelfTest.h), and its window (app/SkyRunView.h)
//
//    1. The catalog: every test is a sky run group, with features and a cap;
//       what failed on the sky comes first.
//    2. The schedule: ONE, the hour cut to fit 60 minutes, NIGHT with what
//       passed tonight last; a test that cannot run costs no time.
//    3. The evidence: a pass is never complete, a failure beats a pass,
//       collected and not-run say nothing, items decide their own phases,
//       an emulator run gives nothing.
//    4. The files: confirmations.json in REPORT's format, the jsonl lines,
//       the session row, all valid JSON.
//    5. The window: the list idle, the buttons on and off.
// ============================================================

#include "app/SkyRunView.h"
#include "core/MiniJson.h"
#include "core/SelfTest.h"

#include <cstdio>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace raduk::core::selftest;
namespace sr = raduk::core::skyrun;
using raduk::json::JVal;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

static bool Parses(const std::string& text, JVal& out) {
    raduk::json::JsonReader rd(text);
    return rd.Parse(out);
}

static sr::Entry Entry(const std::string& group, sr::Status st, std::vector<std::pair<int, sr::Status>> items = {}) {
    sr::Entry e;
    e.group = group; e.target = "Saturn"; e.status = st; e.itemStatus = std::move(items);
    return e;
}

static const Confirmation* Conf(const std::vector<Confirmation>& v, const std::string& phase) {
    for (const auto& c : v) if (c.phase == phase) return &c;
    return nullptr;
}

int main() {
    printf("self_test (phase 195.0)\n");

    printf("\n1. The catalog\n");
    {
        bool groups = true, phases = true, caps = true;
        std::set<std::string> ids;
        for (const auto& t : Catalog()) {
            if (!sr::FindGroup(t.id)) groups = false;
            if (t.phases.empty()) phases = false;
            for (const auto& p : t.phases) if (!p.phase || !*p.phase) phases = false;
            if (t.budgetMin <= 0 || t.budgetMin > 30) caps = false;
            ids.insert(t.id);
        }
        Check(groups, "every test is a sky run group the controller carries out");
        Check(phases, "every test names the features (phases) it settles");
        Check(caps, "every test has a cap, none over 30 minutes");
        Check(ids.size() == Catalog().size(), "no test listed twice");
        bool tiers = true, seenNotSure = false;
        for (const auto& t : Catalog()) {
            if (t.tier == Tier::NotSure) seenNotSure = true;
            else if (seenNotSure) tiers = false;
        }
        Check(tiers, "what failed on the sky is listed before what is unsure");
        for (const char* id : {"stop", "align-lock", "eaf-goto", "planet", "seeing", "meridian"})
            Check(FindTest(id) && FindTest(id)->tier == Tier::FailedOnSky, std::string("failed on 2026-12-04: ") + id);
        Check(FindTest("planet")->phases[3].items == std::vector<int>{13}, "throughput (146) is decided by item 13 alone");
    }

    printf("\n2. The schedule\n");
    {
        auto all = [](const std::string&) { return true; };
        Schedule one = MakeSchedule(Mode::One, "eaf-goto", all);
        Check(one.error.empty() && one.run == std::vector<std::string>{"eaf-goto"} && one.notRun.empty(), "ONE: just that test");
        Check(!MakeSchedule(Mode::One, "nothing", all).error.empty(), "ONE: an unknown test is refused, said why");

        Schedule h = MakeSchedule(Mode::Hour, "", all);
        Check(h.plannedMin <= kHourMin, "the hour fits in 60 minutes", std::to_string(h.plannedMin) + " min");
        Check(!h.run.empty() && h.run[0] == "stop", "it starts with what failed on the sky");
        Check(!h.notRun.empty() && h.notRun[0].second.find("not run: it needs about") != std::string::npos,
              "what does not fit is listed, with how long it needed", h.notRun.empty() ? "" : h.notRun[0].second);
        Check(h.run.size() + h.notRun.size() == Catalog().size(), "every test is either run or said not run");
        bool budgetOrder = true;
        for (const auto& [id, why] : h.notRun) {
            (void)why;
            const Test* t = FindTest(id);
            if (!t || t->budgetMin + kSlewAllowanceMin <= kHourMin - h.plannedMin) budgetOrder = false;
        }
        Check(budgetOrder, "nothing left out that would have fitted in what was left");

        auto built = [](const std::string& id) { return id == "planet" || id == "tracking"; };
        Schedule b = MakeSchedule(Mode::Hour, "", built);
        Check(b.notRun.empty() && b.run.size() == Catalog().size() && b.plannedMin == 25 + 12 + 2 * kSlewAllowanceMin,
              "a test that cannot run costs no time, and is still listed", std::to_string(b.plannedMin) + " min");

        Schedule n = MakeSchedule(Mode::Night, "", all, kHourMin, {"stop", "planet"});
        Check(n.notRun.empty() && n.run.size() == Catalog().size(), "NIGHT: every test, no hour");
        Check(n.run[0] == "align-lock" && n.run[n.run.size() - 2] == "stop" && n.run.back() == "planet",
              "NIGHT: what passed tonight goes last, in its order");

        const auto nr = NotRunEntries(h);
        Check(nr.size() == h.notRun.size() && nr[0].status == sr::Status::NotReached && !nr[0].phases.empty() &&
              nr[0].budgetSec > 0, "the left-out tests become not-reached entries, with features and cap");
    }

    printf("\n3. The evidence\n");
    {
        using S = sr::Status;
        std::vector<sr::Entry> plan = {
            Entry("planet", S::Failed, {{47, S::Passed}, {13, S::Failed}, {55, S::Collected}}),
            Entry("tracking", S::Passed),
            Entry("align-lock", S::Failed),   // checks set below
            Entry("seeing", S::Collected),
            Entry("stop", S::NotAvailable),
            Entry("eaf-goto", S::AbortedStall),
            Entry("runs", S::NotReached),
        };
        plan[2].checks = {{"lock-after-align", S::Failed}, {"centroid-view", S::Failed}};
        const auto c = Confirmations(plan, false);
        Check(Conf(c, "145") && Conf(c, "145")->result == "pass" && Conf(c, "167")->result == "pass",
              "autofocus passes on item 47, though the group failed on throughput");
        Check(Conf(c, "146") && Conf(c, "146")->result == "fail", "throughput (146) fails on item 13");
        Check(Conf(c, "47") && Conf(c, "47")->result == "pass" && Conf(c, "107")->result == "pass", "tracking's features pass");
        Check(Conf(c, "172") && Conf(c, "172")->result == "fail", "172: align-lock's failure beats tracking's pass the same night");
        Check(Conf(c, "161") && Conf(c, "161")->result == "fail", "161: a stalled EAF beats autofocus's pass");
        Check(!Conf(c, "114") && !Conf(c, "138"), "collected (your eye owed) says nothing");
        Check(!Conf(c, "182"), "a test not reached says nothing");
        bool complete = false;
        for (const auto& x : c) complete = complete || x.complete;
        Check(!complete, "a machine never marks a feature complete");
        Check(Conf(c, "157") && Conf(c, "157")->result == "fail" &&
              Conf(c, "157")->note.find("PLANET LOCK after ALIGN") != std::string::npos,
              "157 from align-lock's CENTROID view check (STOP did not run: nothing from it)", Conf(c, "157") ? Conf(c, "157")->note : "");
        std::vector<sr::Entry> p3 = {Entry("align-lock", S::Failed)};
        p3[0].detail = "GoTo refused";
        Check(Confirmations(p3, false).empty(), "a test that failed before its checks (a GoTo refused) says nothing of their features");
        std::vector<sr::Entry> p4 = {Entry("align-lock", S::Failed)};
        p4[0].checks = {{"lock-after-align", S::Passed}, {"centroid-view", S::Failed}};
        const auto c4 = Confirmations(p4, false);
        Check(Conf(c4, "172") && Conf(c4, "172")->result == "pass" && Conf(c4, "157") && Conf(c4, "157")->result == "fail",
              "each check decides its own feature");
        Check(Confirmations(plan, true).empty(), "an emulator run gives no confirmations");
        // An item a group did not report falls back to the group's status.
        std::vector<sr::Entry> p2 = {Entry("planet", S::Passed, {{55, S::Collected}})};
        Check(Conf(Confirmations(p2, false), "145") && Conf(Confirmations(p2, false), "145")->result == "pass",
              "an item not reported: the test's own status decides");
    }

    printf("\n4. The files\n");
    {
        std::vector<sr::Entry> plan = {Entry("tracking", sr::Status::Passed), Entry("align-lock", sr::Status::Failed)};
        plan[1].detail = "lock not made in 5 minutes, \"quoted\"";
        const auto c = Confirmations(plan, false);
        JVal j;
        const std::string cj = ConfirmationsJson(c, "20261205-021500", "3.3.133", "2026-12-05", Mode::Hour);
        Check(Parses(cj, j) && j.Get("stamp")->s == "20261205-021500" && j.Get("source")->s == "selftest" &&
              j.Get("mode")->s == "hour" && j.Get("confirmations")->a.size() == c.size(),
              "confirmations.json: REPORT's shape, marked as the self-test's");
        bool shape = true;
        for (const auto& x : j.Get("confirmations")->a)
            if (!x.Get("phase") || !x.Get("title") || !x.Get("result") || !x.Get("complete")) shape = false;
        Check(shape, "each line has REPORT's fields: phase, title, result, complete");
        JVal e;
        Check(Parses(ConfirmationsJson({}, "s", "v", "d", Mode::One), e) && e.Get("confirmations")->a.empty(),
              "an empty run is still valid JSON");
        std::istringstream lines(ConfirmationsJsonl(c, "20261205-021500", "3.3.133", "2026-12-05"));
        std::string line;
        int n = 0;
        bool ok = true;
        while (std::getline(lines, line)) {
            JVal l;
            if (!Parses(line, l) || l.Get("date")->s != "2026-12-05" || l.Get("stamp")->s != "20261205-021500") ok = false;
            n++;
        }
        Check(ok && n == (int)c.size(), "the jsonl: one valid line per confirmation, for docs/sky_confirmations.d/");
        JVal s;
        Check(Parses(SessionJson("2026-12-05", "3.3.133", Mode::Night), s) && s.Get("version")->s == "3.3.133" &&
              s.Get("note")->s == "sky self-test (night)", "the night's row for docs/sky_sessions.d/");
        Check(IsoDate("20261205") == "2026-12-05" && IsoDate("2026-12-05") == "2026-12-05", "the night as a date");
        Mode m;
        Check(ParseMode("hour", m) && m == Mode::Hour && ParseMode("night", m) && m == Mode::Night &&
              ParseMode("one", m) && m == Mode::One && !ParseMode("all", m), "the modes by name; \"all\" stays the sky run's");
    }

    printf("\n5. The window\n");
    {
        using namespace raduk::app;
        SkyRunController c;
        const auto v = SelfTestLines(BuildSelfTestView(c, 1));
        Check(v.headline == "SKY SELF-TEST: not started", "the headline", v.headline);
        Check(v.Button("ONE") && v.Button("ONE")->enabled && v.Button("HOUR")->enabled && v.Button("NIGHT")->enabled &&
              v.Button("PREV")->enabled && v.Button("NEXT")->enabled && !v.Button("STOP")->enabled,
              "idle: pick, ONE, HOUR and NIGHT on; STOP off");
        Check(v.Has("> PLANET LOCK after ALIGN"), "the picked test is marked");
        Check(v.Has("steps not built yet") && v.Has("Autofocus and throughput  (25 min; phase 145, 161, 167, 146)"),
              "each test with its cap and features, and whether its steps are built");
        Check(SelfTestWrap(-1) == SelfTestCount() - 1 && SelfTestWrap(SelfTestCount()) == 0, "PREV and NEXT wrap round");
        bool short_ = true;
        for (const auto& b : v.buttons) if (b.label.size() > 12) short_ = false;
        Check(short_, "six short button labels, to fit the window");
    }

    printf("\n%s\n", g_fail ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
    return g_fail ? 1 : 0;
}
