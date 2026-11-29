#pragma once
// Phase 176.3: the hand control's clock and site, checked against the app's.
//
// A NexStar GoTo is computed by the hand control from ITS clock and ITS
// site. Phase 64 stopped pushing either to a mount that is already aligned
// (doing so can upset the alignment), so on an aligned mount nothing ever
// looked at them. A clock a few minutes out, or a site a fraction of a
// degree off, is absorbed locally by a sync and then grows into a GoTo
// miss as the sky turns. This reads both at connect and says so when they
// differ by enough to matter. It never fixes anything silently.
//
// Pure: no I/O, no Windows. tests/hand_control_check.cpp.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace raduk::core {

// Days from 1970-01-01 for a proleptic Gregorian date (H. Hinnant's
// days_from_civil).
inline long long DaysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153u * (unsigned)(m + (m > 2 ? -3 : 9)) + 2u) / 5u + (unsigned)d - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return (long long)era * 146097LL + (long long)doe - 719468LL;
}

// The NexStar 'h' reply: hour, minute, second, month, day, year-2000, the
// STANDARD UTC offset as a signed byte, and a DST flag (the hand control
// adds the hour itself; see SetDateTime). Returns false on a misframed
// reply. utcOut is seconds since 1970-01-01 UTC.
inline bool DecodeNexStarClock(const unsigned char r[8], long long& utcOut) {
    const int hh = r[0], mi = r[1], ss = r[2], mo = r[3], dd = r[4];
    const int yy = 2000 + r[5];
    const int off = (int)(signed char)r[6];
    const int dst = r[7] ? 1 : 0;
    if (hh > 23 || mi > 59 || ss > 59 || mo < 1 || mo > 12 || dd < 1 || dd > 31
        || off < -12 || off > 14)
        return false;
    const long long local = DaysFromCivil(yy, mo, dd) * 86400LL
                          + hh * 3600LL + mi * 60LL + ss;
    utcOut = local - (long long)(off + dst) * 3600LL;
    return true;
}

struct HandControlCheck {
    // Inputs. Leave a "have" flag false for anything that was not read.
    bool      haveClock = false;
    long long mountUtc  = 0;      // seconds since 1970, from the hand control
    long long appUtc    = 0;      // seconds since 1970, from the PC
    bool      haveSite  = false;
    double    mountLat = 0, mountLon = 0;   // +N, +E
    bool      appSiteSet = false;
    double    appLat = 0, appLon = 0;

    // Thresholds (the 176 plan).
    double maxClockSec = 120.0;
    double maxSiteDeg  = 0.1;

    // Outputs.
    double clockDiffSec = 0;      // mount minus app
    bool   clockBad = false, dateBad = false;
    double latDiffDeg = 0, lonDiffDeg = 0;
    bool   siteBad = false;

    bool AnyBad() const { return clockBad || dateBad || siteBad; }

    void Evaluate() {
        clockBad = dateBad = siteBad = false;
        if (haveClock) {
            clockDiffSec = (double)(mountUtc - appUtc);
            // Twelve hours or more is not a slow clock; it is the wrong date
            // or a wrong AM/PM/time zone, and it is reported as such.
            if (std::fabs(clockDiffSec) >= 12.0 * 3600.0) dateBad = true;
            else if (std::fabs(clockDiffSec) > maxClockSec) clockBad = true;
        }
        if (haveSite && appSiteSet) {
            latDiffDeg = mountLat - appLat;
            double dl = mountLon - appLon;
            while (dl > 180.0) dl -= 360.0;
            while (dl < -180.0) dl += 360.0;
            lonDiffDeg = dl;
            siteBad = std::fabs(latDiffDeg) > maxSiteDeg
                   || std::fabs(lonDiffDeg) > maxSiteDeg;
        }
    }

    // One log line, always (the record); figures only, never the site
    // itself, so a pasted log carries no coordinates.
    std::string LogLine() const {
        char b[256];
        char c[80] = "clock not read", s[96] = "site not compared";
        if (haveClock) std::snprintf(c, sizeof c, "clock %+.0f s vs PC", clockDiffSec);
        if (haveSite && appSiteSet)
            std::snprintf(s, sizeof s, "site lat %+.3f deg, lon %+.3f deg vs rig.ini",
                          latDiffDeg, lonDiffDeg);
        std::snprintf(b, sizeof b, "[POINT] hand control: %s; %s%s\n", c, s,
                      AnyBad() ? " - DIFFERS" : "");
        return b;
    }

    // The owner-facing warning, empty when nothing is wrong.
    std::string Warning() const {
        if (!AnyBad()) return {};
        std::string w = "Hand control ";
        char b[128];
        bool first = true;
        auto add = [&](const char* t) { if (!first) w += ", "; w += t; first = false; };
        if (dateBad) {
            std::snprintf(b, sizeof b, "date/time is %.1f h off the PC", clockDiffSec / 3600.0);
            add(b);
        } else if (clockBad) {
            std::snprintf(b, sizeof b, "clock is %+.0f min off the PC", clockDiffSec / 60.0);
            add(b);
        }
        if (siteBad) {
            std::snprintf(b, sizeof b, "site is %.2f deg lat / %.2f deg lon off rig.ini",
                          std::fabs(latDiffDeg), std::fabs(lonDiffDeg));
            add(b);
        }
        w += ". GoTos will drift off as the sky turns. Correct it on the hand control, "
             "then re-align.";
        return w;
    }
};

} // namespace raduk::core
