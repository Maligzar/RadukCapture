// Phase 180.1: REPORT's feature checklist (core/FeatureConfirm.h) and the
// generated table it reads (core/FeatureStatusData.h).
#include "core/FeatureStatusData.h"
#include <cstdio>
#include <cstring>
#include <string>

using namespace raduk::core::features;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main() {
    std::printf("\n=== Phase 180.1: REPORT's feature checklist ===\n");
    // The generated table is there and holds the newest phases.
    CHECK(kRowCount > 50);
    CHECK(std::strlen(kLastSkyVersion) > 0);

    // Candidates: no sky-proven, no planned; NEW first, then newest phase.
    const Row rows[] = {
        {"10", "old gated", "Emulator-tested", false},
        {"176", "pointing", "Written, untested", true},
        {"77", "stack", "Rig-tested", false},
        {"179", "plan", "Planned", false},
        {"5", "proven", "Sky-proven", false},
        {"178", "ui", "Written, untested", true},
    };
    const auto c = Candidates(rows, 6);
    CHECK(c.size() == 4);
    CHECK(std::string(c[0]->phase) == "178" && std::string(c[1]->phase) == "176");
    CHECK(std::string(c[2]->phase) == "77" && std::string(c[3]->phase) == "10");
    for (auto* r : c) CHECK(std::string(r->status) != "Planned" && std::string(r->status) != "Sky-proven");
    const auto real = Candidates(kRows, kRowCount);
    CHECK(!real.empty());
    std::printf("  %zu of %d phases offered; first: %s %s\n", real.size(), kRowCount, real[0]->phase, real[0]->title);

    // A click cycles the answer and comes back round.
    Result r = Result::NotTried;
    r = Next(r); CHECK(r == Result::Works);
    r = Next(r); CHECK(r == Result::WorksAll);
    r = Next(r); CHECK(r == Result::Broken);
    r = Next(r); CHECK(r == Result::NotTried);

    // confirmations.json: only marked rows, pass/fail/complete, escaped.
    const Row q = {"181", "a \"quoted\" title", "Written, untested", true};
    const std::string j = ConfirmationsJson("20261129-2200", "3.3.107", "2026-11-29",
        {{&rows[1], Result::Works}, {&rows[5], Result::WorksAll}, {&rows[0], Result::NotTried},
         {&q, Result::Broken}});
    std::printf("%s", j.c_str());
    CHECK(j.find("\"phase\": \"176\", \"title\": \"pointing\", \"result\": \"pass\", \"complete\": false") != std::string::npos);
    CHECK(j.find("\"phase\": \"178\"") != std::string::npos && j.find("\"complete\": true") != std::string::npos);
    CHECK(j.find("\"phase\": \"10\"") == std::string::npos);
    CHECK(j.find("\"result\": \"fail\"") != std::string::npos && j.find("a \\\"quoted\\\" title") != std::string::npos);
    CHECK(ConfirmationsJson("s", "v", "d", {}).find("\"confirmations\": []") != std::string::npos);

    std::printf("feature_confirm: %s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
