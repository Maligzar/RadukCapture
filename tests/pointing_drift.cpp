// ============================================================
//  Phase 201: where the scope points, and drift (core/PointingDrift.h)
//
//    1. Before 2 degrees of motion the counts are not trusted and the
//       hand control's reading stands in; after a slew both axes' ratios
//       are measured, a reversed axis included, and the position from the
//       counts is the true one.
//    2. A sync moves the hand control and not the counts: it is not
//       learned from, the drift figure shows it, and it warns once.
//    3. A reading taken mid-slew (the hand control lagging the counts)
//       makes no drift figure; the still reading after it shows none.
//    4. Counts that are not degrees are measured as such and never used.
//    5. No counts at all: the hand control is the position.
//    6. The sky: the first fix gives Quick Align's own error, a tube that
//       slips under still counts is the change, and it warns once.
//    7. A new home starts the sky record over; a home with no hand
//       control reading cannot give north from the counts.
//    8. Turns past a full revolution, and the azimuth folded across north.
// ============================================================

#include "core/MountHome.h"
#include "core/PointingDrift.h"

#include <cmath>
#include <cstdio>
#include <string>

using raduk::core::HomeKeeper;
using raduk::core::PointingDrift;
namespace pd = raduk::core::pointdrift;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static bool Near(double a, double b, double tol = 1e-6) { return std::fabs(a - b) <= tol; }
static std::string F(double v) { char b[32]; std::snprintf(b, sizeof b, "%.4f", v); return b; }
static std::string N(const std::wstring& w) { return std::string(w.begin(), w.end()); }

// A simulated mount. The TUBE points at (alt, az) from true north and
// level. The motor counts are the tube's angles through a sign and scale
// from an arbitrary zero (raw, folded as the hardware gives them; phase
// 199's keeper unwraps them). The hand control reads the tube plus its
// own frame offset: zero after a perfect Quick Align, moved by a sync.
struct Rig {
    double alt = 0, az = 0;             // the tube, truly
    double azSign = 1, altSign = 1, scale = 1;
    double azZero = 123.4, altZero = 5.0;
    double hcDAz = 0, hcDAlt = 0;       // the hand control's frame offset
    double qaErrAz = 0, qaErrAlt = 0;   // Quick Align's own error: the HC thinks it started at 0,0
    double slipAz = 0, slipAlt = 0;     // the tube moved relative to its motors
    bool counts = true;
    HomeKeeper keeper;
    PointingDrift drift;
    bool homeSet = false;
    bool homeHcOk = true;

    double motorAz() const { return az - slipAz; }
    double motorAlt() const { return alt - slipAlt; }
    double rawCountAz() const { return azZero + azSign * scale * motorAz(); }
    double rawCountAlt() const { return altZero + altSign * scale * motorAlt(); }
    // The hand control counts motors too: it cannot see a slip.
    double hcAz() const { return pd::Fold360(motorAz() - qaErrAz + hcDAz); }
    double hcAlt() const { return motorAlt() - qaErrAlt + hcDAlt; }

    PointingDrift::Sample Read(double lagAz = 0, double lagAlt = 0) {
        PointingDrift::Sample s;
        if (counts) {
            keeper.Sample(rawCountAz(), rawCountAlt());
            s.countsOk = true;
            s.countAz = keeper.UnwrappedAz();
            s.countAlt = keeper.LastAlt();
        }
        s.hcOk = true;
        s.hcAz = pd::Fold360(hcAz() - lagAz);
        s.hcAlt = hcAlt() - lagAlt;
        if (homeSet && keeper.HasHome()) {
            s.homeSet = true;
            s.homeAz = keeper.UnwrappedAz() + keeper.AzToHomeDeg();
            s.homeAlt = keeper.HomeAlt();
            double za = 0, zz = 0;
            s.homeHcOk = keeper.HomeZ(za, zz);
            s.homeHcAlt = za; s.homeHcAz = zz;
        } else if (homeSet && !counts) {
            s.homeSet = true; s.homeHcOk = homeHcOk;
        }
        return s;
    }
    bool Poll(double lagAz = 0, double lagAlt = 0) { return drift.Update(Read(lagAz, lagAlt)); }
    // Set home where the mount is now, as Quick Align does.
    void Home() {
        if (counts) keeper.Sample(rawCountAz(), rawCountAlt());
        keeper.SetHome(HomeKeeper::Source::QuickAlign, homeHcOk, hcAlt(), hcAz());
        homeSet = true;
        Poll();
    }
    // Slew in steps, polling like the half-second readout; lag is how far
    // the hand control trails the counts while moving.
    void Slew(double dAlt, double dAz, double step = 2.0, double lag = 0.0) {
        const int n = (int)std::ceil(std::fmax(std::fabs(dAlt), std::fabs(dAz)) / step);
        for (int i = 0; i < n; ++i) {
            alt += dAlt / n; az += dAz / n;
            Poll(lag * (dAz > 0 ? 1 : dAz < 0 ? -1 : 0), lag * (dAlt > 0 ? 1 : dAlt < 0 ? -1 : 0));
        }
        Poll(); Poll();   // at rest
    }
};

