// seeing_run: phase 188.1b. The seeing figure beyond the HUD: a run's
// median for the observation record, the shake warning naming its
// frequency, the status window's row and the REPORT state's line.
#include "core/SeeingRun.h"
#include <cmath>
#include <cstdio>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    // 1. The shake warning names the frequency, and a cause by band.
    {
        std::printf("%s | %s | %s\n", ShakeWarning(6.3).c_str(), ShakeWarning(1.2).c_str(), ShakeWarning(48).c_str());
        CHECK(ShakeWarning(6.3) == "6.3 Hz: the tube or tripod is ringing");
        CHECK(ShakeWarning(1.2).find("1.2 Hz: the mount or tripod is swaying") == 0);
        CHECK(ShakeWarning(48).find("fan or motor") != std::string::npos);
        CHECK(ShakeWarning(0).empty() && ShakeWarning(-1).empty() && ShakeWarning(NAN).empty());
    }
    // 2. A run's figures: the median goes on record, not the best.
    {
        SeeingRun r; r.Begin();
        CHECK(!r.Has() && r.MedianArcsec() == 0.0);
        CHECK(r.LogLine().find("no seeing figure") != std::string::npos);
        r.Offer(1.4, false, 0, SeeingMode::PlanetOnly);
        r.Offer(0.9, false, 0, SeeingMode::PlanetOnly);
        r.Offer(2.0, true, 6.3, SeeingMode::PlanetOnly);
        r.Offer(0.0, false, 0, SeeingMode::PlanetOnly);   // ignored
        r.Offer(NAN, false, 0, SeeingMode::PlanetOnly);   // ignored
        std::printf("%s\n", r.LogLine().c_str());
        CHECK(r.Figures() == 3 && std::fabs(r.MedianArcsec() - 1.4) < 1e-12);
        CHECK(std::fabs(r.BestArcsec() - 0.9) < 1e-12 && std::fabs(r.WorstArcsec() - 2.0) < 1e-12);
        CHECK(r.Rough() && r.Mode() == "planet" && r.ShakeFigures() == 1 && std::fabs(r.ShakeHz() - 6.3) < 1e-12);
        CHECK(r.LogLine().find("median about 1.40\" over 3 figure(s)") != std::string::npos);
        CHECK(r.LogLine().find("6.3 Hz: the tube or tripod is ringing") != std::string::npos);
        r.Offer(1.0, false, 0, SeeingMode::DimmMask);
        CHECK(std::fabs(r.MedianArcsec() - 1.2) < 1e-12 && r.Mode() == "dimm");   // even count: the mean of the middle two
        r.Begin();
        CHECK(!r.Has() && !r.Rough() && r.ShakeFigures() == 0 && r.Mode().empty());
    }
    // 3. The status window's row.
    {
        SeeingNow n;
        SeeingStatus s = SeeingStatusFor(n);
        CHECK(s.show && s.pct == 0.0f && s.right == "--" && s.bar == "planet: collecting frames");
        n.mode = SeeingMode::DimmMask; n.text = "one image: is the mask on and the star split?";
        s = SeeingStatusFor(n);
        CHECK(s.bar == "DIMM: one image: is the mask on and the star split?");
        n = SeeingNow{}; n.ok = true; n.arcsec = 1.10;
        s = SeeingStatusFor(n);
        std::printf("row: [%s] %s %.0f%% tone %d\n", s.bar.c_str(), s.right.c_str(), s.pct, s.tone);
        CHECK(s.right == "1.10\"" && s.bar == "planet" && s.tone == 0 && std::fabs(s.pct - 82.857f) < 0.01f);
        n.rough = true; n.arcsec = 2.0;
        s = SeeingStatusFor(n);
        CHECK(s.right == "~2.00\"" && s.bar == "planet, rough (disc)" && s.tone == 1);
        n.shakeHz = 6.3;
        s = SeeingStatusFor(n);
        CHECK(s.tone == 2 && s.bar == "planet, rough (disc), shake 6.3 Hz left out");
        n = SeeingNow{}; n.ok = true; n.arcsec = 0.3; n.mode = SeeingMode::DimmMask; n.rough = true;
        s = SeeingStatusFor(n);
        CHECK(s.pct == 100.0f && s.bar == "DIMM, rough (exposure)");
        n.arcsec = 6.0; n.rough = false;
        s = SeeingStatusFor(n);
        CHECK(s.pct == 0.0f && s.tone == 2);
    }
    // 4. The REPORT state's line, with the run's median while it records.
    {
        SeeingNow n; n.ok = true; n.arcsec = 1.1; n.text = "seeing 1.10\" (r0 10.0 cm, jitter 0.42\" rms)";
        CHECK(SeeingReportLine(n) == "planet: seeing 1.10\" (r0 10.0 cm, jitter 0.42\" rms)");
        SeeingRun r; r.Begin(); r.Offer(1.2, false, 0, SeeingMode::PlanetOnly); r.Offer(1.0, false, 0, SeeingMode::PlanetOnly);
        const std::string l = SeeingReportLine(n, &r);
        std::printf("report: %s\n", l.c_str());
        CHECK(l.find("; this run's median 1.10\" over 2 figure(s)") != std::string::npos);
        SeeingRun empty;
        CHECK(SeeingReportLine(SeeingNow{}, &empty) == "planet: collecting frames");
    }
    if (fails) { std::printf("seeing_run: %d failure(s)\n", fails); return 1; }
    std::printf("seeing_run: all passed\n");
    return 0;
}
