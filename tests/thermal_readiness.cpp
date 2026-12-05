// thermal_readiness: phase 189.0. A synthetic tube cooling under falling
// air: tau is fitted, the mirror forecast matches the simulation, and a
// fast fall is called out instead of promised away.
#include "core/ThermalReadiness.h"
#include <cmath>
#include <cstdio>
#include <random>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

struct Sim { std::vector<ThermalSample> s; std::vector<double> mirror; };

// Tube air tau and mirror tau in minutes; air starts at air0 and falls at
// rate C/h; tube and mirror start at room. EAF readings rounded to 0.1 C
// plus noise (INFERRED resolution).
static Sim Run(double tauMin, double mirrorTauMin, double room, double air0, double rateCph,
               double minutes, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> g(0.0, 0.05);
    Sim r;
    double tube = room, mir = room;
    const double dt = 1.0;
    for (double t = 0; t <= minutes * 60; t += dt) {
        const double air = air0 + rateCph * t / 3600.0;
        tube = air + (tube - air) * std::exp(-dt / (tauMin * 60));
        mir = air + (mir - air) * std::exp(-dt / (mirrorTauMin * 60));
        if (std::fmod(t, 10.0) == 0.0) {
            ThermalSample p;
            p.tSec = 1000.0 + t;
            p.tubeC = std::round((tube + g(rng)) * 10.0) / 10.0;
            p.airC = std::round(air * 10.0) / 10.0;
            r.s.push_back(p); r.mirror.push_back(mir);
        }
    }
    return r;
}

int main() {
    // 1. Steady air, 20 C room to 8 C night, tube tau 20 min, mirror 40.
    {
        auto sim = Run(20, 40, 20, 8, 0, 30, 1);
        auto v = AssessThermal(sim.s);
        std::printf("steady, 30 min: %s\n", v.text.c_str());
        CHECK(v.fitted);
        CHECK(std::fabs(v.tauMin - 20) < 3);
        CHECK(std::fabs(v.mirrorDeltaC - (sim.mirror.back() - 8)) < 0.6);
        CHECK(!v.ready && v.readyAtSec > 0);
        // The truth: mirror reaches 1 C at 40 ln(12) = 99 min.
        const double predMin = (v.readyAtSec - 1000) / 60.0;
        std::printf("  forecast ready at %.0f min after setting out (truth 99)\n", predMin);
        CHECK(std::fabs(predMin - 99) < 15);
    }
    // 2. Later in the same run: ready.
    {
        auto sim = Run(20, 40, 20, 8, 0, 120, 2);
        auto v = AssessThermal(sim.s);
        std::printf("steady, 120 min: %s\n", v.text.c_str());
        CHECK(v.fitted && v.ready);
    }
    // 3. Air falling 0.6 C/h: still ready eventually, later than steady.
    {
        auto sim = Run(20, 40, 20, 8, -0.6, 40, 3);
        auto v = AssessThermal(sim.s);
        std::printf("falling 0.6 C/h: %s\n", v.text.c_str());
        CHECK(v.fitted && std::fabs(v.tauMin - 20) < 4);
        CHECK(!v.neverAtThisRate && v.readyAtSec > 0);
        CHECK(std::fabs(v.airRateCPerHour + 0.6) < 0.2);
    }
    // 4. Air falling 2 C/h: the mirror trails by about 2 x 40/60 = 1.3 C.
    {
        auto sim = Run(20, 40, 20, 8, -2.0, 60, 4);
        auto v = AssessThermal(sim.s);
        std::printf("falling 2 C/h: %s\n", v.text.c_str());
        CHECK(v.fitted && v.neverAtThisRate);
        CHECK(std::fabs(v.steadyLagC - 1.33) < 0.35);
    }
    // 5. Not enough yet; and a tube that came out already cold.
    {
        auto sim = Run(20, 40, 20, 8, 0, 5, 5);
        auto v = AssessThermal(sim.s);
        CHECK(!v.fitted && !v.ready);
        auto cold = Run(20, 40, 8.3, 8, 0, 15, 6);
        auto c = AssessThermal(cold.s);
        std::printf("came out cold: %s\n", c.text.c_str());
        CHECK(c.ready);
        CHECK(!AssessThermal({}).fitted);
    }
    if (fails) { std::printf("thermal_readiness: %d failure(s)\n", fails); return 1; }
    std::printf("thermal_readiness: all passed\n");
    return 0;
}
