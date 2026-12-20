#pragma once
// ============================================================
// LaunchFeed.h -- phase 213.0: the next rocket launches, and which way
//
// The owner, 2026-12-20, of the Sky Map: "It should have airplanes for
// when planes fly overhead and satellites and rockets and a car for the
// Tesla". Rocket bodies already orbit on the map (phase 130, CelesTrak's
// visual group); this is the other kind of rocket: a launch.
//
// The source is The Space Devs' Launch Library 2, the open launch
// schedule most launch trackers read. No key: 15 requests an hour per
// address, and the map asks once every 30 minutes, so 2. One reply of
// the next ten launches is some tens of KB. Through the offline rule
// like every other fetch (core/NetPolicy.h, via SatDesk::HttpGet).
//
// What the map does with it: the next launch's name, pad and a live
// countdown on the wall map's card, and, for a pad close enough that a
// launch can be seen from here (Vandenberg is about 650 km west-north-west
// of Anthem; its launches are often seen across Arizona), a marker on
// the horizon at the pad's bearing that counts down and turns to LIFTOFF
// for the first quarter hour. Cape Canaveral is about 3,000 km east: on
// the card, never on the horizon.
//
// The JSON is walked with net/FlightFeed.h's structural reads, so a
// nested object's "name" is never mistaken for the launch's own.
//
// Pure: no Windows, no clock of its own. tests/sky_scene.cpp gates it.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "FlightFeed.h"   // flight_detail: MemberValue, ForEachObject, SkipString

namespace raduk::net {

struct Launch {
    std::string name;        // "Falcon 9 Block 5 | Starlink Group 11-12"
    std::string rocket;      // "Falcon 9"
    std::string mission;     // "Starlink Group 11-12"
    std::string provider;    // "SpaceX"
    std::string padName;     // "Space Launch Complex 4E"
    std::string location;    // "Vandenberg SFB, CA, USA"
    std::string status;      // "Go", "TBD", "TBC", "Hold", "In Flight", "Success", "Failure"
    double padLat = NAN, padLon = NAN;
    double netUnix = 0.0;    // when it is due (NET: no earlier than)

