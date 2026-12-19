#pragma once
// ============================================================
// FlightFeed.h -- phase 204.0: aircraft near the site, straight from the source
//
// The owner, 2026-12-19: "I want a phase to bring in FAA flight data so
// when a plane flies overhead we see it and know that it is a flight",
// then: "I want it fed from a direct source never from Elminster", and
// "If it's unavailable that's OK. Just have an indicator on the main
// view screen for flight data and color green if active and red if down".
//
// What the data actually is. Not FAA data: what Leoben shows comes from
// api.adsb.lol, a community ADS-B aggregator (the aircraft's own position
// broadcasts, collected by volunteer receivers). RadukCapture asks the
// same kind of source itself, from the capture PC, and never Leoben:
//
//   - adsb.fi's open data API (the default): no key, 1 request a second,
//     no daily cap, personal and non-commercial use, and it asks to be
//     credited by name. Not adsb.lol itself: adsb.lol now meters keyless
//     clients at 500 requests a day, which a 5 s poll uses up in 42
//     minutes. Through the offline rule (core/NetPolicy.h): Offline=1
//     asks nothing of the internet and the indicator shows red.
//   - or a local ADS-B receiver (readsb, dump1090-fa, tar1090) on the
//     home network, if one is ever added: its aircraft.json, the same
//     format, and no internet at all.
//
// One source at a time, by rig.ini FlightSource; no fallback. When it is
// down the app carries on and the indicator says so.
//
// Both speak the ADS-B Exchange v2 format ("ac"/"aircraft" with hex,
// flight, lat, lon, alt_baro, alt_geom, gs, track, baro_rate, seen_pos).
//
// Times. Each position is placed on THIS PC's clock: seen_pos is how old
// the fix was at the feed's own "now", so position time here = when the
// reply arrived - seen_pos, whatever the feed's clock says.
//
// Pure: no Windows, no clock of its own. tests/flight_feed.cpp gates it.
// FlightClient.h does the fetching.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "LeobenWeather.h"   // JsonNumber, JsonString (shared JSON reads; nothing of Leoben is used)

namespace raduk::net {

// ── One aircraft ─────────────────────────────────────────────

struct Aircraft {
    std::string hex;           // ICAO 24-bit address ("a1b2c3"); "~" first = not ICAO
    std::string callsign;      // trimmed, may be empty ("AAL1234")
    std::string type;          // ICAO type code, may be empty ("B738")
    std::string reg;           // registration, may be empty ("N123AA")
    double latDeg = 0, lonDeg = 0;
    bool   onGround    = false;
    double altBaroFt   = NAN;  // pressure altitude (29.92 inHg datum)
    double altGeomFt   = NAN;  // GNSS height above the WGS84 ellipsoid
    double gsKts       = NAN;  // ground speed
    double trackDeg    = NAN;  // true track over the ground
    double vertRateFpm = NAN;  // climb (+) or descent (-)
    double posUnix     = 0;    // when the position was true, on this PC's clock

