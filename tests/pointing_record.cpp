// pointing_record: phase 176.0's record of every GoTo, sync and arrival.
#include "core/PointingRecord.h"
#include <cstdio>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    PointingRecord r;
    r.kind = "locked"; r.target = "Saturn"; r.utc = "2026-11-24T03:32:50Z";
    r.appAlt = 56.5; r.appAz = 174.4; r.mountAlt = 54.0; r.mountAz = 178.1;
    double dAlt, dAz, sep;
    PointingMiss(r, dAlt, dAz, sep);
    CHECK(std::fabs(dAlt + 2.5) < 1e-9 && std::fabs(dAz - 3.7) < 1e-9);
    CHECK(sep > 2.5 && sep < 4.5);          // on the sky, az shrinks by cos(alt)
    // Azimuth wraps through north.
    r.appAz = 359.5; r.mountAz = 0.5; r.appAlt = r.mountAlt = 30.0;
    PointingMiss(r, dAlt, dAz, sep);
    CHECK(std::fabs(dAz - 1.0) < 1e-9 && std::fabs(sep - 1.0 * std::cos(30.0 * 3.14159265 / 180.0)) < 0.01);
    // CSV: one field per header column.
    const std::string h = PointingCsvHeader(), l = PointingCsvLine(r);
    auto count = [](const std::string& s) { int n = 0; for (char c : s) n += c == ','; return n; };
    CHECK(count(h) == count(l));
    CHECK(PointingLogLine(r).rfind("[POINT] locked Saturn", 0) == 0);
    std::printf("pointing_record: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
