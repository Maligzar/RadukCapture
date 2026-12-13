// af_run: Phase 174.6. An autofocus run read back from the focus history:
// its V-curve, a robust fit, the trend lines, and whether it may teach the
// focus-temperature model.
//
// Cases 1 and 2 are shaped on the owner's 2026-12-13 reference: two runs
// three minutes apart on another rig, one at R2 0.99 and one whose last two
// samples went wrong (a jump up, then a drop back) at R2 0.65, 15 steps
// apart. Robust fitting must save the second without a re-run.
#include "core/AfRun.h"
#include <cstdio>
#include <string>

using namespace raduk::core::afrun;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static double Hfd(double x, double focus = 43676.0, double atBest = 3.58) {
    const double a = (11.0 * 11.0 - atBest * atBest) / (200.0 * 200.0);
    return std::sqrt(a * (x - focus) * (x - focus) + atBest * atBest);
}

// A sweep line as the app writes it: the coarse score is 1000/HFD, out and back.
static std::string SweepLine(const std::string& id, long long unix, const std::vector<double>& pos,
                        const std::vector<double>& hfdOut, const std::vector<double>& hfdBack,
                        bool success = true, const char* rig = "hardware", const char* train = "") {
    auto arr = [](const std::vector<double>& v, bool score) {
        std::string o = "[";
        for (size_t i = 0; i < v.size(); ++i) {
            char b[32];
            std::snprintf(b, sizeof b, "%s%.4f", i ? "," : "", score ? (v[i] > 0 ? 1000.0 / v[i] : 0.0) : v[i]);
            o += b;
        }
        return o + "]";
    };
    std::string s = "{\"kind\":\"sweep\",\"format\":1,\"id\":\"" + id + "\",\"unix\":" + std::to_string(unix) +
                    ",\"at\":{\"target\":\"Jupiter\",\"filter\":\"UV/IR cut\",\"focuser_temp_c\":4,\"rig\":\"" + rig +
                    "\",\"train\":\"" + train + "\"},\"success\":" + (success ? "true" : "false") +
                    ",\"start\":43600,\"result\":43680,\"message\":\"" + (success ? "" : "focus never bracketed") +
                    "\",\"coarse\":{\"pos\":" + arr(pos, false) + ",\"out\":" + arr(hfdOut, true) +
                    ",\"back\":" + arr(hfdBack, true) + "},\"fine\":{\"used\":false}}";
    return s;
}

static raduk::core::replay::J Parse(const std::string& s) {
    raduk::core::replay::J j;
    raduk::core::replay::Reader(s).Parse(j);
    return j;
}