    // Geometric height when the feed has it; pressure altitude otherwise
    // (some receivers send only alt_baro). The two differ by the day's
    // pressure, a few hundred feet: enough to matter at 204.1's
    // closest-approach accuracy, not to whether a plane is in the sky.
    bool   HasAlt()  const { return std::isfinite(altGeomFt) || std::isfinite(altBaroFt); }
    double BestAltFt() const { return std::isfinite(altGeomFt) ? altGeomFt : altBaroFt; }
    bool   AltIsGeometric() const { return std::isfinite(altGeomFt); }
    // What to call it on screen: the flight, else the registration, else the hex.
    std::string Label() const { return !callsign.empty() ? callsign : !reg.empty() ? reg : hex; }
};

enum class FlightSource { Off, Internet, Receiver };

inline const char* FlightSourceText(FlightSource s) {
    switch (s) {
    case FlightSource::Off:      return "off";
    case FlightSource::Internet: return "adsb.fi";   // their terms: credit them by name
    case FlightSource::Receiver: return "the ADS-B receiver";
    }
    return "?";
}

// One reply, parsed.
struct FlightReply {
    bool   ok = false;               // parsed, and usable
    std::string why;                 // when not ok: one short reason
    std::vector<Aircraft> aircraft;  // airborne and on the ground, fresh positions only
    int    dropped = 0;              // entries refused: no position, too old, out of range
};

// Limits. A position older than this is not where the aircraft is: at
// 250 m/s a minute is 15 km. ADS-B Exchange's own lastPosition is kept
// for fixes older than 60 s, which says the same.
constexpr double kFlightMaxPosAgeSec = 60.0;
// More than this is not a 35 km circle.
constexpr size_t kFlightMaxAircraft = 2000;
// How far 204.x dead-reckons a position before calling it unknown.
constexpr double kFlightMaxExtrapolateSec = 30.0;

// ── Minimal structural JSON ──────────────────────────────────
//
// LeobenWeather.h's key scan finds the first "key": anywhere, which is
// wrong here: an aircraft's nested lastPosition has its own "lat", and
// /anthem/data holds hundreds of camera and road objects. These walk the
// structure: strings with their escapes, and depth.

namespace flight_detail {

inline bool IsWs(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

// From an opening '"', the index just past its closing quote; npos if unterminated.
inline size_t SkipString(const std::string& j, size_t p) {
    for (size_t i = p + 1; i < j.size(); ++i) {
        if (j[i] == '\\') { ++i; continue; }
        if (j[i] == '"') return i + 1;
    }
    return std::string::npos;
}

// From an opening '{' or '[', the index just past its match; npos if unbalanced.
inline size_t SkipContainer(const std::string& j, size_t p) {
    int depth = 0;
    for (size_t i = p; i < j.size(); ++i) {
        const char c = j[i];
        if (c == '"') {
            const size_t e = SkipString(j, i);
            if (e == std::string::npos) return std::string::npos;
            i = e - 1;
        } else if (c == '{' || c == '[') {
            if (++depth > 64) return std::string::npos;   // not a feed
        } else if (c == '}' || c == ']') {
            if (--depth == 0) return i + 1;
        }
    }
    return std::string::npos;
}

// The value of a key of THIS object only (j[objStart] == '{'), not of
// anything nested in it. Returns the value's first index, or npos.
inline size_t MemberValue(const std::string& j, size_t objStart, const char* key) {
    if (objStart >= j.size() || j[objStart] != '{') return std::string::npos;
    const size_t end = SkipContainer(j, objStart);
    if (end == std::string::npos) return std::string::npos;
    size_t i = objStart + 1;
    while (i < end) {
        while (i < end && (IsWs(j[i]) || j[i] == ',')) ++i;
        if (i >= end || j[i] != '"') return std::string::npos;
        const size_t ke = SkipString(j, i);
        if (ke == std::string::npos || ke > end) return std::string::npos;
        const bool match = j.compare(i + 1, ke - i - 2, key) == 0 &&
                           std::char_traits<char>::length(key) == ke - i - 2;
        size_t p = ke;
        while (p < end && IsWs(j[p])) ++p;
        if (p >= end || j[p] != ':') return std::string::npos;
        ++p;
        while (p < end && IsWs(j[p])) ++p;
        if (p >= end) return std::string::npos;
        if (match) return p;
        // Skip the value.
        if (j[p] == '"') p = SkipString(j, p);
        else if (j[p] == '{' || j[p] == '[') p = SkipContainer(j, p);
        else { while (p < end && j[p] != ',' && j[p] != '}') ++p; }
        if (p == std::string::npos) return std::string::npos;
        i = p;
    }
    return std::string::npos;
}

// An object's text with every nested object and array blanked out, so
// LeobenWeather.h's flat key reads see only this object's own members.
inline std::string Flat(const std::string& j, size_t objStart, size_t objEnd) {
    std::string out;
    out.reserve(objEnd - objStart);
    int depth = 0;
    for (size_t i = objStart; i < objEnd; ++i) {
        const char c = j[i];
        if (c == '"') {
            size_t e = SkipString(j, i);
            if (e == std::string::npos || e > objEnd) e = objEnd;
            if (depth <= 1) out.append(j, i, e - i);
            i = e - 1;
            continue;
        }
        if (c == '{' || c == '[') {
            ++depth;
            if (depth == 1) out.push_back(c);
            else if (depth == 2) out += "null";   // keeps "key": followed by a value
            continue;
        }
        if (c == '}' || c == ']') {
            if (depth == 1) out.push_back(c);
            --depth;
            continue;
        }
        if (depth <= 1) out.push_back(c);
    }
    return out;
}

// Calls fn(objStart, objEnd) for each object element of the array at
// j[arrStart] == '['. Non-object elements are skipped. False if the
// array is malformed.
template <class Fn>
inline bool ForEachObject(const std::string& j, size_t arrStart, Fn fn) {
    if (arrStart >= j.size() || j[arrStart] != '[') return false;
    const size_t end = SkipContainer(j, arrStart);
    if (end == std::string::npos) return false;
    size_t i = arrStart + 1;
    while (i < end - 1) {
        while (i < end - 1 && (IsWs(j[i]) || j[i] == ',')) ++i;
        if (i >= end - 1) break;
        if (j[i] == '{') {
            const size_t e = SkipContainer(j, i);
            if (e == std::string::npos || e > end) return false;
            fn(i, e);
            i = e;
        } else if (j[i] == '[') {
            const size_t e = SkipContainer(j, i);
            if (e == std::string::npos) return false;
            i = e;
        } else if (j[i] == '"') {
            const size_t e = SkipString(j, i);
            if (e == std::string::npos) return false;
            i = e;
        } else {
            while (i < end - 1 && j[i] != ',') ++i;
        }
    }
    return true;
}

inline size_t FirstNonWs(const std::string& j) {
    size_t p = 0;
    while (p < j.size() && IsWs(j[p])) ++p;
    return p;
}

inline std::string Trim(std::string s) {
    while (!s.empty() && s.back() == ' ') s.pop_back();
    size_t a = 0;
    while (a < s.size() && s[a] == ' ') ++a;
    return s.substr(a);
}

inline std::string Lower(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

// A number, or the string "ground". Absent or null leaves both alone.
inline void ReadAlt(const std::string& flat, const char* key, double& ft, bool& ground) {
    std::string s;
    if (JsonString(flat, key, s)) { if (s == "ground") ground = true; return; }
    double v;
    if (JsonNumber(flat, key, v)) ft = v;
}

// Sanity: a position on Earth, an altitude an aircraft can have, a speed
// it can fly. Anything else is a corrupt entry, not an aircraft.
inline bool Plausible(Aircraft& a) {
    if (!(a.latDeg >= -90 && a.latDeg <= 90 && a.lonDeg >= -180 && a.lonDeg <= 180)) return false;
    if (a.latDeg == 0 && a.lonDeg == 0) return false;   // a default, not a fix
    auto clampOut = [](double& v, double lo, double hi) { if (std::isfinite(v) && (v < lo || v > hi)) v = NAN; };
    clampOut(a.altBaroFt, -2000, 70000);
    clampOut(a.altGeomFt, -2000, 70000);
    clampOut(a.gsKts, 0, 1500);
    clampOut(a.vertRateFpm, -30000, 30000);
    if (std::isfinite(a.trackDeg)) {
        if (a.trackDeg < 0 || a.trackDeg > 360) a.trackDeg = NAN;
        else if (a.trackDeg == 360) a.trackDeg = 0;
    }
    return true;
}

} // namespace flight_detail

// ── ADS-B Exchange v2 format: adsb.fi, or a local receiver ───
//
// {"now": <s or ms>, "ac" | "aircraft": [ {hex, flight, r, t, lat, lon,
//  alt_baro (ft or "ground"), alt_geom, gs, track, baro_rate,
//  geom_rate, seen_pos, lastPosition{...}}, ... ]}
// An entry with no lat/lon is skipped: its lastPosition is older than a
// minute by definition, and an old position is the wrong place.
inline FlightReply ParseAdsbV2(const std::string& body, double receivedUnix) {
    using namespace flight_detail;
    FlightReply r;
    const size_t top = FirstNonWs(body);
    if (top >= body.size() || body[top] != '{') { r.why = "not a JSON object"; return r; }
    size_t arr = MemberValue(body, top, "ac");
    if (arr == std::string::npos || body[arr] != '[') arr = MemberValue(body, top, "aircraft");
    if (arr == std::string::npos || arr >= body.size() || body[arr] != '[') {
        // adsb.lol and adsb.fi send "ac": null when nothing is near.
        r.why = "no aircraft list";
        const size_t ac = MemberValue(body, top, "ac");
        if (ac != std::string::npos && body.compare(ac, 4, "null") == 0) { r.ok = true; r.why.clear(); }
        return r;
    }
    // "now" is not needed: seen_pos is already relative to the feed's own now.
    const bool fine = ForEachObject(body, arr, [&](size_t a, size_t b) {
        if (r.aircraft.size() >= kFlightMaxAircraft) { ++r.dropped; return; }
        const std::string f = Flat(body, a, b);
        Aircraft x;
        if (!JsonNumber(f, "lat", x.latDeg) || !JsonNumber(f, "lon", x.lonDeg)) { ++r.dropped; return; }
        JsonString(f, "hex", x.hex);
        x.hex = Lower(Trim(x.hex));
        std::string s;
        if (JsonString(f, "flight", s)) x.callsign = Trim(s);
        JsonString(f, "t", x.type);
        JsonString(f, "r", x.reg);
        ReadAlt(f, "alt_baro", x.altBaroFt, x.onGround);
        ReadAlt(f, "alt_geom", x.altGeomFt, x.onGround);
        JsonNumber(f, "gs", x.gsKts);
        JsonNumber(f, "track", x.trackDeg);
        if (!JsonNumber(f, "geom_rate", x.vertRateFpm)) JsonNumber(f, "baro_rate", x.vertRateFpm);
        double age = 0;
        if (JsonNumber(f, "seen_pos", age) && (age < 0 || !std::isfinite(age))) age = 0;
        if (age > kFlightMaxPosAgeSec) { ++r.dropped; return; }
        x.posUnix = receivedUnix - age;
        if (x.hex.empty() || !Plausible(x)) { ++r.dropped; return; }
        r.aircraft.push_back(std::move(x));
    });
    if (!fine) { r.aircraft.clear(); r.why = "the aircraft list is cut short or malformed"; return r; }
    r.ok = true;
    return r;
}

// ── Where an aircraft is now ─────────────────────────────────
//
// Straight-line dead reckoning on the local tangent plane from the last
// position, ground speed, track and climb rate. Over 30 s an airliner
// turning at the standard 3 deg/s drifts about 1 km off this line, so
// past kFlightMaxExtrapolateSec it is not trusted. Under 2 s a position
// with no velocity is used as it is.
struct PredictedPosition {
    bool   ok = false;
    double latDeg = 0, lonDeg = 0, altFt = NAN;
    double extrapolatedSec = 0;
};

inline PredictedPosition PredictAircraft(const Aircraft& a, double tUnix) {
    PredictedPosition p;
    const double dt = tUnix - a.posUnix;
    p.extrapolatedSec = dt;
    if (dt > kFlightMaxExtrapolateSec || dt < -kFlightMaxExtrapolateSec) return p;
    p.altFt = a.BestAltFt();
    const bool moving = std::isfinite(a.gsKts) && std::isfinite(a.trackDeg);
    if (!moving) {
        if (std::fabs(dt) > 2.0 && !a.onGround) return p;
        p.ok = true; p.latDeg = a.latDeg; p.lonDeg = a.lonDeg;
        return p;
    }
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kEarthM = 6371008.8;
    const double v  = a.gsKts * 0.514444;           // m/s
    const double tr = a.trackDeg * kPi / 180.0;
    const double dN = v * std::cos(tr) * dt;
    const double dE = v * std::sin(tr) * dt;
    const double lat0 = a.latDeg * kPi / 180.0;
    p.latDeg = a.latDeg + (dN / kEarthM) * 180.0 / kPi;
    p.lonDeg = a.lonDeg + (dE / (kEarthM * std::max(1e-6, std::cos(lat0)))) * 180.0 / kPi;
    if (p.lonDeg > 180) p.lonDeg -= 360;
    if (p.lonDeg < -180) p.lonDeg += 360;
    if (std::isfinite(p.altFt) && std::isfinite(a.vertRateFpm) && !a.onGround)
        p.altFt += a.vertRateFpm * dt / 60.0;
    p.ok = true;
    return p;
}

// Great-circle distance, for keeping the circle round the site.
// Haversine, mean Earth radius.
inline double FlightDistanceKm(double lat1, double lon1, double lat2, double lon2) {
    constexpr double kPi = 3.14159265358979323846;
    const double r = kPi / 180.0;
    const double dLat = (lat2 - lat1) * r, dLon = (lon2 - lon1) * r;
    const double h = std::sin(dLat / 2) * std::sin(dLat / 2) +
                     std::cos(lat1 * r) * std::cos(lat2 * r) * std::sin(dLon / 2) * std::sin(dLon / 2);
    return 2.0 * 6371.0088 * std::asin(std::min(1.0, std::sqrt(h)));
}

// ── Which feed, from rig.ini ─────────────────────────────────
//
//   FlightSource=internet   adsb.fi (the default)
//   FlightSource=receiver   a local receiver at FlightReceiverUrl
//   FlightSource=off        none, and the indicator says OFF
inline FlightSource ParseFlightSource(std::string s, bool* known = nullptr) {
    s = flight_detail::Lower(flight_detail::Trim(s));
    if (known) *known = true;
    if (s.empty() || s == "internet" || s == "adsb.fi" || s == "adsbfi" || s == "auto")
        return FlightSource::Internet;
    if (s == "off" || s == "0" || s == "none") return FlightSource::Off;
    if (s == "receiver" || s == "local") return FlightSource::Receiver;
    if (known) *known = false;
    return FlightSource::Internet;
}

// ── What the app says about it ───────────────────────────────

// Why the last poll failed, so the indicator's tip and the log can say.
enum class FlightFail { None, Offline, NoSite, BadUrl, Unreachable, Refused, BadReply };

inline const char* FlightFailText(FlightFail f) {
    switch (f) {
    case FlightFail::None:        return "";
    case FlightFail::Offline:     return "offline: the internet is not being asked";
    case FlightFail::NoSite:      return "no site set in rig.ini";
    case FlightFail::BadUrl:      return "FlightReceiverUrl is not http://host[:port]/path";
    case FlightFail::Unreachable: return "the source did not answer (or refused)";
    case FlightFail::Refused:     return "the source refused the request";
    case FlightFail::BadReply:    return "the reply was not an aircraft list";
    }
    return "?";
}

struct FlightStatus {
    FlightSource source = FlightSource::Off;
    bool   everOk = false;
    std::vector<Aircraft> aircraft;      // from the last good reply
    double receivedUnix = 0;             // when the last good reply arrived
    FlightFail lastFail = FlightFail::None;
    int    lastHttp = 0;
    double lastAttemptUnix = 0;
};

// The feed counts as active while its last good reply is younger than
// this: six polls at 5 s. Past it the indicator turns red rather than
// show a sky frozen in time.
constexpr double kFlightFeedFreshSec = 30.0;

inline bool FlightFeedActive(const FlightStatus& s, double nowUnix) {
    return s.source != FlightSource::Off && s.everOk &&
           nowUnix - s.receivedUnix <= kFlightFeedFreshSec && nowUnix >= s.receivedUnix - 5;
}

// The owner's indicator: green when active, red when down. OFF (dim)
// only when rig.ini switched it off on purpose.
enum class FlightLight { Off, Green, Red };

struct FlightIndicator {
    FlightLight light = FlightLight::Off;
    std::string text;      // the status strip's field: "FLIGHTS 6" / "FLIGHTS DOWN" / "FLIGHTS OFF"
    std::string detail;    // one line for the log and the tip
};

inline int AirborneCount(const std::vector<Aircraft>& v) {
    int n = 0;
    for (const auto& a : v) if (!a.onGround) ++n;
    return n;
}

inline FlightIndicator MakeFlightIndicator(const FlightStatus& s, double nowUnix) {
    FlightIndicator ind;
    char b[300];
    if (s.source == FlightSource::Off) {
        ind.light = FlightLight::Off;
        ind.text = "FLIGHTS OFF";
        ind.detail = "Flights: off (FlightSource=off in rig.ini)";
        return ind;
    }
    if (FlightFeedActive(s, nowUnix)) {
        const int n = AirborneCount(s.aircraft);
        ind.light = FlightLight::Green;
        std::snprintf(b, sizeof(b), "FLIGHTS %d", n);
        ind.text = b;
        std::snprintf(b, sizeof(b), "Flights: %d aircraft in the air from %s, %.0f s old",
                      n, FlightSourceText(s.source), std::max(0.0, nowUnix - s.receivedUnix));
        ind.detail = b;
        return ind;
    }
    ind.light = FlightLight::Red;
    ind.text = "FLIGHTS DOWN";
    std::string why = s.lastFail != FlightFail::None ? FlightFailText(s.lastFail)
                    : s.lastAttemptUnix == 0       ? "not asked yet"
                                                   : "no reply for over 30 s";
    if (s.lastHttp > 0 && (s.lastFail == FlightFail::Refused || s.lastFail == FlightFail::BadReply)) {
        std::snprintf(b, sizeof(b), " (HTTP %d)", s.lastHttp);
        why += b;
    }
    std::snprintf(b, sizeof(b), "Flights: down - %s: %s. Planes are not identified.",
                  FlightSourceText(s.source), why.c_str());
    ind.detail = b;
    return ind;
}

// ── A plain http://host:port/path, for the receiver ──────────
//
// FlightReceiverUrl=http://raspberrypi:8080/data/aircraft.json (tar1090),
// http://host:8080/data/aircraft.json (dump1090-fa's skyaware) or
// http://host/tar1090/data/aircraft.json. http only: a receiver on the
// home network serves plain HTTP.
struct HttpUrl {
    std::string host;
    unsigned    port = 80;
    std::string path = "/";
};

inline bool ParseHttpUrl(const std::string& url, HttpUrl& out) {
    out = HttpUrl{};
    const std::string pre = "http://";
    if (url.compare(0, pre.size(), pre) != 0) return false;
    std::string rest = url.substr(pre.size());
    const size_t slash = rest.find('/');
    std::string hostport = slash == std::string::npos ? rest : rest.substr(0, slash);
    std::string path = slash == std::string::npos ? "/" : rest.substr(slash);
    for (char c : path)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '/' || c == '.' || c == '_' || c == '-'))
            return false;
    if (path.find("..") != std::string::npos) return false;
    std::string host = hostport;
    unsigned port = 80;
    const size_t colon = hostport.rfind(':');
    if (colon != std::string::npos) {
        host = hostport.substr(0, colon);
        const std::string ps = hostport.substr(colon + 1);
        if (ps.empty() || ps.size() > 5 || ps.find_first_not_of("0123456789") != std::string::npos)
            return false;
        port = (unsigned)std::stoul(ps);
        if (port == 0 || port > 65535) return false;
    }
    if (host.empty() || host.size() > 253) return false;
    for (char c : host)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '-'))
            return false;
    out.host = host; out.port = port; out.path = path;
    return true;
}

