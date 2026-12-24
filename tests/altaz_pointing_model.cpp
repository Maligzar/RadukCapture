// Phase 176.2: tests for core/AltAzPointingModel.h.
#include "core/AltAzPointingModel.h"
#include "core/SkyRates.h"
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

    // 10. 2026-12-19: points loaded from the file are on probation. The
    // owner Quick Aligns before launch, so a power cycle and a fresh Quick
    // Align look like the alignment the points were measured in.
    {
        const double now = 1766100000.0;   // seconds since 1970
        const Mount tonight{{1.2 + 1.5, -0.6 + 0.8, 0.4, -0.25, 0.8, -0.5}};   // north and level set again, 1.7 deg off
        M saved;
        const double spots[][2] = {{20, 100}, {60, 140}, {35, 200}, {70, 260}, {25, 300}, {50, 30}};
        for (auto& sp : spots) { AltAzPoint p = mount.Observe(sp[0], sp[1], 0.003, g); p.t = now - 30 * 3600.0; saved.Add(p); }
        saved.Fit();
        const std::string csv = saved.ToCsv();

        // Another night: fitted and shown, not applied.
        M m; CHECK(m.FromCsv(csv) == 6); m.Fit(); m.MarkLoaded(now);
        CHECK(m.Fitted() && !m.Active() && !m.Confirmed() && m.CheckPending());
        CHECK(m.Summary().find("not applied") != std::string::npos);
        CHECK(std::fabs(m.NewestAgeHours(now) - 30.0) < 1e-6);
        // The same alignment after all: a new point agrees, the old ones apply.
        {
            M k; k.FromCsv(csv); k.Fit(); k.MarkLoaded(now);
            double miss = -1;
            const AltAzPoint same = mount.Observe(45, 160, 0.003, g);
            CHECK(k.CheckFrame(same, miss) == M::Frame::Agrees && miss < 0.05);
            k.Confirm();
            CHECK(k.Active() && !k.CheckPending());
            std::printf("  loaded points, same alignment: the new point lands %.1f' from their prediction - kept\n", miss * 60.0);
        }
        // A new Quick Align: the new point disagrees; the caller clears.
        {
            double miss = -1;
            const AltAzPoint fresh = tonight.Observe(45, 160, 0.003, g);
            CHECK(m.CheckFrame(fresh, miss) == M::Frame::Disagrees && miss > M::kFrameTolDeg);
            std::printf("  loaded points, new Quick Align: off by %.2f deg - start again\n", miss);
            m.Clear(); CHECK(m.Confirmed() && !m.CheckPending());
            m.Add(fresh); m.Fit(); CHECK(m.Active());
            double miss2 = -1; CHECK(m.CheckFrame(tonight.Observe(30, 250, 0.003, g), miss2) == M::Frame::NoCheck);
        }
        // The same night (an app restart): applied at once, still checked once.
        {
            M r; r.FromCsv(csv); r.Fit(); r.MarkLoaded(now - 29 * 3600.0);   // one hour after the newest point
            CHECK(r.Active() && r.CheckPending());
            double miss = -1;
            CHECK(r.CheckFrame(tonight.Observe(45, 160, 0.003, g), miss) == M::Frame::Disagrees);
        }
        // Nothing saved: nothing to check.
        { M e; e.MarkLoaded(now); CHECK(e.Confirmed() && !e.CheckPending()); }
    }

    // 11. The owner's case: ALIGN on Saturn, slew to Uranus, ALIGN again, no
    // bright star. Thursday's positions (Saturn az 194 alt 56, Uranus az 110
    // alt 61: 84 deg of azimuth apart, so four terms). Against one sync, the
    // last ALIGN alone (two terms, one point).
    {
        AltAzPoint sat = mount.Observe(56, 194, 0.003, g), ura = mount.Observe(61, 110, 0.003, g);
        M two; two.Add(sat); two.Add(ura); two.Fit();
        M one; one.Add(ura); one.Fit();
        CHECK(two.TermsUsed() == 4 && one.TermsUsed() == 2);
        const double goals[][2] = {{30, 90}, {40, 250}, {66, 215}, {75, 150}};
        double worstTwo = 0, worstOne = 0;
        for (auto& gl : goals) {
            // Where the tube really ends up when the mount is sent where each
            // model says, against where it should be.
            double ma, mz, dh, dA;
            two.MountForTrue(gl[0], gl[1], ma, mz); mount.Correct(ma, mz, dh, dA);
            const double eTwo = M::SepDeg(ma + dh, mz + dA, gl[0], gl[1]);
            one.MountForTrue(gl[0], gl[1], ma, mz); mount.Correct(ma, mz, dh, dA);
            const double eOne = M::SepDeg(ma + dh, mz + dA, gl[0], gl[1]);
            std::printf("  GoTo alt %2.0f az %3.0f: Saturn + Uranus misses by %.2f deg, Uranus alone by %.2f\n",
                        gl[0], gl[1], eTwo, eOne);
            worstTwo = std::fmax(worstTwo, eTwo); worstOne = std::fmax(worstOne, eOne);
        }
        CHECK(worstTwo < worstOne);
    }

    // 12. 2026-12-19: PLANET LOCK's rates from where the tube really points.
    // With the model on, ALIGN no longer syncs the hand control, so its
    // alt/az keeps Quick Align's error. Jupiter after the meridian on
    // 2026-12-18 (alt 66, az 215), site latitude 33.8.
    {
        const double lat = 33.8;
        const Mount qa{{1.5, -0.8, 0.2, -0.1, 0.4, -0.3}};   // a Quick Align 1-2 deg out
        M m;
        const double spots[][2] = {{56, 194}, {61, 110}, {35, 90}, {70, 250}};
        for (auto& sp : spots) m.Add(qa.Observe(sp[0], sp[1], 0.003, g));
        m.Fit();
        CHECK(m.Active());
        // The tube is on Jupiter at true alt 66 az 215; the hand control
        // reads where the uncorrected mount thinks that is.
        double hcAlt = 0, hcAz = 0; m.MountForTrue(66.0, 215.0, hcAlt, hcAz);
        double tAltR = 0, tAzR = 0, hAltR = 0, hAzR = 0, cAltR = 0, cAzR = 0;
        AxisRatesAt(66.0, 215.0, lat, tAltR, tAzR);
        AxisRatesAt(hcAlt, hcAz, lat, hAltR, hAzR);
        double cAlt = hcAlt, cAz = hcAz;
        CHECK(m.CorrectedPosition(cAlt, cAz));
        AxisRatesAt(cAlt, cAz, lat, cAltR, cAzR);
        const double errHc = std::hypot(hAzR - tAzR, hAltR - tAltR), errC = std::hypot(cAzR - tAzR, cAltR - tAltR);
        std::printf("  lock rates at Jupiter alt 66 az 215: hand control's position off by %.2f\"/s, corrected %.3f\"/s\n",
                    errHc, errC);
        CHECK(errC < 0.05 && errHc > 0.5);
        CHECK(std::fabs(cAlt - 66.0) < 0.01 && std::fabs(M::Wrap180(cAz - 215.0)) < 0.02);
        // Not applied: no model, a model on probation, or a correction over the cap.
        double a = 50, z = 100;
        M none; CHECK(!none.CorrectedPosition(a, z) && a == 50 && z == 100);
        M held; held.FromCsv(m.ToCsv()); held.Fit(); held.MarkLoaded(1e12);   // points far older than 6 h
        CHECK(!held.CorrectedPosition(a, z) && a == 50);
        CHECK(!m.CorrectedPosition(a, z, 0.1) && a == 50);
        double na = NAN, nz = 10; CHECK(!m.CorrectedPosition(na, nz));
    }

    // 2026-12-23: the owner's 2026-12-21 night. The hand control was never
    // synced: 20.0, 12.9 and 12.7 deg off, and every point was refused at
    // 10 deg, so AltAzModel=1 never took. The first point may be 40 deg
    // off now; the next ones are judged against the model's prediction.
    {
        const Mount off{{15.0, -5.0, 0.0, 0.0, 0.0, 0.0}};   // a zero-point offset, IA 15, IE -5
        M m;
        const AltAzPoint p1 = off.Observe(50, 200, 0.0, g);
        const auto c1 = m.CheckPlausible(p1);
        std::printf("  first point %.1f deg off the hand control: %s\n", c1.deg, c1.ok ? "taken" : "refused");
        CHECK(c1.ok && !c1.againstModel && c1.deg > 10.0 && c1.limitDeg == 40.0);
        m.Add(p1); m.Fit();
        const AltAzPoint p2 = off.Observe(35, 250, 2.0 / 60.0, g);
        const auto c2 = m.CheckPlausible(p2);
        std::printf("  second point: %.2f deg from the model's prediction\n", c2.deg);
        CHECK(c2.ok && c2.againstModel && c2.deg < 1.0);
        AltAzPoint wrong = p2; wrong.tAz = M::Wrap360(wrong.tAz + 25.0);   // another object, 25 deg along
        const auto c3 = m.CheckPlausible(wrong);
        CHECK(!c3.ok && c3.againstModel && c3.limitDeg == 10.0);
        AltAzPoint far; far.mAlt = 40; far.mAz = 100; far.tAlt = 40; far.tAz = 160;   // 46 deg: no
        CHECK(!M().CheckPlausible(far).ok);
    }

    // 2026-12-23: the lock's rates at the GoTo target's true position while
    // the hand control keeps its arrival offset from the target.
    {
        LockTargetRef r;
        r.Arrive(9.93, 13.54, 57.0, 180.0, 44.0, 196.0);   // the hand control 13 deg low, 16 deg east
        CHECK(r.valid);
        // An hour on: the target has moved; the tube tracked it (same offset).
        CHECK(r.StillOnTarget(53.0 - 13.0, 226.0 + 16.0, 53.0, 226.0));
        // Nudged and LOCATE'd by half a degree: still on it.
        CHECK(r.StillOnTarget(53.0 - 13.0 + 0.5, 226.0 + 16.0 - 0.4, 53.0, 226.0));
        // Slewed by hand to something 10 deg away: not used.
        CHECK(!r.StillOnTarget(53.0 - 13.0 + 10.0, 226.0 + 16.0, 53.0, 226.0));
        // Across north (az wraps 359 -> 1): the offset is the same.
        LockTargetRef w; w.Arrive(0, 0, 30.0, 359.0, 30.0, 4.0);
        CHECK(w.valid && w.StillOnTarget(30.0, 6.0, 30.0, 1.0));
        // 46 deg off at the arrival: no reference.
        LockTargetRef f; f.Arrive(0, 0, 30.0, 100.0, 30.0 + 46.0, 100.0);
        CHECK(!f.valid && !f.StillOnTarget(76.0, 100.0, 30.0, 100.0));
        LockTargetRef n; n.Arrive(0, 0, 30.0, 100.0, NAN, 100.0);
        CHECK(!n.valid);
    }

    std::printf("altaz_pointing_model: %s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
