// ============================================================
//  The focal length, set once per train (FocalLengthCalibration.h)
//
//    1. Which runs count for a train: the key must match; a record from
//       before the key was written counts only for a plain train (no
//       reducer, Barlow or ADC) when nothing has been set yet.
//    2. The night a run belongs to, and three runs spread through the
//       newest night.
//    3. The guard: Dec 12's 2,086 +/- 60 mm does not rule out 2,032, so
//       nominal is kept; a figure well away from nominal is set; runs
//       that disagree widen the uncertainty; nothing measured sets nothing.
//    4. A record's train and focal length survive a write and a read.
//    5. The folder scan finds a record with its SER and skips the rest.
//    6. Jupiter's diameter on Dec 12 matches JPL Horizons (40.547").
// ============================================================

#include "core/FocalLengthCalibration.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace raduk::core;
using namespace raduk::core::focalcal;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static std::string F(double v, int d = 1) { char b[48]; snprintf(b, sizeof(b), "%.*f", d, v); return b; }

static const char* kKey = "Celestron 8SE | Celestron T-adapter | ZWO ASI678MC 2.00 um | x1.00 | no ADC";

static ObservationRecord Jup(int64_t start, const std::string& train = kKey) {
    ObservationRecord r;
    r.target = "Jupiter";
    r.frameType = "Light";
    r.startUnix = start;
    r.endUnix = start + 120;
    r.bin = 1;
    r.pixelUm = 2.0;
    r.camera = "ZWO ASI678MC";
    r.ended = "complete";
    r.train = train;
    r.siteLonDeg = -112.0;
    return r;
}
static Measured M(double mm, double s, int64_t ticks = 0) {
    Measured m; m.ok = true; m.mm = mm; m.sigmaMm = s; m.midTicks = ticks; return m;
}
// 2026-12-12 10:36:36 UTC in SER ticks (100 ns since 0001-01-01).
static int64_t Ticks(double unix) { return (int64_t)((unix / 86400.0 + 2440587.5 - 1721425.5) * 864e9); }

