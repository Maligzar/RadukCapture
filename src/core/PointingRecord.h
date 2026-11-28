#pragma once
// ============================================================
// PointingRecord.h -- phase 176.0: what every GoTo, sync and arrival saw
// ============================================================
//
// The owner, 2026-11-28: after an ALIGN, slewing away for a couple of hours
// and back misses by several degrees. The plan's account of why is
// inferred; this is the record that measures it. One row per event in
// data/pointing_log.csv and one line in the log:
//   goto     a GoTo is sent (the mount's position before it)
//   arrive   the hand control says the slew is complete
//   sync     ALIGN / SYNC on a target
//   locked   PLANET LOCK has the target centred: the mount's readout
//            against where the target really is, the true pointing error
// with the UTC, the app's LST and site, the target in J2000 and of date,
// where the app computes it in alt/az, and what the mount reports.
//
// Pure: the caller fills the record.
// ============================================================

#include <cmath>
#include <cstdio>
#include <string>

namespace raduk::core {

struct PointingRecord {
    std::string kind, target, utc;          // utc: ISO 8601
    double lstHours = NAN, latDeg = NAN, lonDeg = NAN;
    double raJ2000H = NAN, decJ2000 = NAN;  // the target, catalogue
    double raDateH = NAN, decDate = NAN;    // the target, equinox of date
    double appAlt = NAN, appAz = NAN;       // where the app computes it now
    double mountRaH = NAN, mountDec = NAN;  // what the mount reports
    double mountAlt = NAN, mountAz = NAN;
};

// Alt/az difference, mount minus app, in degrees; azimuth wrapped.
inline void PointingMiss(const PointingRecord& r, double& dAlt, double& dAz, double& sepDeg) {
    dAlt = r.mountAlt - r.appAlt;
    dAz = r.mountAz - r.appAz;
    while (dAz > 180.0) dAz -= 360.0;
    while (dAz < -180.0) dAz += 360.0;
    const double D2R = 3.14159265358979323846 / 180.0;
    const double a1 = r.appAlt * D2R, a2 = r.mountAlt * D2R, dz = dAz * D2R;
    const double c = std::sin(a1) * std::sin(a2) + std::cos(a1) * std::cos(a2) * std::cos(dz);
    sepDeg = std::acos(c > 1.0 ? 1.0 : (c < -1.0 ? -1.0 : c)) / D2R;
}

inline std::string PointingCsvHeader() {
    return "kind,target,utc,lst_h,lat_deg,lon_deg,ra_j2000_h,dec_j2000,ra_date_h,dec_date,"
           "app_alt,app_az,mount_ra_h,mount_dec,mount_alt,mount_az,miss_alt_deg,miss_az_deg,miss_deg\n";
}

inline std::string PointingCsvLine(const PointingRecord& r) {
    double dAlt, dAz, sep;
    PointingMiss(r, dAlt, dAz, sep);
    char b[640];
    std::snprintf(b, sizeof(b),
                  "%s,%s,%s,%.5f,%.5f,%.5f,%.6f,%.5f,%.6f,%.5f,%.4f,%.4f,%.6f,%.5f,%.4f,%.4f,%.4f,%.4f,%.4f\n",
                  r.kind.c_str(), r.target.c_str(), r.utc.c_str(), r.lstHours, r.latDeg, r.lonDeg,
                  r.raJ2000H, r.decJ2000, r.raDateH, r.decDate, r.appAlt, r.appAz,
                  r.mountRaH, r.mountDec, r.mountAlt, r.mountAz, dAlt, dAz, sep);
    return b;
}

inline std::string PointingLogLine(const PointingRecord& r) {
    double dAlt, dAz, sep;
    PointingMiss(r, dAlt, dAz, sep);
    char b[400];
    std::snprintf(b, sizeof(b),
                  "[POINT] %s %s at %s: app alt %.2f az %.2f, mount alt %.2f az %.2f, "
                  "off %+.2f alt %+.2f az (%.2f deg); target J2000 %.4fh %+.3f, of date %.4fh %+.3f; LST %.4fh\n",
                  r.kind.c_str(), r.target.c_str(), r.utc.c_str(), r.appAlt, r.appAz, r.mountAlt, r.mountAz,
                  dAlt, dAz, sep, r.raJ2000H, r.decJ2000, r.raDateH, r.decDate, r.lstHours);
    return b;
}

} // namespace raduk::core