// adsb.fi's query for a circle round the site. The radius is in
// nautical miles (their API, up to 250). The site goes out rounded to
// 0.01 deg (about 1 km), so the request does not carry the house's exact
// position; the circle is widened by 1 nm to cover the rounding, and
// KeepWithin trims it back to the true circle round the exact site.
inline std::string AdsbFiPath(double latDeg, double lonDeg, double radiusKm) {
    int nm = (int)std::ceil(radiusKm / 1.852) + 1;
    nm = std::max(1, std::min(250, nm));
    const double la = std::round(latDeg * 100.0) / 100.0, lo = std::round(lonDeg * 100.0) / 100.0;
    char b[128];
    std::snprintf(b, sizeof(b), "/api/v3/lat/%.2f/lon/%.2f/dist/%d", la + 0.0, lo + 0.0, nm);
    return b;
}
constexpr const char* kAdsbFiHost = "opendata.adsb.fi";

// Keep only what is within the circle round the exact site: adsb.fi's
// circle is centred on the rounded site and widened (AdsbFiPath), and a
// receiver reports everything it hears, often 300 km out.
inline void KeepWithin(std::vector<Aircraft>& v, double siteLat, double siteLon, double radiusKm) {
    v.erase(std::remove_if(v.begin(), v.end(), [&](const Aircraft& a) {
                return FlightDistanceKm(siteLat, siteLon, a.latDeg, a.lonDeg) > radiusKm;
            }), v.end());
}

} // namespace raduk::net
