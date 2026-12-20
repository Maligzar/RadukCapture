// tests/focus_walk.cpp -- phase 198.6: REFINE follows a steady slope,
// sizes its search from tonight's baseline, and learns from hand fixes
//
// The pure parts (core/FocusRefine.h ReadSlope and the walk's limits,
// core/FocusExpect.h, core/FocusHistory.h's correction), on the
// 2026-12-20 night's numbers:
//   - 01:37:51, Jupiter, REFINE from 161,727 with the mechanical 66-step
//     zone: probes 161,595 .. 161,859 scored 0.349, 0.336, 0.314, 0.321,
//     0.300. The fit refused ("the scores do not rise to a peak").
//   - 01:38:36 to 01:40:14, the owner moved by hand to 156,617: 5,110
//     steps in, the way the scores pointed.
// The routine itself (the walk on the emulated EAF) is in
// tests/focus_refine_routine.cpp, sections 8 and 9.
#include "core/FocusRefine.h"
#include "core/FocusExpect.h"
#include "core/FocusHistory.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& detail = "") {
    std::printf("  [%s] %-72s %s\n", ok ? "PASS" : "FAIL", what, detail.c_str());
    if (!ok) ++g_fail;
}
static std::string N(double v, int dp = 1) { char b[40]; std::snprintf(b, 40, "%.*f", dp, v); return b; }

// The night's five probes. Their errors are not in the log; 0.004 is a
// best-quarter median of 20 frames at about 5% seeing noise on a 0.33
// score (ScorePoint: MAD / sqrt(kept)), an assumption stated here.
static const std::vector<double> kX = {161595, 161661, 161727, 161793, 161859};
static const std::vector<double> kY = {0.349, 0.336, 0.314, 0.321, 0.300};
static std::vector<double> W(double se, size_t n = 5) { return std::vector<double>(n, 1.0 / (se * se)); }

static void Slope() {
    std::printf("\n1. Tonight's five probes slope steadily inward\n");
    const refine::PeakFit f = refine::FitPeakRobust(kX, kY, W(0.004));
    // The rig's log said "do not rise to a peak"; with these assumed errors
    // the parabola through 1/score instead puts its vertex beyond the
    // probes. Either way the 198 fit refuses and REFINE stood still.
    Check(!f.ok, "the 198 fit refuses them, as it did at 01:37", f.why);
    const refine::SlopeRead r = refine::ReadSlope(kX, kY, W(0.004));
    Check(r.dir == -1, "the slope reader says focus lies at lower positions (inward)", r.why);
    Check(r.from == 161595 && std::fabs(r.fromScore - 0.349) < 1e-9, "the walk starts from the best end, 161,595",
          N(r.from, 0));
    Check(std::fabs(r.t) >= refine::kSlopeMinT && std::fabs(r.rho) >= refine::kSlopeMinRho,
          "clear of flat and steady in rank", "t " + N(r.t) + ", rho " + N(r.rho, 2));
    // With three times the noise the same numbers are no longer a clear slope.
    const refine::SlopeRead noisy = refine::ReadSlope(kX, kY, W(0.012));
    Check(noisy.dir == 0, "at three times the noise (0.012 each) they do not qualify", noisy.why);

    std::printf("\n2. What is not a slope\n");
    {
        const std::vector<double> flat = {0.320, 0.318, 0.321, 0.319, 0.320};
        const refine::SlopeRead r2 = refine::ReadSlope(kX, flat, W(0.004));
        Check(r2.dir == 0, "flat scores: no direction", r2.why);
    }
    {
        // Slack bigger than the take-up (tests/focus_refine_routine.cpp case
        // 5): the low probes land on one mirror position and read the same.
        const std::vector<double> plateau = {0.0200, 0.0200, 0.0200, 0.0150, 0.0080};
        const refine::SlopeRead r3 = refine::ReadSlope(kX, plateau, W(0.0003));
        Check(r3.dir == 0 && r3.why.find("plateau") != std::string::npos,
              "three equal low probes then a fall: a plateau, never walked", r3.why);
    }
    {
        // A peak inside the probes is the fit's job, not the walk's.
        const std::vector<double> peak = {0.300, 0.330, 0.345, 0.331, 0.299};
        const refine::SlopeRead r4 = refine::ReadSlope(kX, peak, W(0.004));
        Check(r4.dir == 0, "a peak in the middle: no direction", r4.why);
    }
    {
        // A probe left out (weight 0) leaves four, still enough.
        std::vector<double> w = W(0.004);
        w[2] = 0;
        const refine::SlopeRead r5 = refine::ReadSlope(kX, kY, w);
        Check(r5.dir == -1 && r5.n == 4, "with the middle probe left out, four still read inward", r5.why);
        w[1] = 0;
        Check(refine::ReadSlope(kX, kY, w).dir == 0, "three kept points are too few");
    }

    std::printf("\n3. The walk's steps and limits\n");
    int step = 66, sum = 0, n = 0;
    while (sum < 5110 - 132 && n < refine::kChaseMaxPoints) { sum += step; step = refine::ChaseNextStep(step, 66); ++n; }
    Check(n <= 8, "from 161,595, doubling from one zone, 5,110 steps in is passed within 8 points",
          std::to_string(n) + " points, " + std::to_string(sum) + " steps");
    Check(refine::ChaseNextStep(1056, 66) == 1056, "a step never grows past 16 zones (1,056 steps)");
    const auto fp = refine::FinePassProbes(156600, 264, +1, 0, 600000);
    Check(fp.size() == 5 && fp.front() == 156072 && fp.back() == 157128, "a fine pass: five probes, walked outward");
    Check(refine::FinePassProbes(156600, 264, -1, 0, 600000).front() == 157128, "...or inward, for an inward final way");
}