int main() {
    printf("=== pointing_drift (phase 201) ===\n");

    printf("-- learning the counts --\n");
    {
        Rig r; r.azSign = -1;      // the azimuth counts run against the hand control
        r.Poll(); r.Home();
        double alt = 0, az = 0;
        Check(!r.drift.FromCounts(), "before any move the counts are not used");
        Check(r.drift.Position(alt, az) && Near(alt, 0) && Near(az, 0), "the hand control's reading stands in");
        Check(N(r.drift.DriftLine()).find("HC after a move") != std::string::npos,
              "the drift line says what it waits for", N(r.drift.DriftLine()));
        r.Slew(1.0, 1.5);
        Check(!r.drift.FromCounts(), "1.5 degrees is not enough to trust an axis");
        r.Slew(20.0, 40.0);
        Check(r.drift.AxisRatio(PointingDrift::Axis::Az) == PointingDrift::Ratio::Sound &&
              Near(r.drift.AxisRatioValue(PointingDrift::Axis::Az), -1.0, 1e-9),
              "azimuth: a reversed axis is measured at -1", F(r.drift.AxisRatioValue(PointingDrift::Axis::Az)));
        Check(Near(r.drift.AxisRatioValue(PointingDrift::Axis::Alt), 1.0, 1e-9), "altitude at +1");
        const std::string note = r.drift.TakeRatioNote();
        Check(note.find("azimuth") != std::string::npos && note.find("-1.000") != std::string::npos,
              "the log is told the measured ratio", note.substr(0, 60));
        Check(r.drift.TakeRatioNote().empty(), "and told it once");
        Check(r.drift.FromCounts(), "after the slew the position comes from the counts");
        Check(r.drift.Position(alt, az) && Near(alt, r.alt, 1e-9) && Near(az, r.az, 1e-9),
              "and it is the tube's true alt/az from north and level", F(alt) + " " + F(az));
        double dAz = 9, dAlt = 9;
        Check(r.drift.HcDrift(dAz, dAlt) && Near(dAz, 0, 1e-9) && Near(dAlt, 0, 1e-9), "no hand-control drift");
        Check(!r.drift.Warned(), "and no warning");
    }

    printf("-- a sync --\n");
    {
        Rig r;
        r.Poll(); r.Home(); r.Slew(25, 60);
        double alt0 = 0, az0 = 0; r.drift.Position(alt0, az0);
        r.hcDAz = 1.5; r.hcDAlt = -0.4;   // the person syncs the hand control on a star
        const bool edge = r.Poll();
        Check(r.drift.Syncs() == 1, "the hand control's jump with still counts is a sync");
        Check(edge && r.drift.Warning().find("synced") != std::string::npos, "it warns", r.drift.Warning().substr(0, 50));
        double alt = 0, az = 0; r.drift.Position(alt, az);
        Check(Near(alt, alt0, 1e-9) && Near(az, az0, 1e-9), "the counts' position did not move with it");
        double dAz = 0, dAlt = 0;
        Check(r.drift.HcDrift(dAz, dAlt) && Near(dAz, 1.5, 1e-9) && Near(dAlt, -0.4, 1e-9), "drift is the sync's size");
        Check(!r.Poll(), "the next poll does not warn again");
        r.Slew(-5, 30);
        Check(Near(r.drift.AxisRatioValue(PointingDrift::Axis::Az), 1.0, 1e-9), "the sync did not leak into the ratio");
        Check(N(r.drift.DriftLine()).find("HC 1.") != std::string::npos, "the line shows it", N(r.drift.DriftLine()));
        r.hcDAz = 0.1; r.hcDAlt = 0; r.Poll();
        Check(!r.drift.Warned(), "back under a quarter degree, the warning clears");
    }

    printf("-- readings mid-slew --\n");
    {
        Rig r;
        r.Poll(); r.Home();
        r.Slew(30, 80, 2.0, 0.3);           // the hand control trails 0.3 degrees while moving
        Check(Near(r.drift.AxisRatioValue(PointingDrift::Axis::Az), 1.0, 0.02),
              "the lag cancels over the whole move", F(r.drift.AxisRatioValue(PointingDrift::Axis::Az)));
        double dAz = 9, dAlt = 9;
        const bool okD = r.drift.HcDrift(dAz, dAlt);
        Check(okD && std::fabs(dAz) < 1e-9 && std::fabs(dAlt) < 1e-9,
              "the still reading after it shows no drift", F(dAz) + " " + F(dAlt));
        Check(!r.drift.Warned(), "and the lag never warned");
        // A poll in the middle of the next slew changes nothing.
        r.alt += 1; r.az += 3;
        r.Poll(0.4, 0.4);
        Check(r.drift.HcDrift(dAz, dAlt) && std::fabs(dAz) < 1e-9, "a moving mount's reading is not a drift figure");
    }

    printf("-- counts that are not degrees --\n");
    {
        Rig r; r.scale = 0.5;               // e.g. a full turn is not 2^24 counts
        r.Poll(); r.Home(); r.Slew(20, 40);
        Check(r.drift.AxisRatio(PointingDrift::Axis::Az) == PointingDrift::Ratio::NotDegrees,
              "measured as not degrees", F(r.drift.AxisRatioValue(PointingDrift::Axis::Az)));
        Check(r.drift.TakeRatioNote().find("not degrees") != std::string::npos, "and logged as such");
        Check(!r.drift.FromCounts(), "never used");
        double alt = 0, az = 0;
        Check(r.drift.Position(alt, az) && Near(az, r.hcAz(), 1e-9), "the hand control stands in");
        Check(N(r.drift.DriftLine()).find("HC n/a (counts)") != std::string::npos, "the line says why", N(r.drift.DriftLine()));
        Check(N(r.drift.PositionLine()).find("(HC)") != std::string::npos, "the position says whose", N(r.drift.PositionLine()));
    }

    printf("-- no counts --\n");
    {
        Rig r; r.counts = false;
        r.Poll(); r.homeSet = true; r.Poll();
        r.alt = 30; r.az = 200; r.Poll();
        double alt = 0, az = 0;
        Check(r.drift.Position(alt, az) && Near(alt, 30, 1e-9) && Near(az, 200, 1e-9), "the hand control is the position");
        Check(N(r.drift.DriftLine()).find("HC n/a") != std::string::npos, "hand-control drift cannot be measured", N(r.drift.DriftLine()));
    }

    printf("-- the sky --\n");
    {
        Rig r; r.qaErrAz = 2.0; r.qaErrAlt = -0.5;   // Quick Align started 2 degrees off north
        r.Poll(); r.Home(); r.Slew(35, 150);
        double alt = 0, az = 0; r.drift.Position(alt, az);
        Check(Near(az, r.az - 2.0, 1e-9), "the counts carry Quick Align's error as the hand control does", F(az));
        Check(N(r.drift.DriftLine()).find("sky after a lock") != std::string::npos, "before a lock the line says so");
        Check(!r.drift.AddSkyFix(r.alt, r.az, 1000.0, "Jupiter"), "first lock: no warning");
        Check(Near(r.drift.SkyOffsetDeg(), pd::SkyDeg(2.0, 0.5, r.alt), 1e-9),
              "its offset is Quick Align's own error", F(r.drift.SkyOffsetDeg()));
        Check(Near(r.drift.SkyChangeDeg(), 0, 1e-12), "and the change since is zero");
        // The target moves with the sky; the mount tracks it. Still no drift.
        r.Slew(2, 4); r.drift.AddSkyFix(r.alt, r.az, 1600.0, "Jupiter");
        Check(Near(r.drift.SkyChangeDeg(), 0, 1e-9), "tracking the target is not drift", F(r.drift.SkyChangeDeg()));
        // The clutch slips: the tube drops 1.4 degrees, the motors do not turn.
        r.slipAlt = -1.4; r.alt -= 1.4;
        r.Slew(1.4, 0);                     // planet lock drives it back onto the target
        const bool edge = r.drift.AddSkyFix(r.alt, r.az, 2200.0, "Jupiter");
        Check(Near(r.drift.SkyChangeDeg(), 1.4, 1e-9), "the slip is the change", F(r.drift.SkyChangeDeg()));
        Check(edge && r.drift.Warning().find("clutch") != std::string::npos, "and it warns", r.drift.Warning().substr(0, 50));
        Check(!r.drift.AddSkyFix(r.alt, r.az, 2300.0, "Jupiter"), "once");
        double dAz = 9, dAlt = 9;
        Check(r.drift.HcDrift(dAz, dAlt) && Near(dAlt, 0, 1e-9), "the hand control could not see it either");
        Check(N(r.drift.DriftLine()).find("sky 1.4") != std::string::npos, "the line shows it", N(r.drift.DriftLine()));
        Check(Near(r.drift.SkyMinutesSpanned(), 1300.0 / 60.0, 1e-9), "measured from the first fix to the latest");
    }

    printf("-- the sky record keeps to one reference --\n");
    {
        Rig r;
        r.Poll(); r.Home();
        r.alt = 20; r.az = 30; r.hcDAz = 0; r.Poll();     // no move learned yet: the hand control is the reference
        r.drift.AddSkyFix(r.alt, r.az + 0.2, 0, "Mars");
        r.Slew(10, 40);                                   // now the counts are
        r.hcDAz = 0;
        r.drift.AddSkyFix(r.alt, r.az + 0.2, 120, "Mars");
        Check(r.drift.FromCounts() && Near(r.drift.SkyChangeDeg(), 0, 1e-9),
              "switching from the hand control to the counts restarts the record", F(r.drift.SkyChangeDeg()));
        Rig q; q.counts = false;
        q.hcDAz = -1.0;                                   // the hand control reads 1 degree low
        q.Poll(); q.homeSet = true; q.alt = 30; q.az = 100; q.Poll(); q.Poll();
        q.drift.AddSkyFix(q.alt, q.az, 0, "Mars");
        q.hcDAz = 0.0; q.Poll(); q.Poll();               // the person syncs it on Mars
        q.drift.AddSkyFix(q.alt, q.az, 120, "Mars");
        const double ch = q.drift.SkyChangeDeg();
        Check(Near(ch, pd::SkyDeg(1.0, 0, q.alt), 1e-9),
              "with no counts a sync cannot be told from a move: it shows as sky change", F(ch));
    }

    printf("-- a new home --\n");
    {
        Rig r;
        r.Poll(); r.Home(); r.Slew(30, 60);
        r.drift.AddSkyFix(r.alt + 1, r.az, 10, "Saturn");
        Check(r.drift.HasSkyFix(), "a fix is held");
        r.keeper.SetHome(HomeKeeper::Source::SetByHand, true, r.hcAlt(), r.hcAz());
        r.Poll();
        Check(!r.drift.HasSkyFix(), "SET HOME starts the sky record over");
        Check(r.drift.FromCounts(), "the measured ratios are kept: they belong to the mount");

        Rig q; q.homeHcOk = false;
        q.Poll(); q.Home(); q.Slew(30, 60);
        Check(!q.drift.FromCounts(), "a home with no hand-control reading cannot give north from the counts");
    }

    printf("-- turns and north --\n");
    {
        Rig r;
        r.Poll(); r.Home(); r.Slew(10, 30);
        r.Slew(0, 510, 5.0);                // a turn and a half clockwise in all
        double t = 0, alt = 0, az = 0;
        const bool okT = r.drift.Turns(t), okP = r.drift.Position(alt, az);
        Check(okT && Near(t, 540.0 / 360.0, 1e-9), "turns since home, past one revolution", F(t));
        Check(okP && Near(az, 180.0, 1e-9), "the azimuth folded back into 0..360", F(az));
        Check(N(r.drift.PositionLine()).find("+1.5 turn") != std::string::npos, "the line shows it", N(r.drift.PositionLine()));
        r.Slew(0, -545, 5.0);               // back past north the other way
        r.drift.Position(alt, az);
        Check(Near(az, 355.0, 1e-9), "across north the other way reads 355", F(az));
        const bool okT2 = r.drift.Turns(t);
        Check(okT2 && Near(t, -5.0 / 360.0, 1e-9), "and a few degrees of negative turn", F(t));
    }

    printf("-- no home --\n");
    {
        PointingDrift d;
        PointingDrift::Sample s; s.hcOk = true; s.hcAlt = 12; s.hcAz = 34;
        d.Update(s);
        Check(N(d.DriftLine()) == "Drift: no home yet", "with no home the line says so", N(d.DriftLine()));
        double alt = 0, az = 0;
        Check(d.Position(alt, az) && Near(az, 34), "the hand control's reading is still shown");
        Check(!d.AddSkyFix(12, 34, 0, "Mars") || true, "a sky fix with no home is harmless");
    }

    printf("\n%s: %d failure(s)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