int main() {
    std::vector<double> pos, clean;
    for (int i = 0; i < 11; ++i) { pos.push_back(43476.0 + 40.0 * i); clean.push_back(Hfd(pos.back())); }

    // 1. A clean run: the minimum where it is, R2 near 1, both trend lines,
    //    meeting near the minimum.
    {
        std::vector<double> o = clean, b = clean;
        for (size_t i = 0; i < o.size(); ++i) { o[i] *= (i % 2 ? 1.03 : 0.97); b[i] *= (i % 2 ? 0.98 : 1.02); }
        const Run r = RunFrom(Parse(SweepLine("good", 1795300000, pos, o, b)));
        CHECK(r.kind == "sweep");
        CHECK(r.metric == "HFD px");
        CHECK(r.curve.size() == 11);
        CHECK(r.fit.ok && r.fit.method == "hyperbolic");
        CHECK(std::fabs(r.fit.vertexPos - 43676.0) < 15.0);
        CHECK(std::fabs(r.fit.vertexY - 3.58) < 0.3);
        CHECK(r.fit.r2 > 0.98);
        CHECK(r.fit.dropped == 0);
        CHECK(r.fit.left.ok && r.fit.right.ok && r.fit.left.slope < 0 && r.fit.right.slope > 0);
        CHECK(r.fit.left.r2 > 0.9 && r.fit.right.r2 > 0.9);
        CHECK(std::isfinite(r.fit.crossPos) && std::fabs(r.fit.crossPos - 43676.0) < 60.0);
        CHECK(r.fit.Good());
        CHECK(r.curve[1].err > 0.0);                      // out and back differ: an error bar
        std::printf("  clean  vertex %.0f  HFD %.2f  R2 %.3f  L %.2f R %.2f  cross %.0f\n",
                    r.fit.vertexPos, r.fit.vertexY, r.fit.r2, r.fit.left.r2, r.fit.right.r2, r.fit.crossPos);
    }

    // 2. The last two samples go wrong (a jump up, then a drop back), the
    //    rest clean. A plain fit is poor; the robust one sets the two aside
    //    and finds the minimum within the clean run's reach.
    {
        std::vector<double> bad = clean;
        bad[9] = clean[9] + 3.5;    // a jump, near 43836
        bad[10] = 6.0;              // a drop back, the star lost to the detector
        std::vector<Sample> s;
        for (size_t i = 0; i < pos.size(); ++i) { Sample p; p.pos = pos[i]; p.y = bad[i]; s.push_back(p); }
        Fit plain;
        CHECK(FitOnce(s, true, plain));
        CHECK(plain.r2 < 0.85);
        const Run r = RunFrom(Parse(SweepLine("spoiled", 1795300180, pos, bad, bad)));
        CHECK(r.fit.dropped == 2);
        CHECK(r.curve[9].dropped && r.curve[10].dropped);
        CHECK(r.fit.r2 > 0.98);
        CHECK(std::fabs(r.fit.vertexPos - 43676.0) < 20.0);
        CHECK(r.fit.Good());
        CHECK(r.fit.rightN >= 2);
        std::printf("  spoiled  plain R2 %.2f at %.0f; robust R2 %.3f at %.0f, %d set aside\n",
                    plain.r2, plain.vertexPos, r.fit.r2, r.fit.vertexPos, r.fit.dropped);
    }

    // 3. No V at all: noise around a level. Poor, whatever it fits.
    {
        std::vector<double> flat;
        for (int i = 0; i < 11; ++i) flat.push_back(8.0 + ((i * 7) % 5) * 0.4);
        const Run r = RunFrom(Parse(SweepLine("flat", 1795300300, pos, flat, flat)));
        CHECK(r.fit.verdict == "poor");
        CHECK(!r.fit.why.empty());
    }

    // 4. Not bracketed: focus beyond the sweep's end. Poor.
    {
        std::vector<double> side;
        for (double x : pos) side.push_back(Hfd(x, 44200.0));
        const Run r = RunFrom(Parse(SweepLine("side", 1795300400, pos, side, side)));
        CHECK(r.fit.verdict == "poor");
    }

    // 5. Three readable samples: too few to fit.
    {
        std::vector<double> few = clean;
        for (size_t i = 3; i < few.size(); ++i) few[i] = 0.0;   // nothing measured
        const Run r = RunFrom(Parse(SweepLine("few", 1795300500, pos, few, few)));
        CHECK(!r.fit.ok);
        CHECK(r.fit.verdict == "poor");
        CHECK(r.curve[5].dropped && r.curve[5].why == "no reading");
    }

    // 6. A failed run is failed, and teaches the model nothing, unless the
    //    owner then set the focuser by hand.
    {
        const auto j = Parse(SweepLine("failed", 1795300600, pos, clean, clean, false));
        const Run r = RunFrom(j);
        CHECK(r.fit.verdict == "failed");
        CHECK(!TeachesModel(j, false));
        CHECK(TeachesModel(j, true));
        const auto g = Parse(SweepLine("good2", 1795300700, pos, clean, clean));
        CHECK(TeachesModel(g, false));
        std::vector<double> flat(11, 8.0);
        for (int i = 0; i < 11; ++i) flat[i] += ((i * 7) % 5) * 0.4;
        const auto p = Parse(SweepLine("poor", 1795300800, pos, flat, flat));
        CHECK(!TeachesModel(p, false));
        CHECK(TeachesModel(p, true));
    }

    // 7. The night of 2026-11-22 (tests/focus_replay.cpp): a target fading
    //    through the sweep. Read back as a run with a curve; its verdict is
    //    whatever the fit says, but it must parse, and its fit's summary
    //    must be JSON the reader takes back.
    {
        const std::string night =
            "{\"kind\":\"sweep\",\"format\":1,\"id\":\"night-2310\",\"unix\":1795300223,\"at\":{\"target\":\"Saturn\","
            "\"focuser_temp_c\":14},\"success\":true,\"fine_only\":false,\"start\":168665,\"result\":165984,"
            "\"coarse\":{\"pos\":[165665,166265,166865,167465,168065,168665,169265,169865,170465,171065,171665],"
            "\"out\":[14.6,14.8,14.7,14.6,14.6,14.3,14.0,8.3,6.3,5.1,4.8],"
            "\"back\":[4.6,4.6,4.5,4.7,4.6,4.6,4.6,4.6,4.6,4.8,4.5]},"
            "\"fine\":{\"used\":true,\"peak\":165984,\"pos\":[165786,165986,166186,166386,166586,166786,166986],"
            "\"score\":[0.2119,0.2209,0.2198,0.2086,0.223,0.2238,0.2027],\"spread\":[]}}";
        const Run r = RunFrom(Parse(night));
        CHECK(r.curve.size() == 11);
        CHECK(r.finePoints == 7);
        CHECK(r.fineUsed);
        CHECK(std::isfinite(r.focC) && r.focC == 14.0);
        const auto fj = Parse(FitJson(r.fit));
        CHECK(fj.t == raduk::core::replay::J::Obj);
        CHECK(fj["verdict"].s == r.fit.verdict);
        CHECK(fj["metric"].s == "hfd_px");
        CHECK(r.fit.verdict == "poor");           // the two visits disagree: the target faded
        CHECK(!TeachesModel(Parse(night), false));
        CHECK(TeachesModel(Parse(night), true));  // the owner then set 168,893 by hand
        std::printf("  night-2310  verdict %s (%s)  R2 %.2f\n", r.fit.verdict.c_str(), r.fit.why.c_str(), r.fit.r2);
    }

    // 8. A fine-only run: the edge score, higher is better, a parabola.
    {
        std::string fp = "[", fs = "[", fsp = "[";
        for (int i = 0; i < 9; ++i) {
            const double x = 50000.0 + 150.0 * i, d = (x - 50620.0) / 600.0;
            char b[64];
            std::snprintf(b, sizeof b, "%s%.0f", i ? "," : "", x); fp += b;
            std::snprintf(b, sizeof b, "%s%.4f", i ? "," : "", 0.30 - 0.12 * d * d); fs += b;
            std::snprintf(b, sizeof b, "%s0.05", i ? "," : ""); fsp += b;
        }
        const std::string line = "{\"kind\":\"sweep\",\"id\":\"fo\",\"unix\":1795301000,\"at\":{},\"success\":true,"
                                 "\"fine_only\":true,\"start\":50500,\"result\":50620,\"coarse\":{\"pos\":[]},"
                                 "\"fine\":{\"used\":true,\"pos\":" + fp + "],\"score\":" + fs + "],\"spread\":" + fsp + "]}}";
        const Run r = RunFrom(Parse(line));
        CHECK(r.kind == "fine only");
        CHECK(r.metric == "edge score");
        CHECK(r.fit.method == "parabolic");
        CHECK(std::fabs(r.fit.vertexPos - 50620.0) < 5.0);
        CHECK(r.fit.Good());
        CHECK(r.curve[0].err > 0.0);
    }

    // 9. The history: this rig and train only, oldest first, settings read back.
    {
        std::string h = SweepLine("a", 1795300000, pos, clean, clean) + "\n" +
                        SweepLine("b", 1795300100, pos, clean, clean, true, "emulator") + "\n" +
                        SweepLine("c", 1795300050, pos, clean, clean, true, "hardware", "Z73") + "\n" +
                        "{\"kind\":\"followup\",\"sweep\":\"a\",\"settled\":43680}\n" +
                        "not json\n";
        std::string withSet = SweepLine("d", 1795300200, pos, clean, clean, true, "hardware", "8SE");
        withSet.insert(withSet.size() - 1, ",\"run_kind\":\"sweep\",\"duration_s\":91.5,\"settings\":{\"step\":600,"
                                           "\"points\":11,\"frames_per_point\":8,\"settle_ms\":600,\"backlash\":200,"
                                           "\"overshoot\":0,\"final_dir\":1,\"backlash_method\":\"overshoot\"}");
        h += withSet + "\n";
        const auto runs = RunsFromHistory(h, "hardware", "8SE");
        CHECK(runs.size() == 2);                       // a (no train named) and d; b is the emulator, c another train
        if (runs.size() == 2) {
            CHECK(runs[0].id == "a" && runs[1].id == "d");
            CHECK(runs[1].stepSize == 600 && runs[1].settleMs == 600 && runs[1].backlashMethod == "overshoot");
            CHECK(std::fabs(runs[1].durationS - 91.5) < 1e-9);
        }
        CHECK(RunsFromHistory(h, "emulator", "").size() == 1);
        CHECK(RunsFromHistory(h, "hardware", "", 1).size() == 1);   // the cap keeps the newest
    }

    std::printf("af_run: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
