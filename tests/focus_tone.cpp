// focus_tone: phase 194.0. A knob turned through focus with seeing noise:
// the pitch peaks near focus, slides rather than jumps, ticks on new
// bests, and says once that focus has been passed.
#include "core/FocusTone.h"
#include <cmath>
#include <cstdio>
#include <random>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    std::mt19937 rng(1);
    std::normal_distribution<double> seeing(0.0, 0.05);
    FocusTone tone;
    // Knob from -1 to +1 over 20 s at 30 Hz; focus at 0.1. Sharpness a
    // Lorentzian with 5% multiplicative seeing noise.
    double peakHz = 0, peakPos = 0, lastHz = 0, maxJumpOct = 0;
    int newBest = 0, passed = 0;
    double passedPos = 0;
    for (int i = 0; i <= 600; ++i) {
        const double t = i / 30.0, pos = -1.0 + 2.0 * t / 20.0;
        const double sharp = 100.0 / (1.0 + std::pow((pos - 0.1) / 0.15, 2)) * (1.0 + seeing(rng));
        const auto o = tone.Push(t, sharp);
        CHECK(o.hz > 0);
        if (o.hz > peakHz) { peakHz = o.hz; peakPos = pos; }
        if (lastHz > 0) maxJumpOct = std::max(maxJumpOct, std::fabs(std::log2(o.hz / lastHz)));
        lastHz = o.hz;
        if (o.tickNewBest) ++newBest;
        if (o.tickPassed) { ++passed; passedPos = pos; }
    }
    std::printf("peak %.0f Hz at knob %.2f (focus 0.10); %d new-best ticks; passed tick at %.2f; largest step %.4f octave\n",
                peakHz, peakPos, newBest, passedPos, maxJumpOct);
    CHECK(std::fabs(peakPos - 0.1) < 0.2);       // the smoothing and slide lag a little
    CHECK(peakHz > 330.0 * 2.5 && peakHz <= 1760.0 + 1e-6);   // about 1.7 decades up
    CHECK(newBest >= 3 && newBest <= 25);   // at most one each half second
    CHECK(passed == 1);
    CHECK(passedPos > 0.1 && passedPos < 0.4);
    CHECK(maxJumpOct <= 0.5 / 30.0 + 1e-9);      // rate limit at 30 Hz samples
    CHECK(lastHz < 450);                           // far from focus, low again

    // No target: silent; the best is kept.
    const double best = tone.Best();
    auto o = tone.Push(21.0, 0.0);
    CHECK(o.hz == 0 && tone.Best() == best);
    // Reset starts a new session.
    tone.Reset();
    o = tone.Push(0.0, 5.0);
    CHECK(std::fabs(o.hz - 330.0) < 1e-6);
    if (fails) { std::printf("focus_tone: %d failure(s)\n", fails); return 1; }
    std::printf("focus_tone: all passed\n");
    return 0;
}
