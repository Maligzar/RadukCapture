// ============================================================
//  Phase 156.2c: what the app's SKY RUN window says (app/SkyRunView.h)
//
//  The owner's rule (2026-11-21): the app is the instrument, Dash a remote.
//  The window shows the same night as Dash's card, from the controller:
//    1. Idle: what START does, START on, STOP off.
//    2. Refused: every reason, START on again.
//    3. Running: the step, the plan with each group's status and its
//       items' statuses, START off, STOP on.
//    4. Parking: STOP off (it is already ending). Done: why it ended.
// ============================================================

#include "app/SkyRunView.h"

#include <cstdio>
#include <string>

using namespace raduk::app;
namespace sr = raduk::core::skyrun;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static bool Has(const SkyRunViewModel& v, const std::string& needle, SkyRunLine::Tone* tone = nullptr) {
    for (const auto& l : v.lines)
        if (l.text.find(needle) != std::string::npos) { if (tone) *tone = l.tone; return true; }
    return false;
}

// A rig good enough to start, with the run stepped by hand.
struct Rig {
    double now = 0, sunAlt = -15;
    bool aligned = true, parked = false;
    SkyRunHooks Hooks() {
        SkyRunHooks h;
        h.preflight = [this](sr::PreFlightIn& p) {
            std::string w;
            p.siteSet = true;
            sr::ParseHorizon("0:15", p.limits.horizon, w);
            sr::ParseSlewBounds("85", "0..360", p.limits, w);
            sr::ParsePark("0:5", p.park, w);
            p.mountConnected = true; p.mountAligned = aligned; p.cameraOk = true; p.freeGB = 100;
        };
        h.sunAltDeg = [this] { return sunAlt; };
        h.targets = [] {
            sr::Target t; t.name = "Saturn"; t.type = "planet"; t.altDeg = 40; t.azDeg = 180; t.setsInMin = 300;
            return std::vector<sr::Target>{t};
        };
        h.devices = [] { return (unsigned)(sr::kCamera | sr::kMount | sr::kFocuser); };
        h.gotoTarget = [](const sr::Target&, std::string&) { return true; };
        h.slewing = [] { return true; };   // holds the group at its slew, so its state can be read
        h.park = [this] { parked = false; };
        h.parked = [this] { return parked; };
        return h;
    }
};