    bool HasPad() const { return std::isfinite(padLat) && std::isfinite(padLon); }
    // The rocket's short name, or the launch's when the feed gave none.
    std::string Short() const { return !mission.empty() ? mission : name; }
};

struct LaunchReply {
    bool ok = false;
    std::string why;
    std::vector<Launch> launches;
};

constexpr double kLaunchRefreshSec = 30.0 * 60.0;   // 2 requests an hour of the 15 allowed
constexpr int    kLaunchAsk        = 10;
// A pad nearer than this is put on the horizon: a launch from it can be
// seen from the site. Vandenberg to Anthem is about 650 km.
constexpr double kLaunchVisibleKm  = 1200.0;
// LIFTOFF is shown this long after the due time, then the launch drops off.
constexpr double kLaunchFlightSec  = 15.0 * 60.0;
// The horizon shows a near launch this far ahead.
constexpr double kLaunchHorizonAheadSec = 48.0 * 3600.0;

inline std::string LaunchPath() {
    char b[96];
    std::snprintf(b, sizeof(b), "/2.3.0/launches/upcoming/?limit=%d&mode=normal", kLaunchAsk);
    return b;
}

namespace launch_detail {

// A JSON string at j[p] == '"', with its escapes decoded (\uXXXX to
// UTF-8). Empty when it is not a string.
inline std::string ReadString(const std::string& j, size_t p) {
    std::string out;
    if (p >= j.size() || j[p] != '"') return out;
    for (size_t i = p + 1; i < j.size(); ++i) {
        const char c = j[i];
        if (c == '"') return out;
        if (c != '\\') { out.push_back(c); continue; }
        if (++i >= j.size()) break;
        const char e = j[i];
        switch (e) {
        case 'n': out.push_back(' '); break;
        case 't': out.push_back(' '); break;
        case 'r': break;
        case 'b': case 'f': break;
        case 'u': {
            if (i + 4 >= j.size()) return out;
            unsigned v = (unsigned)std::strtoul(j.substr(i + 1, 4).c_str(), nullptr, 16);
            i += 4;
            if (v >= 0xD800 && v <= 0xDFFF) { out.push_back('?'); break; }   // a surrogate half
            if (v < 0x80) out.push_back((char)v);
            else if (v < 0x800) { out.push_back((char)(0xC0 | (v >> 6))); out.push_back((char)(0x80 | (v & 0x3F))); }
            else { out.push_back((char)(0xE0 | (v >> 12))); out.push_back((char)(0x80 | ((v >> 6) & 0x3F)));
                   out.push_back((char)(0x80 | (v & 0x3F))); }
            break;
        }
        default: out.push_back(e);   // \" \\ \/
        }
        if (out.size() > 200) return out;
    }
    return out;
}

inline std::string StringMember(const std::string& j, size_t obj, const char* key) {
    const size_t v = flight_detail::MemberValue(j, obj, key);
    return v == std::string::npos ? std::string() : ReadString(j, v);
}

inline bool NumberMember(const std::string& j, size_t obj, const char* key, double& out) {
    const size_t v = flight_detail::MemberValue(j, obj, key);
    if (v == std::string::npos || v >= j.size()) return false;
    const char* s = j.c_str() + v;
    // Launch Library has sent coordinates both as numbers and as strings.
    if (*s == '"') ++s;
    char* end = nullptr;
    const double d = std::strtod(s, &end);
    if (end == s || !std::isfinite(d)) return false;
    out = d;
    return true;
}

// The object that is the value of key in obj; npos when it is not one.
inline size_t ObjectMember(const std::string& j, size_t obj, const char* key) {
    const size_t v = flight_detail::MemberValue(j, obj, key);
    return (v != std::string::npos && v < j.size() && j[v] == '{') ? v : std::string::npos;
}

inline long long DaysFromCivil(long long y, unsigned m, unsigned d) {
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}

} // namespace launch_detail

// "2026-12-18T17:12:00Z" (or with fractional seconds) to Unix seconds;
// false for anything else. Launch Library's times are UTC with a Z.
inline bool ParseIsoUtc(const std::string& s, double& unix) {
    int Y, M, D, h, m;
    double sec;
    if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%lf", &Y, &M, &D, &h, &m, &sec) != 6) return false;
    if (M < 1 || M > 12 || D < 1 || D > 31 || h < 0 || h > 23 || m < 0 || m > 59 || sec < 0 || sec >= 61) return false;
    if (s.find('Z') == std::string::npos && s.find("+00:00") == std::string::npos) return false;
    unix = (double)launch_detail::DaysFromCivil(Y, (unsigned)M, (unsigned)D) * 86400.0 + h * 3600.0 + m * 60.0 + sec;
    return true;
}

inline LaunchReply ParseLaunches(const std::string& body) {
    using namespace flight_detail;
    using namespace launch_detail;
    LaunchReply r;
    const size_t top = FirstNonWs(body);
    if (top >= body.size() || body[top] != '{') { r.why = "not a JSON object"; return r; }
    const size_t arr = MemberValue(body, top, "results");
    if (arr == std::string::npos || arr >= body.size() || body[arr] != '[') {
        // A throttled request is answered {"detail": "Request was throttled..."}.
        const std::string d = StringMember(body, top, "detail");
        r.why = d.empty() ? "no launch list" : d.substr(0, 120);
        return r;
    }
    const bool fine = ForEachObject(body, arr, [&](size_t a, size_t) {
        if (r.launches.size() >= 50) return;
        Launch L;
        L.name = StringMember(body, a, "name");
        double t = 0;
        if (L.name.empty() || !ParseIsoUtc(StringMember(body, a, "net"), t)) return;
        L.netUnix = t;
        const size_t st = ObjectMember(body, a, "status");
        if (st != std::string::npos) L.status = StringMember(body, st, "abbrev");
        const size_t rk = ObjectMember(body, a, "rocket");
        if (rk != std::string::npos) {
            const size_t cf = ObjectMember(body, rk, "configuration");
            if (cf != std::string::npos) L.rocket = StringMember(body, cf, "name");
        }
        const size_t mi = ObjectMember(body, a, "mission");
        if (mi != std::string::npos) L.mission = StringMember(body, mi, "name");
        const size_t lsp = ObjectMember(body, a, "launch_service_provider");
        if (lsp != std::string::npos) L.provider = StringMember(body, lsp, "name");
        const size_t pad = ObjectMember(body, a, "pad");
        if (pad != std::string::npos) {
            L.padName = StringMember(body, pad, "name");
            double la, lo;
            if (NumberMember(body, pad, "latitude", la) && NumberMember(body, pad, "longitude", lo)
                && la >= -90 && la <= 90 && lo >= -180 && lo <= 180 && !(la == 0 && lo == 0)) {
                L.padLat = la; L.padLon = lo;
            }
            const size_t loc = ObjectMember(body, pad, "location");
            if (loc != std::string::npos) L.location = StringMember(body, loc, "name");
        }
        r.launches.push_back(std::move(L));
    });
    if (!fine) { r.launches.clear(); r.why = "the launch list is cut short or malformed"; return r; }
    std::sort(r.launches.begin(), r.launches.end(),
              [](const Launch& x, const Launch& y) { return x.netUnix < y.netUnix; });
    r.ok = true;
    return r;
}

// ── Where it is from here ────────────────────────────────────

struct PadView {
    double distKm = 0.0;
    double bearingDeg = 0.0;   // initial great-circle bearing from the site, east of north
};

inline PadView PadFromSite(double siteLat, double siteLon, double padLat, double padLon) {
    constexpr double k = 3.14159265358979323846 / 180.0;
    const double p1 = siteLat * k, p2 = padLat * k, dl = (padLon - siteLon) * k;
    PadView v;
    v.distKm = FlightDistanceKm(siteLat, siteLon, padLat, padLon);
    const double y = std::sin(dl) * std::cos(p2);
    const double x = std::cos(p1) * std::sin(p2) - std::sin(p1) * std::cos(p2) * std::cos(dl);
    double b = std::atan2(y, x) / k;
    if (b < 0) b += 360.0;
    v.bearingDeg = b;
    return v;
}

// The sixteen points of the compass: "WNW".
inline const char* CompassPoint(double azDeg) {
    static const char* k[16] = { "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                 "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW" };
    double a = std::fmod(azDeg, 360.0);
    if (a < 0) a += 360.0;
    return k[(int)std::floor(a / 22.5 + 0.5) % 16];
}

// "T-2d 04:13:05", "T-04:13:05", "T+00:03:12".
inline std::string CountdownText(double netUnix, double nowUnix) {
    double d = netUnix - nowUnix;
    const char sign = d >= 0 ? '-' : '+';
    long s = (long)std::floor(std::fabs(d) + (d >= 0 ? 0.999 : 0.0));   // T-0 only when it is due
    const long days = s / 86400; s %= 86400;
    char b[48];
    if (days > 0) std::snprintf(b, sizeof(b), "T%c%ldd %02ld:%02ld:%02ld", sign, days, s / 3600, (s / 60) % 60, s % 60);
    else          std::snprintf(b, sizeof(b), "T%c%02ld:%02ld:%02ld", sign, s / 3600, (s / 60) % 60, s % 60);
    return b;
}

inline bool LaunchDone(const Launch& L) {
    return L.status == "Success" || L.status == "Failure" || L.status == "Partial Failure";
}

// The launch for the card: the first not yet done, still to come or
// at most kLaunchFlightSec gone. Null when there is none.
inline const Launch* NextLaunch(const std::vector<Launch>& v, double nowUnix) {
    for (const auto& L : v) {
        if (LaunchDone(L) && L.netUnix < nowUnix) continue;
        if (L.netUnix < nowUnix - kLaunchFlightSec) continue;
        return &L;
    }
    return nullptr;
}

// Is it a launch to put on the horizon: near enough to see, within the
// next two days or in its first quarter hour.
inline bool OnHorizon(const Launch& L, double nowUnix, double siteLat, double siteLon) {
    if (!L.HasPad()) return false;
    if (LaunchDone(L) && L.netUnix < nowUnix) return false;
    const double dt = L.netUnix - nowUnix;
    if (dt > kLaunchHorizonAheadSec || dt < -kLaunchFlightSec) return false;
    return PadFromSite(siteLat, siteLon, L.padLat, L.padLon).distKm <= kLaunchVisibleKm;
}

// One line for the card on whether it can be seen from here.
inline std::string SeenFromHere(const Launch& L, double siteLat, double siteLon) {
    if (!L.HasPad()) return "Pad position not given";
    const PadView v = PadFromSite(siteLat, siteLon, L.padLat, L.padLon);
    char b[160];
    if (v.distKm <= kLaunchVisibleKm)
        std::snprintf(b, sizeof(b), "%.0f km %s: watch low in the %s after liftoff",
                      v.distKm, CompassPoint(v.bearingDeg), CompassPoint(v.bearingDeg));
    else
        std::snprintf(b, sizeof(b), "%.0f km %s: too far to see from here",
                      v.distKm, CompassPoint(v.bearingDeg));
    return b;
}

} // namespace raduk::net
