// apparition_ledger: phase 193.0. A season where the jet stream drives
// the detail and altitude does not: the ledger ranks them that way, keeps
// the best run per night, round-trips its CSV, and waits for 8 nights.
#include "core/ApparitionLedger.h"
#include <cmath>
#include <cstdio>
#include <random>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static std::vector<LedgerRow> Season(int nights, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> jet(5, 60), alt(25, 60), u(0, 1);
    std::normal_distribution<double> g(0, 0.03);
    std::vector<LedgerRow> rows;
    for (int n = 0; n < nights; ++n) {
        char night[32];
        std::snprintf(night, sizeof night, "2026-%02d-%02d", 9 + n / 28, 1 + n % 28);
        const double j = jet(rng);
        for (int run = 0; run < 3; ++run) {
            LedgerRow r;
            r.night = night; r.target = "Jupiter"; r.runFile = std::string("run, ") + std::to_string(run) + ".ser";
            r.jetMs = j;
            r.altDeg = alt(rng);
            r.detailArcsec = 0.6 + 0.02 * j + 0.15 * run + std::fabs(g(rng));
            r.seeingArcsec = 0.5 + 0.03 * j + std::fabs(g(rng));
            r.mirrorDeltaC = u(rng) * 2;
            r.collimFrac = -1;   // never measured
            rows.push_back(r);
        }
    }
    return rows;
}

int main() {
    // 1. Too few nights: nothing ranked.
    {
        auto rep = AnalyseLedger(Season(5, 1), "Jupiter");
        std::printf("%s\n", rep.summary.c_str());
        CHECK(rep.nights == 5 && rep.factors.empty());
    }
    // 2. A season of 30 nights.
    {
        auto rows = Season(30, 2);
        auto rep = AnalyseLedger(rows, "Jupiter");
        std::printf("%s\n", rep.summary.c_str());
        for (const auto& f : rep.factors) std::printf("  %-12s %s\n", f.name.c_str(), f.reading.c_str());
        CHECK(rep.nights == 30);
        CHECK(!rep.factors.empty());
        const LedgerFactor* jet = nullptr, *alt = nullptr, *col = nullptr;
        for (const auto& f : rep.factors) {
            if (f.name == "jet stream") jet = &f;
            if (f.name == "altitude") alt = &f;
            if (f.name == "collimation") col = &f;
        }
        CHECK(jet && jet->rho > 0.8 && jet->pApprox < 0.001);
        CHECK(alt && alt->pApprox > 0.01);
        CHECK(col && col->nights == 0);
        CHECK(rep.factors.front().name == "jet stream" || rep.factors.front().name == "seeing");
        // Best per night is run 0 of each night.
        for (const auto& b : BestPerNight(rows, "Jupiter")) CHECK(b.runFile == "run, 0.ser");
        CHECK(BestPerNight(rows, "Saturn").empty());
        // CSV round trip, including a comma in a file name.
        LedgerRow back;
        CHECK(ParseLedgerLine(LedgerLine(rows[4]), back));
        CHECK(back.runFile == rows[4].runFile && back.night == rows[4].night);
        CHECK(std::fabs(back.detailArcsec - rows[4].detailArcsec) < 1e-3);
        CHECK(!ParseLedgerLine(LedgerHeader(), back));
    }
    // 3. The p-value is sane: rho 0.5 over 30 is about 0.005; 0.1 is not significant.
    {
        const double p1 = ledger_detail::CorrP(0.5, 30), p2 = ledger_detail::CorrP(0.1, 30);
        std::printf("p(0.5, 30) = %.4f, p(0.1, 30) = %.3f\n", p1, p2);
        CHECK(p1 > 0.002 && p1 < 0.01);
        CHECK(p2 > 0.5);
    }
    if (fails) { std::printf("apparition_ledger: %d failure(s)\n", fails); return 1; }
    std::printf("apparition_ledger: all passed\n");
    return 0;
}