int main() {
    printf("sky_run_view (phase 156.2c)\n");

    printf("\n1. Idle\n");
    {
        SkyRunController c;
        const auto v = BuildSkyRunView(c);
        Check(v.state == "not started" && v.canStart && !v.canStop, "not started: START on, STOP off");
        const auto w = SkyRunLines(v);
        Check(w.headline == "SKY RUN: not started" && w.Button("START") && w.Button("START")->enabled &&
              w.Button("STOP") && !w.Button("STOP")->enabled, "the window's headline and buttons follow it");
        Check(Has(v, "START checks the rig") && Has(v, "without a park") && Has(v, "results.json"),
              "says what START and STOP do, and where results go");
    }

    printf("\n2. Refused\n");
    {
        Rig r; r.aligned = false;
        SkyRunController c; c.SetHooks(r.Hooks());
        c.Start({"tracking"}, -10, false, "20261121", "x", 0);
        const auto v = BuildSkyRunView(c);
        SkyRunLine::Tone t{};
        Check(v.state == "refused" && v.canStart && !v.canStop, "refused: START on again, STOP off");
        Check(Has(v, "Every reason") && Has(v, "aligned", &t) && t == SkyRunLine::Tone::Bad, "every reason, in the fault tone");
    }

    printf("\n3. Running\n");
    {
        Rig r;
        SkyRunController c; c.SetHooks(r.Hooks());
        c.Start({"tracking", "moon"}, -10, false, "20261121", "x", 0);
        Check(BuildSkyRunView(c).state == "waiting for the dark window" && BuildSkyRunView(c).canStop,
              "waiting for the dark: STOP on");
        c.Tick(1); c.Tick(2);
        const auto v = BuildSkyRunView(c);
        SkyRunLine::Tone t{};
        Check(v.state == "running" && !v.canStart && v.canStop, "running: START off, STOP on");
        Check(Has(v, "Now: slewing to Saturn", &t) && t == SkyRunLine::Tone::Accent, "the step now running");
        Check(Has(v, "PLAN") && Has(v, "tracking on Saturn: running"), "the plan, with each group's status");
        Check(Has(v, "moon on") || Has(v, "moon"), "and the groups that cannot run tonight, with why");
    }

    printf("\n4. Parking, done, tones\n");
    {
        Rig r;
        SkyRunController c; c.SetHooks(r.Hooks());
        c.Start({"tracking"}, -10, false, "20261121", "x", 0);
        c.Tick(1);
        c.Stop(2);
        auto v = BuildSkyRunView(c);
        Check(v.state == "parking" && !v.canStop && !v.canStart, "parking: STOP off (already ending), START off");
        r.parked = true;
        c.Tick(3);
        v = BuildSkyRunView(c);
        Check(v.state == "done: STOP pressed" && v.canStart && !v.canStop, "done: why it ended, START on", v.state);
    }
    {
        Check(SkyRunStatusTone(sr::Status::Failed) == SkyRunLine::Tone::Bad &&
              SkyRunStatusTone(sr::Status::Passed) == SkyRunLine::Tone::Good &&
              SkyRunStatusTone(sr::Status::Collected) == SkyRunLine::Tone::Accent, "each status has its tone");
    }

    // 2026-12-06: the owner's self-test refused with "the horizon limits
    // are not set (rig.ini SkyHorizon)" and three more, and read it as "Sky
    // Self test does not work": the reasons named keys, not what to do.
    printf("\n5. Setup: what to set, and the two buttons\n");
    {
        sr::SetupState none; none.siteSet = true;          // the owner's rig.ini that night
        const sr::SetupView sv = sr::SetupSteps(none);
        Check(!sv.Complete() && sv.limitsWritable && !sv.horizonOk && !sv.slewOk && !sv.parkOk,
              "nothing set: incomplete, LIMITS has keys to fill");
        auto stepHas = [&](const sr::SetupView& v, const std::string& n) {
            for (const auto& x : v.steps) if (x.find(n) != std::string::npos) return true;
            return false;
        };
        Check(stepHas(sv, "Horizon: not set. LIMITS") && stepHas(sv, "Slew bounds: not set") &&
              stepHas(sv, "press PARK HERE") && stepHas(sv, "no restart"), "each missing limit says what to do");
        Check(!stepHas(sv, "Site"), "a site that is set is not listed");

        sr::SetupState all = none;
        all.horizonText = "0:15"; all.slewAltMaxText = "85"; all.slewAzText = "0..360"; all.parkText = "0:5";
        const sr::SetupView ok = sr::SetupSteps(all);
        Check(ok.Complete() && ok.steps.empty() && !ok.limitsWritable, "all set: complete, no steps, LIMITS has nothing to fill");

        sr::SetupState bad = all; bad.horizonText = "north:15";
        const sr::SetupView bv = sr::SetupSteps(bad);
        Check(!bv.horizonOk && !bv.limitsWritable && stepHas(bv, "could not be read"),
              "an unreadable horizon is named; LIMITS never replaces it");

        sr::SetupState half = all; half.slewAzText = "";
        const sr::SetupView hv = sr::SetupSteps(half);
        Check(!hv.slewOk && hv.limitsWritable && stepHas(hv, "only one of") && stepHas(hv, "SkySlewAz=0..360"),
              "one slew key missing: LIMITS fills only that one");

        sr::SetupState out = all; out.slewAzText = "90..270"; out.parkText = "0:5";
        const sr::SetupView ov = sr::SetupSteps(out);
        Check(!ov.parkOk && stepHas(ov, "outside the slew bounds"), "a park outside the slew bounds says so");

        // The window: setup lines, and LIMITS and PARK HERE in place of PREV and NEXT.
        SkyRunController c;
        auto v = BuildSelfTestView(c, 0, &sv, true);
        auto w = SelfTestLines(v);
        Check(v.setupNeeded && Has(v, "SET UP FIRST") && Has(v, "Horizon: not set"), "idle, nothing set: SET UP FIRST and the steps");
        Check(w.Button("LIMITS") && w.Button("LIMITS")->enabled && w.Button("PARKHERE") &&
              w.Button("PARKHERE")->enabled && !w.Button("PREV") && w.buttons.size() == 6,
              "LIMITS and PARK HERE on, the row still six wide");
        w = SelfTestLines(BuildSelfTestView(c, 0, &sv, false));
        Check(!w.Button("PARKHERE")->enabled, "PARK HERE off with no mount to ask where it points");
        v = BuildSelfTestView(c, 0, &ok, true);
        w = SelfTestLines(v);
        Check(!v.setupNeeded && !Has(v, "SET UP FIRST") && w.Button("PREV") && !w.Button("LIMITS"),
              "all set: no setup lines, PREV and NEXT back");

        // Refused, as on the night: the reasons first, then what to do.
        Rig r; r.aligned = false;
        SkyRunController rc; rc.SetHooks(r.Hooks());
        rc.Start({"tracking"}, -10, false, "20261206", "x", 0);
        v = BuildSelfTestView(rc, 0, &sv, true);
        size_t iReason = 99, iSetup = 99;
        for (size_t i = 0; i < v.lines.size(); i++) {
            if (iReason == 99 && v.lines[i].text.find("Every reason") != std::string::npos) iReason = i;
            if (iSetup == 99 && v.lines[i].text.find("SET UP FIRST") != std::string::npos) iSetup = i;
        }
        Check(iReason < iSetup && iSetup < v.lines.size(), "refused: every reason, then SET UP FIRST under it");
        Check(SelfTestLines(v).Button("LIMITS")->enabled, "and LIMITS can be pressed straight away");
    }

    printf("\n%s\n", g_fail ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
    return g_fail ? 1 : 0;
}