int main() {
    printf("focal_length_calibration\n");
    TrainNow t; t.key = kKey; t.camera = "ZWO ASI678MC"; t.pixelUm = 2.0; t.plain = true;

    // 1. Which runs count.
    const int64_t dec12_0819 = 1797063519;   // 2026-12-12 08:18:39 UTC
    Check(RunFits(Jup(dec12_0819), t), "a Jupiter run with this train counts");
    Check(!RunFits(Jup(dec12_0819, "Celestron 8SE | x2.00 Barlow"), t), "another train's run does not");
    { auto r = Jup(dec12_0819); r.ended = "recording"; Check(!RunFits(r, t), "an unfinished run does not"); }
    { auto r = Jup(dec12_0819); r.bin = 2; Check(!RunFits(r, t), "a binned run does not"); }
    { auto r = Jup(dec12_0819); r.target = "Saturn"; Check(!RunFits(r, t), "a Saturn run does not"); }
    { auto r = Jup(dec12_0819); r.frameType = "Dark"; Check(!RunFits(r, t), "a dark does not"); }
    {
        auto r = Jup(dec12_0819, "");   // written before 2026-12-14
        r.ended = "";
        Check(RunFits(r, t), "an older record counts for a plain train");
        TrainNow b = t; b.plain = false;
        Check(!RunFits(r, b), "but not once a Barlow or ADC is in the train");
        TrainNow s = t; s.anySetBefore = true;
        Check(!RunFits(r, s), "nor once a focal length has been set for any train");
        TrainNow c = t; c.camera = "ZWO ASI462MC"; c.pixelUm = 2.9;
        Check(!RunFits(r, c), "nor for another camera");
    }

    // 2. Nights, and the runs picked.
    {
        // Phoenix, -112 deg: 08:18 UTC is 01:20 local, still the night of the 11th.
        const auto a = Jup(dec12_0819), b = Jup(dec12_0819 + 3 * 3600);
        Check(NightOf(a) == NightOf(b), "runs four hours apart in one night share it");
        Check(NightOf(Jup(dec12_0819 - 86400)) == NightOf(a) - 1, "the night before is one less");
        std::vector<Run> rs;
        for (int i = 0; i < 7; ++i) rs.push_back({"n12_" + std::to_string(i) + ".ser", Jup(dec12_0819 + i * 1200)});
        rs.push_back({"n11.ser", Jup(dec12_0819 - 86400)});
        rs.push_back({"n10.ser", Jup(dec12_0819 - 2 * 86400)});
        const auto p = PickRuns(rs);
        Check(p.size() == 3, "three runs are picked", std::to_string(p.size()));
        Check(p.size() == 3 && p[0].serPath == "n12_0.ser" && p[1].serPath == "n12_3.ser" && p[2].serPath == "n12_6.ser",
              "from the newest night: its first, middle and last",
              p.size() == 3 ? p[0].serPath + " " + p[1].serPath + " " + p[2].serPath : "");
        std::vector<Run> two = {{"x.ser", Jup(dec12_0819)}, {"y.ser", Jup(dec12_0819 + 600)}};
        Check(PickRuns(two).size() == 2, "a night with two runs gives both");
        Check(PickRuns({}).empty(), "no runs, none picked");
    }

    // 3. The guard.
    {
        const int64_t mid = Ticks(1797071796);   // 2026-12-12 10:36:36 UTC
        const Decision d = Decide({M(2113, 89), M(2045, 65, mid), M(2110, 62)}, 2032);
        Check(d.measured && !d.adopted, "Dec 12's three runs do not rule out 2,032 mm: nominal kept",
              F(d.mm, 0) + " +/- " + F(d.sigmaMm, 0));
        Check(std::fabs(d.mm - 2086) < 8 && d.sigmaMm >= 62 - 1e-9, "their mean is ~2,086 mm, no tighter than the best run",
              F(d.mm, 0) + " +/- " + F(d.sigmaMm, 0));
        Check(d.from == "3 Jupiter SERs from 2026-12-12", "it says where the figure came from", d.from);
        Check(d.why.find("nominal is kept") != std::string::npos, "and why nominal was kept", d.why);

        const Decision a = Decide({M(2210, 40, mid), M(2190, 45, mid)}, 2032);
        Check(a.adopted && std::fabs(a.mm - 2201) < 3, "a figure 4 sigma from nominal is set", F(a.mm, 0));
        Check(a.why.find("is set for this train") != std::string::npos, "and says so", a.why);

        const Decision w = Decide({M(2000, 20, mid), M(2200, 20, mid)}, 2032);
        Check(w.sigmaMm > 60, "runs that disagree widen the uncertainty", F(w.sigmaMm, 0));
        Check(!w.adopted, "so a disagreeing pair does not move it off nominal");

        Measured bad; bad.why = "planet whole in too few frames";
        const Decision n = Decide({bad}, 2032);
        Check(!n.measured && !n.adopted && n.why.find("too few frames") != std::string::npos,
              "nothing measured: nothing set, and why", n.why);
        Check(!Decide({}, 2032).measured, "no runs at all: nothing set");
    }

    // 4. A record's train and focal length, written and read.
    {
        auto r = Jup(dec12_0819);
        r.file = "x.ser";
        r.focalLengthMm = 2032.0;
        r.focalSource = "nominal";
        ObservationRecord back;
        std::string why;
        const bool ok = ParseObservation(SerializeObservation(r), back, &why);
        Check(ok && back.train == kKey && std::fabs(back.focalLengthMm - 2032.0) < 0.05 && back.focalSource == "nominal",
              "train, focal length and its source survive a write and a read", why);
    }

    // 5. The folder scan.
    {
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / "raduk_focalcal_test";
        fs::remove_all(dir);
        fs::create_directories(dir / "Jupiter");
        auto put = [&](const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; };
        auto rec = [](ObservationRecord r, const std::string& f) { r.file = f; return SerializeObservation(r); };
        put(dir / "Jupiter" / "a_observation.txt", rec(Jup(dec12_0819), "a.ser"));
        put(dir / "Jupiter" / "a.ser", "x");
        put(dir / "Jupiter" / "b_observation.txt", rec(Jup(dec12_0819 + 600), "b.ser"));   // no SER beside it
        put(dir / "Jupiter" / "c_observation.txt", rec(Jup(dec12_0819, "other train"), "c.ser"));
        put(dir / "Jupiter" / "c.ser", "x");
        put(dir / "notes.txt", "hello");
        const auto found = FindRuns(dir.string(), t);
        Check(found.size() == 1 && fs::path(found[0].serPath).filename() == "a.ser",
              "the scan finds the one run with this train and its SER", std::to_string(found.size()));
        Check(FindRuns((dir / "missing").string(), t).empty() && FindRuns("", t).empty(), "a missing folder finds nothing");
        if (!found.empty()) {
            const Measured m = MeasureRun(found[0], 2.0);
            Check(!m.ok && !m.why.empty(), "a SER that cannot be read is not measured, with a reason", m.why);
        }
        fs::remove_all(dir);
    }

    // 6. Jupiter on Dec 12, against JPL Horizons (equatorial 40.54718" at 10:00 UTC).
    {
        const double jd = 2440587.5 + 1797069600.0 / 86400.0;   // 2026-12-12 10:00 UTC
        const auto s = raduk::sky::PlanetApparentSizeAt("Jupiter", jd);
        Check(s.valid && std::fabs(s.discArcsec - 40.547) < 0.03, "Jupiter's diameter on Dec 12 matches Horizons",
              F(s.discArcsec, 3) + "\"");
    }

    printf(g_fail ? "%d FAILED\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