// One sweep line and its followup, as focus_history.jsonl holds them.
static std::string SweepLine(const std::string& id, long long unix, const std::string& target, double tempC,
                             int start, int result, bool success, const std::string& kind, const std::string& msg,
                             const std::string& train = "Celestron 8SE + ZWO ASI678MC @ 2032 mm") {
    char b[900];
    std::snprintf(b, sizeof b,
                  "{\"kind\":\"sweep\",\"format\":1,\"id\":\"%s\",\"unix\":%lld,\"at\":{\"target\":\"%s\",\"filter\":\"UV/IR cut\","
                  "\"focuser_temp_c\":%.1f,\"sensor_temp_c\":17.0,\"rig\":\"hardware\",\"train\":\"%s\"},\"success\":%s,"
                  "\"start\":%d,\"result\":%d,\"message\":\"%s\",\"run_kind\":\"%s\",\"fit\":{\"verdict\":\"good\"}}",
                  id.c_str(), unix, target.c_str(), tempC, train.c_str(), success ? "true" : "false", start, result,
                  msg.c_str(), kind.c_str());
    return b;
}

static void Expect() {
    std::printf("\n4. Tonight's baseline (core/FocusExpect.h)\n");
    const std::string train = "Celestron 8SE + ZWO ASI678MC @ 2032 mm";
    const long long t0137 = 1797755894;   // 2026-12-20 01:38:14 local, the refused REFINE's sweep id
    std::string hist;
    // 00:19: REFINE at 157,783 refused, no hand move: says nothing (174.11).
    hist += SweepLine("1797751146-157783", 1797751146, "Jupiter", 14, 157783, 157783, false, "refine",
                      "refine: not moving: the scores do not rise to a peak") + "\n";
    hist += "{\"kind\":\"followup\",\"sweep\":\"1797751146-157783\",\"sweep_result\":157783,\"rests\":[],\"settled\":157783,"
            "\"moved_from_result\":0,\"ended_by\":\"window\"}\n";
    namespace fx = focusexpect;
    {
        const fx::Expect e = fx::Find(hist, "Jupiter", "UV/IR cut", train, t0137, 12.0);
        Check(!e.ok, "a refused REFINE with no hand move is no baseline", e.why);
    }
    // 01:37: REFINE at 161,727 refused, then the owner settled at 156,617.
    focushist::Followup fu;
    fu.sweepId = "1797755894-161727"; fu.sweepUnix = t0137; fu.sweepResult = 161727;
    fu.runKind = "refine"; fu.runDecision = "refused";
    fu.rests = {{t0137 + 60, 158000, 40.0}, {t0137 + 120, 156617, 74.0}};
    fu.endedBy = "window";
    hist += SweepLine("1797755894-161727", t0137, "Jupiter", 12, 161727, 161727, false, "refine",
                      "refine: not moving: the scores do not rise to a peak") + "\n";
    hist += focushist::FollowupJson(fu) + "\n";
    Check(std::string(focushist::CorrectionKind(fu)) == "search", "a 5,110-step hand move after it is a hand search");
    Check(focushist::FollowupJson(fu).find("\"run_decision\":\"refused\"") != std::string::npos &&
          focushist::FollowupJson(fu).find("\"correction\":\"search\"") != std::string::npos,
          "the followup says which run it corrects and how");
    {
        // Ten minutes later, at the same temperature, a REFINE starts from 161,727 again.
        const fx::Expect e = fx::Find(hist, "Jupiter", "UV/IR cut", train, t0137 + 600, 12.0);
        Check(e.ok && e.pos == 156617, "tonight's baseline is the owner's fix, 156,617", e.why);
        Check(e.source == "hand search" && e.sigma >= 400 && e.sigma < 410,
              "believed as phase 174.11 believes a hand search (400 steps)", "sigma " + N(e.sigma, 0));
        int gap = 0;
        Check(fx::FarFromBaseline(161727, e, 66, &gap) && gap == -5110,
              "161,727 is 5,110 steps from it: far, the search widens", std::to_string(gap));
        Check(!fx::FarFromBaseline(156800, e, 66), "183 steps from it is not far (inside twice its sigma)");
    }
    {
        // Two degrees colder with no confident model: widened 100 steps.
        const fx::Expect e = fx::Find(hist, "Jupiter", "UV/IR cut", train, t0137 + 600, 10.0);
        Check(e.ok && e.pos == 156617 && e.sigma > 410 && e.sigma < 420, "2 C colder, no confident model: wider, not moved",
              "sigma " + N(e.sigma, 0));
    }
    {
        // Another target, another train, or the next night: not tonight's.
        Check(!fx::Find(hist, "Saturn", "UV/IR cut", train, t0137 + 600, 12.0).ok, "Saturn has none from Jupiter's");
        Check(!fx::Find(hist, "Jupiter", "UV/IR cut", "Celestron 8SE + 2x Barlow", t0137 + 600, 12.0).ok,
              "another optical train has none");
        Check(!fx::Find(hist, "Jupiter", "UV/IR cut", train, t0137 + 86400, 12.0).ok, "the next night has none");
    }
    {
        // A newer clean autofocus result wins over the older hand search.
        std::string h2 = hist;
        h2 += SweepLine("1797756500-156640", t0137 + 606, "Jupiter", 12, 156617, 156640, true, "refine",
                        "refine: moving +23 steps") + "\n";
        h2 += "{\"kind\":\"followup\",\"sweep\":\"1797756500-156640\",\"sweep_result\":156640,\"rests\":[],\"settled\":156640,"
              "\"moved_from_result\":0,\"ended_by\":\"window\"}\n";
        const fx::Expect e = fx::Find(h2, "Jupiter", "UV/IR cut", train, t0137 + 900, 12.0);
        // A REFINE that moved is not a model point (174.11): the hand search stays the baseline.
        Check(e.ok && e.pos == 156617, "a REFINE that moved is not a model point: the hand fix stays the baseline", e.why);
        std::string h3 = hist;
        h3 += SweepLine("1797756500-156650", t0137 + 606, "Jupiter", 12, 160000, 156650, true, "sweep",
                        "sweep ok") + "\n";
        h3 += "{\"kind\":\"followup\",\"sweep\":\"1797756500-156650\",\"sweep_result\":156650,\"rests\":[],\"settled\":156650,"
              "\"moved_from_result\":0,\"ended_by\":\"window\"}\n";
        const fx::Expect e3 = fx::Find(h3, "Jupiter", "UV/IR cut", train, t0137 + 900, 12.0);
        Check(e3.ok && e3.pos == 156650 && e3.source == "sweep" && e3.sigma < 20,
              "a newer clean sweep is the baseline, believed to 15 steps", e3.why);
    }

    std::printf("\n5. The correction is there within seconds (core/FocusHistory.h)\n");
    focushist::FollowupTracker tr;
    tr.SweepEnded("1797755894-161727", t0137, 161727, "refine", "refused");
    focushist::Followup out, peek;
    long long t = t0137;
    bool closed = false;
    for (int s = 0; s < 40; ++s) closed |= tr.Tick(++t, false, 161727 - s * 128, 60.0, out);   // turning in by hand
    for (int s = 0; s < 8; ++s) closed |= tr.Tick(++t, false, 156617, 74.0, out);              // resting at the fix
    Check(!closed && tr.TakeNewRest(), "a rest after the hand move is flagged at once, the window still open");
    Check(!tr.TakeNewRest(), "...once");
    Check(tr.Peek(peek) && peek.endedBy == "open" && !peek.rests.empty() && peek.rests.back().pos == 156617,
          "the open followup can be read as it stands", peek.rests.empty() ? "" : std::to_string(peek.rests.back().pos));
    const std::string pj = focushist::FollowupJson(peek);
    Check(pj.find("\"settled\":156617") != std::string::npos && pj.find("\"ended_by\":\"open\"") != std::string::npos,
          "written as it stands: settled 156,617, still open");
    {
        // The open followup appended to the history reaches the baseline.
        std::string h = SweepLine("1797755894-161727", t0137, "Jupiter", 12, 161727, 161727, false, "refine",
                                  "refine: not moving") + "\n" + pj + "\n";
        const focusexpect::Expect e = focusexpect::Find(h, "Jupiter", "UV/IR cut", train, t0137 + 300, 12.0);
        Check(e.ok && e.pos == 156617, "a correction minutes old already sets the next REFINE's baseline", e.why);
    }
    Check(tr.Tick(t + 1, true, 156617, 74.0, out) && out.endedBy == "autofocus" && out.rests.back().pos == 156617,
          "a new autofocus closes it with the same correction");
}

int main() {
    std::printf("REFINE follows the slope, sizes its search from tonight, learns from hand fixes (phase 198.6)\n");
    Slope();
    Expect();
    if (g_fail) { std::printf("\nfocus_walk: %d FAILED\n", g_fail); return 1; }
    std::printf("\nfocus_walk: all passed\n");
    return 0;
}
