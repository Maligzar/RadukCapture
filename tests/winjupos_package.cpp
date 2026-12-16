// winjupos_package: phase 192.0. WinJUPOS and PVOL names from a run's
// midpoint, rounding and its carries, cleaned fields, the sidecar.
#include "core/WinJuposPackage.h"
#include <cstdio>
#include <string>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
#define EQ(a, b) do { const std::string _a = (a), _b = (b); if (_a != _b) { std::printf("FAIL %s:%d\n  got  %s\n  want %s\n", __FILE__, __LINE__, _a.c_str(), _b.c_str()); ++fails; } } while (0)

static double Jd(int y, int mo, int d, int h, int mi, double s) {
    if (mo <= 2) { y -= 1; mo += 12; }
    const int A = y / 100, B = 2 - A + A / 4;
    return std::floor(365.25 * (y + 4716)) + std::floor(30.6001 * (mo + 1)) + d + B - 1524.5 +
           (h + mi / 60.0 + s / 3600.0) / 24.0;
}

int main() {
    // Round trip of the calendar.
    {
        const UtParts u = UtFromJd(Jd(2026, 12, 5, 4, 12, 21.0));
        CHECK(u.y == 2026 && u.mo == 12 && u.d == 5 && u.h == 4 && u.mi == 12 && std::fabs(u.s - 21.0) < 0.01);
    }
    // The tenth of a minute: 04:12:21 is 12.35 min and rounds to 12.4; 17.9 s rounds to 18 s, 12.3.
    EQ(WinJuposName(Jd(2026, 12, 5, 4, 12, 21.0), "Obs", "RGB", "ser"), "2026-12-05-0412_4-Obs-RGB.ser");
    EQ(WinJuposName(Jd(2026, 12, 5, 4, 12, 17.9), "Obs", "RGB", "ser"), "2026-12-05-0412_3-Obs-RGB.ser");
    EQ(WinJuposName(Jd(2026, 12, 5, 4, 12, 0.0), "", "", "png"), "2026-12-05-0412_0.png");
    // Carries: 23:59:58 rounds to the next day; New Year's Eve to the next year.
    EQ(WinJuposName(Jd(2026, 12, 5, 23, 59, 58.0), "Obs", "", "ser"), "2026-12-06-0000_0-Obs.ser");
    EQ(WinJuposName(Jd(2026, 12, 31, 23, 59, 57.5), "Obs", "", "ser"), "2027-01-01-0000_0-Obs.ser");
    EQ(WinJuposName(Jd(2026, 12, 5, 4, 59, 57.0), "Obs", "", "ser"), "2026-12-05-0500_0-Obs.ser");
    // Separators in the fields cannot break the parse.
    EQ(WinJuposName(Jd(2026, 12, 5, 4, 12, 0.0), "J. Smith-Jones", "IR_685 nm", "ser"),
       "2026-12-05-0412_0-J.SmithJones-IR685nm.ser");
    // PVOL.
    EQ(PvolName("Jupiter", Jd(2026, 12, 5, 4, 12, 21.4), "RGB", "Obs", "", "png"), "j2026-12-05_04-12-21_RGB_Obs.png");
    EQ(PvolName("Saturn", Jd(2026, 12, 5, 4, 12, 59.6), "", "", "C14", "png"), "s2026-12-05_04-13-00_L_Anon_C14.png");
    // The sidecar.
    {
        WinJuposRun r;
        r.planet = "Jupiter"; r.filter = "RGB"; r.telescope = "C8 SE"; r.camera = "ZWO"; r.observer = "Obs";
        r.firstJd = Jd(2026, 12, 5, 4, 10, 0.0);
        r.lastJd = Jd(2026, 12, 5, 4, 13, 0.0);
        r.haveMeridians = true; r.cmI = 12.34; r.cmII = 210.0; r.cmIII = 99.9;
        r.allowedSec = 120;
        const std::string s = WinJuposSidecar(r);
        std::printf("%s", s.c_str());
        CHECK(s.find("MidUT=2026-12-05T04:11:30.0Z") != std::string::npos);
        CHECK(s.find("SpanSec=180.0") != std::string::npos);
        CHECK(s.find("CM_I=12.3") != std::string::npos);
        CHECK(s.find("NeedsDerotation=yes") != std::string::npos);
        CHECK(s.find("WinJUPOSName=2026-12-05-0411_5-Obs-RGB.ser") != std::string::npos);
    }
    // ── 192.1: the setting ──
    CHECK(ParseNameConvention("WinJUPOS") == NameConvention::WinJupos);
    CHECK(ParseNameConvention(" winjupos ") == NameConvention::WinJupos);
    CHECK(ParseNameConvention("PVOL") == NameConvention::Pvol);
    CHECK(ParseNameConvention("off") == NameConvention::Off);
    CHECK(ParseNameConvention("") == NameConvention::Off);
    CHECK(ParseNameConvention("WinJupos2") == NameConvention::Off);   // unknown: off, never a guess
    EQ(NameConventionText(NameConvention::WinJupos), "WinJUPOS");
    EQ(NameConventionText(NameConvention::Pvol), "PVOL");
    EQ(NameConventionText(NameConvention::Off), "off");
    // PVOL's letter only where it is sourced.
    CHECK(PvolObjectLetterSourced("Jupiter") == 'j');
    CHECK(PvolObjectLetterSourced("jupiter") == 'j');
    CHECK(PvolObjectLetterSourced("Saturn") == 0);
    CHECK(PvolObjectLetterSourced("Mars") == 0);
    CHECK(PvolObjectLetterSourced("") == 0);
    // Paths beside the run.
    EQ(WinJuposSidecarFor("D:\\c\\Jupiter_0001.ser"), "D:\\c\\Jupiter_0001_winjupos.txt");
    EQ(WinJuposSidecarFor("D:\\c.d\\noext"), "D:\\c.d\\noext_winjupos.txt");
    EQ(CaptureExtension("D:\\c\\Jupiter_0001.SER"), "ser");
    EQ(CaptureExtension("/x/run.fits"), "fits");
    EQ(CaptureExtension("D:\\c.d\\noext"), "");
    // The name a run's close picks.
    {
        WinJuposRun r;
        r.planet = "Jupiter"; r.filter = "IR685"; r.observer = "RW";
        r.firstJd = Jd(2026, 12, 15, 4, 10, 0.0);
        r.lastJd  = Jd(2026, 12, 15, 4, 12, 0.0);   // midpoint 04:11:00
        std::string why;
        EQ(PackagedName(NameConvention::WinJupos, r, "Jupiter", "ser", &why), "2026-12-15-0411_0-RW-Jupiter.ser");
        EQ(PackagedName(NameConvention::Pvol, r, "Jupiter", "ser", &why), "j2026-12-15_04-11-00_IR685_RW.ser");
        EQ(PackagedName(NameConvention::Off, r, "Jupiter", "ser", &why), "");
        CHECK(!why.empty());
        r.planet = "Saturn"; why.clear();
        EQ(PackagedName(NameConvention::Pvol, r, "Saturn", "ser", &why), "");   // no sourced letter
        CHECK(why.find("Jupiter only") != std::string::npos);
        EQ(PackagedName(NameConvention::WinJupos, r, "Saturn", "fits", &why), "2026-12-15-0411_0-RW-Saturn.fits");
        WinJuposRun none;   // no midpoint
        EQ(PackagedName(NameConvention::WinJupos, none, "x", "ser", &why), "");
        EQ(PackagedName(NameConvention::WinJupos, r, "x", "", &why), "");   // no extension
    }
    // The sidecar says what the close did.
    {
        WinJuposRun r;
        r.planet = "Jupiter"; r.filter = "RGB"; r.observer = "RW"; r.info = "Jupiter";
        r.firstJd = Jd(2026, 12, 15, 4, 10, 0.0);
        r.lastJd  = Jd(2026, 12, 15, 4, 12, 0.0);
        r.convention = "WinJUPOS";
        r.packagedName = "2026-12-15-0411_0-RW-Jupiter.ser";
        r.fileName = r.packagedName;
        std::string s = WinJuposSidecar(r);
        CHECK(s.find("WinJUPOSName=2026-12-15-0411_0-RW-Jupiter.ser") != std::string::npos);   // info, not filter
        CHECK(s.find("Convention=WinJUPOS\n") != std::string::npos);
        CHECK(s.find("Renamed=yes\n") != std::string::npos);
        r.fileName = "Jupiter_20261215_041000.ser";   // PackageRename=0, or the rename failed
        s = WinJuposSidecar(r);
        CHECK(s.find("FileName=Jupiter_20261215_041000.ser\n") != std::string::npos);
        CHECK(s.find("Renamed=no\n") != std::string::npos);
        r.packagedName.clear(); r.fileName = "Saturn_x.ser"; r.convention = "PVOL";
        s = WinJuposSidecar(r);
        CHECK(s.find("PackagedName=\n") != std::string::npos && s.find("Renamed=no\n") != std::string::npos);
        WinJuposRun old;   // 192.0's sidecar is unchanged when no convention is named
        old.firstJd = old.lastJd = Jd(2026, 12, 15, 4, 10, 0.0);
        CHECK(WinJuposSidecar(old).find("Convention=") == std::string::npos);
    }

    if (fails) { std::printf("winjupos_package: %d failure(s)\n", fails); return 1; }
    std::printf("winjupos_package: all passed\n");
    return 0;
}
