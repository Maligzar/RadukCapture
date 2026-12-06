// Phase 176.2: tests for core/AltAzPointingModel.h.
#include "core/AltAzPointingModel.h"
#include <cmath>
#include <cstdio>
#include <random>

using namespace raduk::core;
using M = AltAzPointingModel;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

struct Mount {
    double p[6];
    void Correct(double mAlt, double mAz, double& dh, double& dA) const {
        const double D = 3.14159265358979323846 / 180.0;
        const double sh = std::sin(mAlt * D), ch = std::cos(mAlt * D);
        const double sA = std::sin(mAz * D), cA = std::cos(mAz * D);
        dh = p[1] + p[4] * cA + p[5] * sA;
        const double dAc = p[0] * ch + p[2] + p[3] * sh + (p[4] * sA - p[5] * cA) * sh;
        dA = dAc / ch;
    }
    AltAzPoint Observe(double mAlt, double mAz, double noiseDeg, std::mt19937& g) const {
        std::normal_distribution<double> n(0.0, noiseDeg);
        double dh, dA; Correct(mAlt, mAz, dh, dA);
        AltAzPoint pt; pt.mAlt = mAlt; pt.mAz = mAz;
        pt.tAlt = mAlt + dh + n(g);
        pt.tAz = M::Wrap360(mAz + dA + n(g) / std::cos(mAlt * 3.14159265358979 / 180.0));
        return pt;
    }
};

