#pragma once
// ============================================================
//  SelfTest -- phase 195.0: the sky self-test's catalog, schedule and evidence
//
//  The owner (2026-12-05): from TOOLS, test one feature or all of them
//  under the sky, in an hour or less, or all night; and bring the logging,
//  REPORT and the feature status together so the app heals what it safely
//  can and says what it found. docs/Phase195-Plan-Sky-Self-Test.md.
//
//  It is the phase 156 sky run, widened, not a second system: each test
//  here is a sky run group (core/SkyRun.h) that the controller
//  (app/SkyRunController.h) carries out, with the same pre-flight, limits,
//  clouds, stalls, STOP and park. This file adds what the self-test needs
//  on top:
//    - which features (phase numbers) each test settles, and through
//      which checklist items when a group reports items one by one;
//    - a priority: what failed on the sky first, then what is unsure;
//    - the three modes and the hour's schedule, cut to fit 60 minutes;
//    - the evidence: confirmations in REPORT's own format, one jsonl file
//      per run for docs/sky_confirmations.d/, and the night's row for
//      docs/sky_sessions.d/, so two runs never edit the same line.
//
//  The evidence rules, the owner's (2026-11-21 and 2026-12-05):
//    - a machine PASS is "pass", never "complete": the owner marks a
//      feature complete in REPORT, since no test here covers all of one;
//    - a failure or a stalled device is "fail";
//    - COLLECTED (the evidence gathered, the owner's eye owed) writes
//      nothing, and neither does a test that did not run;
//    - an emulator run writes nothing at all: only the sky settles a
//      feature.
//
//  The phase links below are this phase's reading of PHASE-STATUS.md
//  (the STOP freeze fix of 3.3.80 and the CENTROID view of 3.3.85 are in
//  157's row); one table, easy to correct.
//
//  Pure: no Windows. tests/self_test.cpp.
// ============================================================

#include <algorithm>
#include <cstdio>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "SkyRun.h"

