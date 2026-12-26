// ============================================================
//  Tonight's tracking limits (core/TrackLimits.h)
//
//  Phase 228.0. The owner: "either fix tracking or find the limits of it".
//    1. a steady lock: no stick-slip, whatever the noise;
//    2. a tube held still then let go: one stick-slip, its size;
//    3. a steady drift (a slow rate error) is not a stick-slip;
//    4. one let-go is counted once, and a gap starts the history again;
//    5. creep in "/min from the integral, once a minute;
//    6. calibration azimuth lag kept with the worst;
//    7. the lines name the heater controller's place;
//    8. the tracker feeds it while LOCKED and logs the summary.
// ============================================================

#include "core/TrackLimits.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using namespace raduk::core::tracklimits;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& why = "") {
    printf("  %s %s%s%s\n", ok ? "ok  " : "FAIL", what, why.empty() ? "" : ": ", why.c_str());
    if (!ok) ++g_fail;
}
static bool Has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }
static std::string ReadSrc(const char* rel) {
    const char* pre[] = { "", "../", "../../", "../../../", "../../../../" };
    for (const char* p : pre) {
        std::ifstream f(std::string(p) + rel, std::ios::binary);
        if (f) { std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
    }
    return "";
}
static double Noise(int i) { return 0.4 * std::sin(i * 1.7) + 0.3 * std::sin(i * 4.3); }

int main() {
    printf("tracking limits\n");
    const double dt = 0.5;
    {   // 1
        Meter m; int slips = 0;
        for (int i = 0; i < 2400; ++i) slips += m.Feed(100 + i * dt, Noise(i), Noise(i + 7), 0.05, -0.02);
        Check(slips == 0 && m.Slips() == 0, "1. twenty minutes of a steady lock: none");
        Check(std::fabs(m.LockedHours() - 2400 * dt / 3600.0) < 0.01, "1. locked time counted");
    }
    {   // 2: still for 10 s, then 9" within one second
        Meter m; double t = 0; int i = 0, slips = 0;
        for (; i < 20; ++i, t += dt) slips += m.Feed(t, 1.0 + 0.1 * Noise(i), 0, 0, 0);
        slips += m.Feed(t, 5.5, 0, 0, 0); t += dt; ++i;
        slips += m.Feed(t, 10.0, 0, 0, 0); t += dt; ++i;
        for (int k = 0; k < 20; ++k, t += dt, ++i) slips += m.Feed(t, 10.0 - k * 0.4, 0, 0, 0);
        Check(slips == 1 && m.Slips() == 1, "2. held then let go: one stick-slip", std::to_string(m.Slips()));
        Check(std::fabs(m.LastSlip().sizeAs - 9.0) < 0.6, "2. its size", std::to_string(m.LastSlip().sizeAs));
        Check(std::fabs(m.SlipWorstAs() - m.SlipMedianAs()) < 1e-9, "2. worst and median of one");
    }
    {   // 3: 2 "/s steady drift is a rate error, not a let-go
        Meter m; int slips = 0;
        for (int i = 0; i < 200; ++i) slips += m.Feed(i * dt, i * dt * 2.0, 0, 0, 0);
        Check(slips == 0, "3. a steady drift is not a stick-slip");
    }
    {   // 4
        Meter m; double t = 0; int slips = 0;
        for (int i = 0; i < 10; ++i, t += dt) slips += m.Feed(t, 0, 0, 0, 0);
        for (int k = 1; k <= 4; ++k, t += dt) slips += m.Feed(t, k * 2.5, 0, 0, 0);   // 10" over 2 s
        for (int k = 0; k < 20; ++k, t += dt) slips += m.Feed(t, 10.0, 0, 0, 0);     // then still
        Check(slips == 1, "4. one let-go counted once", std::to_string(slips));
        Meter g; double tt = 0; int s2 = 0;
        for (int i = 0; i < 10; ++i, tt += dt) s2 += g.Feed(tt, 0, 0, 0, 0);
        tt += 30.0;   // a loss
        s2 += g.Feed(tt, 20.0, 0, 0, 0);
        Check(s2 == 0, "4. after a gap the history starts again (no let-go across a loss)");
    }
    {   // 5
        Meter m;
        for (int i = 0; i < 2 * 600 + 1; ++i) m.Feed(i * dt, 0, 0, i < 600 ? 0.02 : 0.04, -0.01);
        Check(m.CreepSamples() == 10, "5. one creep sample a minute", std::to_string(m.CreepSamples()));
        Check(std::fabs(m.CreepAzWorst() - 2.4) < 1e-6 && std::fabs(m.CreepAltMedian() + 0.6) < 1e-6,
              "5. creep in \"/min from the integral");
    }
    {   // 6, 7
        Meter m;
        m.AddAzLag(0.0); m.AddAzLag(2.4); m.AddAzLag(1.1);
        Check(m.AzLags() == 3 && m.AzLagWorst() == 2.4, "6. calibration azimuth lag, worst kept");
        const auto lines = SummaryLines(m, "tube");
        std::string all; for (auto& l : lines) all += l + "\n";
        Check(lines.size() == 4 && Has(all, "on the tube's front") && Has(all, "worst 2.4 s") &&
              Has(all, "stick-slip: none seen"), "7. the summary", all);
        Check(Has(MountingWords("tripod"), "tripod") && Has(MountingWords(""), "not recorded"),
              "7. tripod, and not said");
        Slip s; s.sizeAs = 12.3;
        Check(Has(SlipLine(s, 2, "tube"), "stick-slip 2: let go 12.3\""), "7. each let-go logged");
    }
    {   // 8
        const std::string ct = ReadSrc("src/core/CentroidTracker.cpp");
        const std::string rc = ReadSrc("src/core/RigConfig.h");
        Check(!ct.empty() && !rc.empty(), "8. sources found");
        Check(Has(ct, "m_limits.Feed(tS, aAltRaw, aAzRaw, sa.integ, sb.integ)") &&
              Has(ct, "stage == AcquisitionStage::Locked && !zenith"), "8. fed while LOCKED, before the dead band");
        Check(Has(ct, "m_limits.AddAzLag(azLag)"), "8. each calibration's azimuth lag");
        Check(Has(ct, "for (const auto& line : LimitsSummary())"), "8. the summary logged when guiding stops");
        Check(Has(rc, "\"HeaterControllerOn\""), "8. rig.ini HeaterControllerOn");
    }
    printf(g_fail ? "FAILED: %d\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