int main() {
    std::printf("\n=== Phase 176.2: alt-az pointing model ===\n");
    std::mt19937 g(176);
    // Degrees: IA 1.2, IE -0.6, CA 0.4, NPAE -0.25, AN 0.8 (base tilted), AW -0.5.
    const Mount mount{{1.2, -0.6, 0.4, -0.25, 0.8, -0.5}};

    // 1. Recover the terms from well-spread points, to arcminutes.
    {
        M m;
        const double alts[] = {25, 40, 55, 70, 30, 60, 45, 35};
        for (int i = 0; i < 8; ++i) m.Add(mount.Observe(alts[i], i * 45.0 + 10.0, 1.0 / 3600.0, g));
        CHECK(m.Fit() == 6);
        double worst = 0;
        for (int i = 0; i < 6; ++i) worst = std::fmax(worst, std::fabs(m.Param(i) - mount.p[i]) * 60.0);
        std::printf("  8 points: worst term error %.2f', rms %.2f'\n", worst, m.RmsArcmin());
        std::printf("  %s\n", m.Summary().c_str());
        CHECK(worst < 1.0);
        CHECK(m.RmsArcmin() < 0.5);
    }

    // 2. The owner's case: align on a target, slew away for two hours, slew
    //    back. The target has moved 30 deg in azimuth and changed altitude.
    {
        double dh, dA;
        // Single sync = the error at the synced point is removed, so the
        // miss elsewhere is the change in the correction.
        mount.Correct(50, 120, dh, dA);
        double dh2, dA2; mount.Correct(38, 150, dh2, dA2);
        const double syncMiss = std::hypot(dh2 - dh, (dA2 - dA) * std::cos(38 * 3.14159265358979 / 180.0));

        M m;
        const double pa[][2] = {{50, 120}, {30, 200}, {60, 260}, {45, 60}, {25, 320}, {70, 10}};
        for (auto& q : pa) m.Add(mount.Observe(q[0], q[1], 30.0 / 3600.0, g));   // 30" scatter
        m.Fit();
        // GoTo the target where it is now (38, 150): ask where to send the mount.
        double cmdAlt, cmdAz; m.MountForTrue(38, 150, cmdAlt, cmdAz);
        double edh, edA; mount.Correct(cmdAlt, cmdAz, edh, edA);
        const double landAlt = cmdAlt + edh, landAz = cmdAz + edA;
        const double miss = std::hypot(landAlt - 38, (landAz - 150) * std::cos(38 * 3.14159265358979 / 180.0));
        std::printf("  slew back after 2 h: single sync misses by %.2f deg, the model by %.3f deg\n",
                    syncMiss, miss);
        CHECK(syncMiss > 0.3);
        CHECK(miss < syncMiss / 10.0);
        CHECK(miss < 0.25);
    }

    // 3. Too few points: only the zero points, never extrapolated terms.
    {
        M m; m.Add(mount.Observe(45, 100, 0, g));
        CHECK(m.Fit() == 2);
        CHECK(m.Param(M::CA) == 0 && m.Param(M::AN) == 0);
        // With one point the model reproduces that point exactly (a sync).
        double dh, dA; m.Correction(45, 100, dh, dA);
        const auto& p = m.Points()[0];
        CHECK(std::fabs(dh - (p.tAlt - p.mAlt)) < 1e-9);
        CHECK(std::fabs(dA - M::Wrap180(p.tAz - p.mAz)) < 1e-9);
    }

    // 4. Bunched points (all within a few degrees): six terms cannot be
    //    separated, so it falls back rather than inventing them.
    {
        M m;
        for (int i = 0; i < 6; ++i) m.Add(mount.Observe(45.0 + 0.001 * i, 100.0 + 0.001 * i, 0, g));
        const int used = m.Fit();
        std::printf("  bunched points: %d terms\n", used);
        CHECK(used < 6);
    }

    // 5. MountForTrue inverts Correction.
    {
        M m; const double pa[][2] = {{20, 0}, {40, 90}, {60, 180}, {35, 270}, {50, 45}, {70, 300}};
        for (auto& q : pa) m.Add(mount.Observe(q[0], q[1], 0, g));
        m.Fit();
        double worst = 0;
        for (double alt = 15; alt <= 80; alt += 13)
            for (double az = 0; az < 360; az += 37) {
                double ma, mz, dh, dA; m.MountForTrue(alt, az, ma, mz); m.Correction(ma, mz, dh, dA);
                worst = std::fmax(worst, std::hypot(ma + dh - alt, M::Wrap180(mz + dA - az)) * 3600.0);
            }
        std::printf("  inverse worst %.3f\"\n", worst);
        CHECK(worst < 0.5);
    }

    // 6. Azimuth wrap: points across north fit like any others.
    {
        M m;
        const double pa[][2] = {{40, 359.5}, {50, 0.5}, {30, 90}, {60, 180}, {45, 270}, {35, 200}};
        for (auto& q : pa) m.Add(mount.Observe(q[0], q[1], 0, g));
        CHECK(m.Fit() == 6);
        CHECK(m.RmsArcmin() < 0.1);
    }

    // 6b. 2026-12-06, the owner's night: every ALIGN and lock was on
    //     Saturn, so the points sat along a few degrees of its track. The
    //     old fit took four terms from them (tilts of up to 13 degrees) and
    //     sent a GoTo to Uranus 1.4 degrees wide. Spread now decides.
    {
        const Mount qa{{2.0, -1.5, 0.3, -0.2, 0.6, -0.4}};   // a Quick Align a few degrees out
        M m;
        const double sat[][2] = {{41.7, 133.3}, {42.5, 135.0}, {43.1, 136.6}, {44.2, 139.7}};
        for (auto& q : sat) m.Add(qa.Observe(q[0], q[1], 1.0 / 60.0, g));   // 1' scatter
        const int used = m.Fit();
        std::printf("  points on one track: %d terms; %s\n", used, m.Summary().c_str());
        CHECK(used == 2);
        CHECK(m.Param(M::AN) == 0 && m.Param(M::AW) == 0 && m.Param(M::CA) == 0 && m.Param(M::NPAE) == 0);
        CHECK(m.Limit().find("azimuth") != std::string::npos);
        CHECK(m.Summary().find("held back") != std::string::npos);
        CHECK(m.AzSpreadDeg() > 6.0 && m.AzSpreadDeg() < 7.0);
        // Uranus, 45 deg away: the GoTo lands within half a degree, where
        // an extrapolated tilt fit landed 1.4 deg off.
        double cmdAlt, cmdAz; m.MountForTrue(41.2, 91.0, cmdAlt, cmdAz);
        double dh, dA; qa.Correct(cmdAlt, cmdAz, dh, dA);
        const double miss = std::hypot(cmdAlt + dh - 41.2,
                                       M::Wrap180(cmdAz + dA - 91.0) * std::cos(41.2 * 3.14159265358979 / 180.0));
        std::printf("  GoTo 45 deg from every point: misses by %.2f deg\n", miss);
        CHECK(miss < 0.5);
    }

    // 6c. Azimuth spread is measured across north, and enough of it (with
    //     altitude) brings the terms back; a tilt larger than any real base
    //     has is refused.
    {
        M m; AltAzPoint a; a.tAz = 350; a.tAlt = 30; m.Add(a); AltAzPoint b2; b2.tAz = 20; b2.tAlt = 30; m.Add(b2);
        CHECK(std::fabs(m.AzSpreadDeg() - 30.0) < 1e-9);
        M w; const double pa[][2] = {{30, 100}, {55, 175}, {40, 250}};
        for (auto& q : pa) w.Add(mount.Observe(q[0], q[1], 0, g));
        CHECK(w.Fit() == 6);
        CHECK(w.Limit().empty());
        const Mount tipped{{0.5, 0.2, 0.1, 0.0, 6.0, 0.0}};   // a 6-degree tilt: not physical
        M t; for (auto& q : pa) t.Add(tipped.Observe(q[0], q[1], 0, g));
        CHECK(t.Fit() == 2);
        CHECK(!t.Limit().empty());
    }

    // 7. CSV round trip, and no site in it.
    {
        M m; m.Add(mount.Observe(40, 120, 0, g)); m.Add(mount.Observe(55, 250, 0, g));
        const std::string csv = m.ToCsv();
        M back; CHECK(back.FromCsv(csv) == 2);
        if (back.Points().size() == 2) CHECK(std::fabs(back.Points()[1].tAz - m.Points()[1].tAz) < 1e-4);
        CHECK(csv.find("lat") == std::string::npos);
        m.Trim(1); CHECK(m.Points().size() == 1);
    }

    // 8. Nearest point (176.4): across north, and none.
    {
        M m; AltAzPoint a; a.tAlt = 40; a.tAz = 359; m.Add(a);
        AltAzPoint b; b.tAlt = 60; b.tAz = 180; m.Add(b);
        CHECK(std::fabs(m.NearestPointDeg(40, 1) - 2.0 * std::cos(40 * 3.14159265358979 / 180.0)) < 0.01);
        CHECK(std::fabs(m.NearestPointDeg(60, 180)) < 1e-6);
        M e; CHECK(e.NearestPointDeg(10, 10) < 0);
        a.t = 100; b.t = 250; M t2; t2.Add(a); t2.Add(b); CHECK(t2.NewestT() == 250);
    }

    // 9. Merging (176.6): a lock on the same target again replaces the old
    // point, newest last; one 2 deg away joins; across north counts as near.
    {
        M m; AltAzPoint a; a.tAlt = 40; a.tAz = 359.8; a.t = 1; m.AddMerging(a);
        AltAzPoint b; b.tAlt = 60; b.tAz = 180; b.t = 2; CHECK(!m.AddMerging(b));
        AltAzPoint c; c.tAlt = 40.3; c.tAz = 0.2; c.t = 3; CHECK(m.AddMerging(c));
        CHECK(m.Points().size() == 2);
        if (m.Points().size() == 2) { CHECK(m.Points()[1].t == 3); CHECK(m.Points()[0].t == 2); }
        AltAzPoint d; d.tAlt = 62; d.tAz = 180; CHECK(!m.AddMerging(d));
        CHECK(m.Points().size() == 3);
    }

    std::printf("altaz_pointing_model: %s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