namespace raduk::core::selftest {

namespace sr = raduk::core::skyrun;

enum class Mode { One, Hour, Night };

inline const char* ModeText(Mode m) {
    switch (m) {
        case Mode::One:   return "one";
        case Mode::Hour:  return "hour";
        case Mode::Night: return "night";
    }
    return "?";
}
inline bool ParseMode(const std::string& s, Mode& m) {
    if (s == "one")   { m = Mode::One;   return true; }
    if (s == "hour")  { m = Mode::Hour;  return true; }
    if (s == "night") { m = Mode::Night; return true; }
    return false;
}

// What the owner's checklist of 2026-12-04 said of the feature.
enum class Tier { FailedOnSky = 0, NotSure = 1 };

struct PhaseLink {
    const char*      phase;
    std::vector<int> items;   // the group's items that decide it; empty: the test's own status
    const char*      check = nullptr;   // 195.2: or a named check inside the test (Entry::checks)
};

struct Test {
    const char* id;           // the sky run group that carries it out
    const char* title;        // as the window and the PR say it
    std::vector<PhaseLink> phases;
    int  budgetMin;           // a hard cap; past it the test is not reached
    Tier tier;
};

// Priority order: failed on the sky first, each tier in the order the hour
// runs it. Night plan and Dash are not sky tests and are not here.
inline const std::vector<Test>& Catalog() {
    static const std::vector<Test> c = {
        {"stop",       "STOP under load",                         {{"157", {}, "stop"}},                                       5,  Tier::FailedOnSky},
        {"align-lock", "PLANET LOCK after ALIGN, CENTROID view",  {{"172", {}, "lock-after-align"}, {"157", {}, "centroid-view"}}, 10,  Tier::FailedOnSky},
        {"eaf-goto",   "EAF GO TO",                               {{"161", {}}},                                       4,  Tier::FailedOnSky},
        {"planet",     "Autofocus and throughput",                {{"145", {47}}, {"161", {47}}, {"167", {47}}, {"146", {13}}}, 25, Tier::FailedOnSky},
        {"seeing",     "Seeing score",                            {{"114", {}}, {"138", {}}},                          4,  Tier::FailedOnSky},
        {"meridian",   "PLANET LOCK through the meridian",        {{"175", {}}},                                       25, Tier::FailedOnSky},
        {"ae",         "Auto-exposure",                           {{"170", {}}},                                       5,  Tier::NotSure},
        {"tracking",   "Click recentre, ROI, lock in a small box",{{"47", {49}}, {"107", {48}}, {"172", {}}},          12, Tier::NotSure},
        {"as-handoff", "AutoStakkert handoff",                    {{"77", {}}},                                        3,  Tier::NotSure},
        {"solve",      "Plate solve",                             {{"110", {3, 15}}},                                  10, Tier::NotSure},
        {"runs",       "RUNS",                                    {{"182", {}}},                                       4,  Tier::NotSure},
        {"stack",      "Live stack and stack replay",             {{"183", {6}}},                                       4,  Tier::NotSure},
    };
    return c;
}

inline const Test* FindTest(const std::string& id) {
    for (const auto& t : Catalog()) if (id == t.id) return &t;
    return nullptr;
}

inline std::vector<std::string> PhasesOf(const Test& t) {
    std::vector<std::string> v;
    for (const auto& p : t.phases) v.push_back(p.phase);
    return v;
}

// ── The schedule ─────────────────────────────────────────────

inline constexpr int kHourMin = 60;
inline constexpr int kSlewAllowanceMin = 1;   // a slew, the lock and a settle, per test; unmeasured, the first night tells

struct Schedule {
    std::vector<std::string> run;                                // in this order
    std::vector<std::pair<std::string, std::string>> notRun;     // id, why
    int plannedMin = 0;
    std::string error;                                           // set: nothing to run
};

// runnable(id): its steps are built and it can run here (a test that
// cannot is still listed, and the controller says why; it costs no time).
// passedTonight: tests already passed this night, which the soak puts last.
inline Schedule MakeSchedule(Mode mode, const std::string& oneId,
                             const std::function<bool(const std::string&)>& runnable,
                             int budgetMin = kHourMin,
                             const std::set<std::string>& passedTonight = {}) {
    Schedule s;
    if (mode == Mode::One) {
        const Test* t = FindTest(oneId);
        if (!t) { s.error = "no test called \"" + oneId + "\""; return s; }
        s.run.push_back(t->id);
        s.plannedMin = t->budgetMin + kSlewAllowanceMin;
        return s;
    }
    std::vector<const Test*> order;
    for (const auto& t : Catalog()) order.push_back(&t);
    std::stable_sort(order.begin(), order.end(), [&](const Test* a, const Test* b) {
        if (mode == Mode::Night) {
            const bool pa = passedTonight.count(a->id) > 0, pb = passedTonight.count(b->id) > 0;
            if (pa != pb) return pb;   // not yet passed tonight first
        }
        return (int)a->tier < (int)b->tier;
    });
    for (const Test* t : order) {
        const bool can = !runnable || runnable(t->id);
        if (!can) { s.run.push_back(t->id); continue; }
        const int cost = t->budgetMin + kSlewAllowanceMin;
        if (mode == Mode::Hour && s.plannedMin + cost > budgetMin) {
            char b[128];
            std::snprintf(b, sizeof(b), "not run: it needs about %d min and the hour has %d left",
                          cost, budgetMin - s.plannedMin);
            s.notRun.push_back({t->id, b});
            continue;
        }
        s.run.push_back(t->id);
        s.plannedMin += cost;
    }
    return s;
}

// The tests the hour left out, as entries for results.json, so the
// results say what was not run and why.
inline std::vector<sr::Entry> NotRunEntries(const Schedule& s) {
    std::vector<sr::Entry> v;
    for (const auto& [id, why] : s.notRun) {
        sr::Entry e;
        e.group = id;
        e.status = sr::Status::NotReached;
        e.detail = why;
        if (const Test* t = FindTest(id)) {
            e.phases = PhasesOf(*t);
            e.budgetSec = t->budgetMin * 60.0;
            if (const sr::Group* g = sr::FindGroup(id)) e.items = g->items;
        }
        v.push_back(e);
    }
    return v;
}

// ── The evidence ─────────────────────────────────────────────

struct Confirmation {
    std::string phase, title, result;   // result: "pass" or "fail"
    bool complete = false;              // always false from a machine (the owner marks complete)
    std::string note;
};

// pass, fail, or "" (nothing to say) for one status.
inline const char* Verdict(sr::Status s) {
    switch (s) {
        case sr::Status::Passed:       return "pass";
        case sr::Status::Failed:
        case sr::Status::AbortedStall: return "fail";
        default:                       return "";
    }
}

// One phase's status in one entry: through its items when the group
// reported them, else the entry's own.
inline sr::Status LinkStatus(const sr::Entry& e, const PhaseLink& link) {
    if (link.check) {
        for (const auto& [name, st] : e.checks) if (name == link.check) return st;
        // Not reached inside the test (a GoTo refused, out of time):
        // nothing to say of this feature.
        return sr::Status::NotReached;
    }
    if (link.items.empty() || e.itemStatus.empty()) return e.status;
    bool any = false, collected = false;
    for (int it : link.items)
        for (const auto& [n, st] : e.itemStatus) {
            if (n != it) continue;
            any = true;
            if (st != sr::Status::Passed && st != sr::Status::Collected) return sr::Status::Failed;
            if (st == sr::Status::Collected) collected = true;
        }
    if (!any) return e.status;
    return collected ? sr::Status::Collected : sr::Status::Passed;
}

// One confirmation per phase the night settled; within a night a failure
// anywhere beats a pass. An emulator run gives none.
inline std::vector<Confirmation> Confirmations(const std::vector<sr::Entry>& plan, bool emulator) {
    std::vector<Confirmation> out;
    if (emulator) return out;
    for (const auto& e : plan) {
        const Test* t = FindTest(e.group);
        if (!t) continue;
        for (const auto& link : t->phases) {
            const std::string v = Verdict(LinkStatus(e, link));
            if (v.empty()) continue;
            std::string note = std::string("sky self-test, ") + t->title + " on " +
                               (e.target.empty() ? std::string("no target") : e.target) + ": " +
                               sr::StatusText(e.status) + (e.detail.empty() ? "" : " (" + e.detail + ")");
            auto it = std::find_if(out.begin(), out.end(), [&](const Confirmation& c) { return c.phase == link.phase; });
            if (it == out.end()) {
                out.push_back({link.phase, std::string("Sky self-test: ") + t->title, v, false, note});
            } else if (v == "fail" && it->result != "fail") {
                it->result = "fail";
                it->title = std::string("Sky self-test: ") + t->title;
                it->note = note;
            }
        }
    }
    return out;
}

// "20261205" -> "2026-12-05"; anything else is kept as it is.
inline std::string IsoDate(const std::string& night) {
    if (night.size() == 8 && night.find_first_not_of("0123456789") == std::string::npos)
        return night.substr(0, 4) + "-" + night.substr(4, 2) + "-" + night.substr(6, 2);
    return night;
}

// REPORT's confirmations.json (core/FeatureConfirm.h), marked as the
// self-test's, so tools/report_confirm.py folds it like any report.
inline std::string ConfirmationsJson(const std::vector<Confirmation>& c, const std::string& stamp,
                                     const std::string& version, const std::string& date, Mode mode) {
    std::string j = "{\n  \"stamp\": " + sr::JsonStr(stamp) + ",\n  \"version\": " + sr::JsonStr(version) +
                    ",\n  \"date\": " + sr::JsonStr(date) + ",\n  \"source\": \"selftest\",\n  \"mode\": " +
                    sr::JsonStr(ModeText(mode)) + ",\n  \"confirmations\": [";
    for (size_t i = 0; i < c.size(); i++) {
        j += i ? ",\n" : "\n";
        j += "    {\"phase\": " + sr::JsonStr(c[i].phase) + ", \"title\": " + sr::JsonStr(c[i].title) +
             ", \"result\": " + sr::JsonStr(c[i].result) + ", \"complete\": " + (c[i].complete ? "true" : "false") +
             ", \"note\": " + sr::JsonStr(c[i].note) + "}";
    }
    j += c.empty() ? "]\n}\n" : "\n  ]\n}\n";
    return j;
}

// docs/sky_confirmations.d/<stamp>.jsonl: the lines report_confirm.py
// would write, one file per run.
inline std::string ConfirmationsJsonl(const std::vector<Confirmation>& c, const std::string& stamp,
                                      const std::string& version, const std::string& date) {
    std::string out;
    for (const auto& x : c)
        out += "{\"phase\": " + sr::JsonStr(x.phase) + ", \"result\": " + sr::JsonStr(x.result) +
               ", \"complete\": " + (x.complete ? "true" : "false") + ", \"date\": " + sr::JsonStr(date) +
               ", \"version\": " + sr::JsonStr(version) + ", \"stamp\": " + sr::JsonStr(stamp) +
               ", \"source\": \"selftest\", \"note\": " + sr::JsonStr(x.note) + "}\n";
    return out;
}

// docs/sky_sessions.d/<stamp>.json: the night's row, so the feature table
// knows which build saw the sky.
inline std::string SessionJson(const std::string& date, const std::string& version, Mode mode) {
    return "{\"date\": " + sr::JsonStr(date) + ", \"version\": " + sr::JsonStr(version) +
           ", \"note\": " + sr::JsonStr(std::string("sky self-test (") + ModeText(mode) + ")") + "}\n";
}

} // namespace raduk::core::selftest
