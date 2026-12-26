// ============================================================
//  Phase 204.3: the aircraft a recording caught (src/core/AircraftRun.h)
//
//    1. Only an aircraft within 2 deg of where the scope points is kept;
//       each keeps its closest approach, when, and about which frame.
//    2. Its time inside the field, first and last moment and frame.
//    3. The observation record's line: closest first, in words.
//    4. telemetry.db: run_tag aircraft when one came near, and
//       golden_candidate only when one crossed the field.
// ============================================================

#include "core/AircraftRun.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-64s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// 2026-12-26 04:12:30 UTC
static const double T0 = 1798258350.0;

static AircraftSighting Look(const std::string& hex, double sep, double dtAt, double dtNow, bool in) {
    AircraftSighting s;
    s.hex = hex; s.label = hex == "a1b2c3" ? "AAL1234" : ""; s.type = hex == "a1b2c3" ? "B738" : "";
    s.heightFt = 31000.0; s.rangeKm = 12.4;
    s.sepDeg = sep; s.atUnix = T0 + dtAt; s.nowUnix = T0 + dtNow; s.inField = in;
    return s;
}

int main() {
    printf("Aircraft in a run (phase 204.3)\n");

    printf("\n1. What is kept\n");
    AircraftRunTally t;
    t.Note(Look("a1b2c3", 2.5, 0, 0, false), 0, 100.0);
    Check(!t.Any(), "2.5 deg away: not kept");
    t.Note(Look("a1b2c3", 1.6, 1.0, 1.0, false), 100, 100.0);
    t.Note(Look("a1b2c3", 0.40, 2.4, 2.0, false), 200, 100.0);
    t.Note(Look("a1b2c3", 0.90, 3.0, 3.0, false), 300, 100.0);
    auto e = t.Entries();
    Check(e.size() == 1 && std::fabs(e[0].minSepDeg - 0.40) < 1e-9, "its closest approach is kept",
          e.empty() ? "none" : std::to_string(e[0].minSepDeg));
    Check(!e.empty() && e[0].atFrame == 240, "0.4 s after a look at frame 200, at 100 fps: about frame 240",
          e.empty() ? "" : std::to_string(e[0].atFrame));
    Check(!t.Crossed(), "near, not crossed");
    t.Note(Look("ffffff", NAN, 0, 0, false), 0, 100.0);
    t.Note(Look("", 0.1, 0, 0, true), 0, 100.0);
    Check(t.Entries().size() == 1, "no distance or no name: not kept");

    printf("\n2. Inside the field\n");
    t.Note(Look("a1b2c3", 0.05, 5.2, 5.0, true), 500, 100.0);
    t.Note(Look("a1b2c3", 0.08, 6.1, 6.0, true), 600, 100.0);
    t.Note(Look("a1b2c3", 0.12, 7.0, 7.0, true), 700, 100.0);
    e = t.Entries();
    Check(t.Crossed() && e[0].crossed, "it crossed the field");
    Check(e[0].inFirstFrame == 520 && e[0].inLastFrame == 700, "in the field from about frame 520 to 700",
          std::to_string(e[0].inFirstFrame) + " to " + std::to_string(e[0].inLastFrame));
    Check(std::fabs(e[0].minSepDeg - 0.05) < 1e-9 && e[0].atFrame == 520, "the closest moves to 0.05 deg at frame 520");

    printf("\n3. The record's line\n");
    t.Note(Look("0abcde", 1.20, 4.0, 4.0, false), 400, 100.0);
    e = t.Entries();
    Check(e.size() == 2 && e[0].hex == "a1b2c3" && e[1].hex == "0abcde", "closest first");
    const std::string want = "AAL1234 B738 0.05 deg at 04:12:35Z, about frame 520, in the field 1.8 s "
                             "(about frames 520 to 700), 31,000 ft, 12 km; 0abcde 1.20 deg at 04:12:34Z, "
                             "about frame 400, 31,000 ft, 12 km";
    Check(t.Text() == want, "in words", t.Text());
    AircraftRunTally nofps;
    nofps.Note(Look("a1b2c3", 0.5, 0, 0, false), 0, 0.0);
    Check(nofps.Text().find("frame") == std::string::npos, "no rate yet: no frame number");
    t.Begin();
    Check(!t.Any() && t.Text().empty(), "a new run starts empty");

    printf("\n4. telemetry.db\n");
    Check(AircraftRunTags("run.ser", t, 1).empty(), "nothing near: no rows");
    AircraftRunTally n;
    n.Note(Look("0abcde", 1.2, 0, 0, false), 0, 50.0);
    auto rows = AircraftRunTags("2026-12-26-0412_5-Jupiter.ser", n, 1798258400000LL);
    Check(rows.size() == 1, "near only: one row, run_tag aircraft");
    if (rows.size() == 1) {
        const std::string sql = telemetry::InsertSql(rows[0]);
        Check(sql.find("INSERT OR REPLACE INTO run_tag (run_file, tag, set_by, t_utc_ms, note, source)") == 0 &&
              sql.find("'aircraft'") != std::string::npos && sql.find("'app'") != std::string::npos,
              "the row's SQL", sql.substr(0, 90));
    }
    n.Note(Look("a1b2c3", 0.03, 2, 2, true), 100, 50.0);
    rows = AircraftRunTags("2026-12-26-0412_5-Jupiter.ser", n, 1798258400000LL);
    Check(rows.size() == 2, "one crossed: aircraft and golden_candidate");
    if (rows.size() == 2) {
        const std::string sql = telemetry::InsertSql(rows[1]);
        Check(sql.find("'golden_candidate'") != std::string::npos &&
              sql.find("aircraft crossed the field: AAL1234 B738 0.03 deg") != std::string::npos,
              "golden_candidate says which aircraft", sql.substr(sql.find("aircraft crossed"), 60));
    }
    Check(AircraftRunTags("", n, 1).empty(), "no file name: no rows");

    printf("\n%s\n", g_fail ? "FAILED" : "All aircraft run checks passed");
    return g_fail ? 1 : 0;
}
