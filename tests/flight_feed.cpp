// ============================================================
//  Phase 204.0: aircraft near the site, straight from the source
//  (src/net/FlightFeed.h)
//
//    1. adsb.fi's reply (ADS-B Exchange v2) parses: callsign trimmed,
//       hex lower-cased, "ground", geometric vs pressure altitude.
//    2. Only an aircraft's own members are read: a nested lastPosition
//       never stands in for a missing lat/lon.
//    3. Stale fixes (seen_pos > 60 s), impossible values and entries
//       with no hex are dropped and counted; a cut-short reply is
//       refused whole rather than half-read.
//    4. "ac": null is an empty sky, not a failure.
//    5. A receiver's aircraft.json ("aircraft", now in seconds) parses.
//    6. Positions land on this PC's clock from seen_pos, whatever the
//       feed's clock reads.
//    7. Dead reckoning: 450 kt east for 10 s is 2.315 km; refused past
//       30 s; climb rate applied.
//    8. The circle is trimmed round the exact site.
//    9. The indicator: green with a count while fresh, red with the
//       reason when down or stale, OFF only when switched off.
//   10. rig.ini parsing, the receiver URL, and adsb.fi's request
//       (rounded site, nautical miles, capped at 250).
// ============================================================

#include "net/FlightFeed.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::net;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-64s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static bool Near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }
static std::string D(double v) { char b[64]; snprintf(b, sizeof(b), "%.6g", v); return b; }

static const Aircraft* Find(const FlightReply& r, const std::string& hex) {
    for (const auto& a : r.aircraft) if (a.hex == hex) return &a;
    return nullptr;
}

int main() {
    printf("Flight feed (phase 204.0)\n");
    const double T = 1797685000.0;   // when the reply arrived, this PC's clock

    // 1-3: a reply shaped like adsb.fi's / adsb.lol's v2, with traps.
    const std::string fi = R"({
      "ac": [
        {"hex":"A1B2C3","type":"adsb_icao","flight":"AAL1234 ","r":"N123AA","t":"B738",
         "alt_baro":31000,"alt_geom":31450,"gs":452.3,"track":87.5,"baro_rate":-64,
         "lat":33.9012,"lon":-112.0456,"seen_pos":1.2,"seen":0.4,"rssi":-20.1},
        {"hex":"abc001","flight":"N52GT   ","alt_baro":"ground","gs":3.1,"track":180,
         "lat":33.6290,"lon":-112.0110,"seen_pos":0.5},
        {"hex":"abc002","flight":"SWA99","alt_baro":12000,
         "lastPosition":{"lat":33.80,"lon":-112.10,"seen_pos":75},"seen":2},
        {"hex":"abc003","flight":"OLD1","alt_baro":9000,"lat":33.8,"lon":-112.1,"seen_pos":95.0},
        {"hex":"","flight":"NOHEX","lat":33.8,"lon":-112.1,"seen_pos":1},
        {"hex":"abc004","flight":"BAD","lat":133.8,"lon":-112.1,"seen_pos":1},
        {"hex":"abc005","flight":"WEIRD","alt_baro":999999,"gs":-5,"track":400,
         "lat":33.85,"lon":-112.12,"seen_pos":2,"note":"a \"quoted\" {brace} [bracket]"},
        {"hex":"~2c0d1e","flight":"TISB","alt_geom":5000,"lat":33.86,"lon":-112.13}
      ],
      "msg":"No error","now":1797684998123,"total":8,"ctime":1797684998000,"ptime":1})";
    {
        const FlightReply r = ParseAdsbV2(fi, T);
        Check(r.ok, "adsb.fi reply parses", r.why);
        Check(r.aircraft.size() == 4, "4 aircraft kept", D((double)r.aircraft.size()));
        Check(r.dropped == 4, "4 dropped: no position, stale, no hex, off the Earth", D(r.dropped));

        const Aircraft* a = Find(r, "a1b2c3");
        Check(a != nullptr, "hex lower-cased");
        if (a) {
            Check(a->callsign == "AAL1234", "callsign trimmed", "'" + a->callsign + "'");
            Check(a->type == "B738" && a->reg == "N123AA", "type and registration");
            Check(a->altBaroFt == 31000 && a->altGeomFt == 31450, "both altitudes");
            Check(a->BestAltFt() == 31450 && a->AltIsGeometric(), "geometric preferred");
            Check(Near(a->gsKts, 452.3, 1e-9) && Near(a->trackDeg, 87.5, 1e-9), "speed and track");
            Check(a->vertRateFpm == -64, "baro_rate as climb rate");
            Check(Near(a->posUnix, T - 1.2, 1e-9), "position time = arrival - seen_pos (6)", D(a->posUnix - T));
            Check(!a->onGround, "airborne");
            Check(a->Label() == "AAL1234", "labelled by flight");
        }
        const Aircraft* g = Find(r, "abc001");
        Check(g && g->onGround && !g->HasAlt(), "alt_baro \"ground\" is on the ground, no altitude");
        Check(Find(r, "abc002") == nullptr, "lastPosition never stands in for lat/lon (2)");
        Check(Find(r, "abc003") == nullptr, "a 95 s old fix is dropped");
        const Aircraft* w = Find(r, "abc005");
        Check(w && !std::isfinite(w->altBaroFt) && !std::isfinite(w->gsKts) && !std::isfinite(w->trackDeg),
              "impossible altitude, speed and track are blanked, position kept");
        const Aircraft* t = Find(r, "~2c0d1e");
        Check(t && t->altGeomFt == 5000 && Near(t->posUnix, T, 1e-9),
              "TIS-B hex kept; no seen_pos = fresh");
        Check(t && t->Label() == "TISB", "label");
    }
    {
        // 3: cut short anywhere -> refused whole.
        bool allRefused = true;
        for (size_t cut : {fi.size() / 3, fi.size() / 2, fi.size() - 200}) {
            const FlightReply r = ParseAdsbV2(fi.substr(0, cut), T);
            if (r.ok || !r.aircraft.empty()) allRefused = false;
        }
        Check(allRefused, "a reply cut short is refused, never half-read");
        Check(!ParseAdsbV2("", T).ok, "empty body refused");
        Check(!ParseAdsbV2("<html>502 Bad Gateway</html>", T).ok, "an HTML error page refused");
        Check(!ParseAdsbV2(R"({"msg":"rate limited"})", T).ok, "an object with no list refused");
        Check(!ParseAdsbV2(R"({"ac":"nope"})", T).ok, "a list that is not a list refused");
    }
    {
        // 4: nothing near.
        const FlightReply r = ParseAdsbV2(R"({"ac":null,"msg":"No error","now":1797684998123,"total":0})", T);
        Check(r.ok && r.aircraft.empty(), "\"ac\": null is an empty sky, not a failure");
        const FlightReply r2 = ParseAdsbV2(R"({"ac":[],"now":1})", T);
        Check(r2.ok && r2.aircraft.empty(), "\"ac\": [] likewise");
    }
    {
        // 5: readsb / tar1090 aircraft.json, "now" in seconds, many fields.
        const std::string rx = R"({ "now" : 1797684999.4,
          "messages" : 123456,
          "aircraft" : [
            {"hex":"a0b1c2","type":"adsb_icao","flight":"UAL551  ","alt_baro":24975,"alt_geom":25400,
             "gs":401.0,"track":312.1,"geom_rate":1536,"squawk":"4521","category":"A3",
             "nav_modes":["autopilot","vnav","tcas"],"lat":33.95,"lon":-112.2,"nic":8,"rc":186,
             "seen_pos":3.4,"mlat":[],"tisb":[],"messages":900,"seen":0.1,"rssi":-18.0},
            {"hex":"a0b1c3","alt_baro":3000,"seen":12.0,"messages":4}
          ]})";
        const FlightReply r = ParseAdsbV2(rx, T);
        Check(r.ok && r.aircraft.size() == 1 && r.dropped == 1, "receiver aircraft.json parses", r.why);
        if (!r.aircraft.empty()) {
            const auto& a = r.aircraft[0];
            Check(a.callsign == "UAL551" && a.vertRateFpm == 1536, "geom_rate preferred to baro_rate");
            Check(Near(a.posUnix, T - 3.4, 1e-9), "seen_pos applied");
        }
    }
    {
        // 7: dead reckoning.
        Aircraft a;
        a.hex = "x"; a.latDeg = 33.85; a.lonDeg = -112.12; a.altGeomFt = 30000;
        a.gsKts = 450; a.trackDeg = 90; a.vertRateFpm = -1200; a.posUnix = T;
        const PredictedPosition p = PredictAircraft(a, T + 10);
        const double dKm = FlightDistanceKm(a.latDeg, a.lonDeg, p.latDeg, p.lonDeg);
        Check(p.ok && Near(dKm, 450 * 0.514444 * 10 / 1000.0, 0.002), "450 kt for 10 s is 2.315 km", D(dKm));
        Check(Near(p.latDeg, a.latDeg, 1e-6) && p.lonDeg > a.lonDeg, "due east stays on the latitude, moves east");
        Check(Near(p.altFt, 29800, 1e-6), "descending 1200 fpm: 200 ft lower", D(p.altFt));
        Check(!PredictAircraft(a, T + 31).ok, "refused past 30 s");
        Check(PredictAircraft(a, T - 5).ok, "a little before the fix is fine");
        Aircraft s = a; s.gsKts = NAN;
        Check(PredictAircraft(s, T + 1).ok && !PredictAircraft(s, T + 5).ok,
              "no velocity: used as is for 2 s, then not");
        Aircraft n = a; n.trackDeg = 0;
        const PredictedPosition pn = PredictAircraft(n, T + 10);
        Check(pn.ok && pn.latDeg > a.latDeg && Near(pn.lonDeg, a.lonDeg, 1e-9), "due north");
    }
    {
        // 8: trim to the circle round the exact site.
        FlightReply r = ParseAdsbV2(fi, T);
        KeepWithin(r.aircraft, 33.8530, -112.1254, 10.0);
        bool allIn = true;
        for (const auto& a : r.aircraft)
            if (FlightDistanceKm(33.8530, -112.1254, a.latDeg, a.lonDeg) > 10.0) allIn = false;
        Check(allIn && Find(r, "abc001") == nullptr, "the airport 25 km out is trimmed from a 10 km circle");
        Check(Find(r, "~2c0d1e") != nullptr, "the one 1 km out stays");
        Check(Near(FlightDistanceKm(33.4373, -112.0078, 33.8530, -112.1254), 47.3, 0.5),
              "haversine: Sky Harbor to the site ~47 km");
    }
    {
        // 9: the indicator.
        FlightStatus s;
        s.source = FlightSource::Internet;
        FlightIndicator i = MakeFlightIndicator(s, T);
        Check(i.light == FlightLight::Red && i.text == "FLIGHTS DOWN", "red before the first reply", i.detail);
        Check(i.detail.find("not asked yet") != std::string::npos, "and says so");

        const FlightReply r = ParseAdsbV2(fi, T);
        s.everOk = true; s.aircraft = r.aircraft; s.receivedUnix = T; s.lastAttemptUnix = T;
        i = MakeFlightIndicator(s, T + 4);
        Check(i.light == FlightLight::Green, "green while fresh", i.text);
        Check(i.text == "FLIGHTS 3", "counts the aircraft in the air, not on the ground", i.text);
        Check(i.detail.find("adsb.fi") != std::string::npos, "credits adsb.fi by name", i.detail);

        s.lastFail = FlightFail::Unreachable; s.lastAttemptUnix = T + 20;
        i = MakeFlightIndicator(s, T + 20);
        Check(i.light == FlightLight::Green, "one failed poll inside 30 s stays green");
        i = MakeFlightIndicator(s, T + 31);
        Check(i.light == FlightLight::Red && i.detail.find("did not answer") != std::string::npos,
              "red past 30 s, with the reason", i.detail);

        s.lastFail = FlightFail::Offline;
        i = MakeFlightIndicator(s, T + 3600);
        Check(i.light == FlightLight::Red && i.detail.find("offline") != std::string::npos,
              "Offline=1 is red and says offline", i.detail);
        s.lastFail = FlightFail::Refused; s.lastHttp = 429;
        i = MakeFlightIndicator(s, T + 3600);
        Check(i.detail.find("HTTP 429") != std::string::npos, "a refusal names the HTTP code", i.detail);

        s.lastFail = FlightFail::None;
        i = MakeFlightIndicator(s, T - 60);
        Check(i.light == FlightLight::Red, "a reply from the future (clock stepped back) is not trusted");

        FlightStatus off; off.source = FlightSource::Off;
        i = MakeFlightIndicator(off, T);
        Check(i.light == FlightLight::Off && i.text == "FLIGHTS OFF", "OFF only when switched off");

        FlightStatus rx; rx.source = FlightSource::Receiver; rx.everOk = true; rx.receivedUnix = T;
        i = MakeFlightIndicator(rx, T);
        Check(i.light == FlightLight::Green && i.text == "FLIGHTS 0" &&
              i.detail.find("receiver") != std::string::npos, "an empty sky from the receiver is green, 0");
    }
    {
        // 10: settings.
        bool k = false;
        Check(ParseFlightSource("", &k) == FlightSource::Internet && k, "unset: adsb.fi");
        Check(ParseFlightSource(" Internet ", &k) == FlightSource::Internet && k, "internet");
        Check(ParseFlightSource("receiver", &k) == FlightSource::Receiver && k, "receiver");
        Check(ParseFlightSource("OFF", &k) == FlightSource::Off && k, "off");
        Check(ParseFlightSource("leoben", &k) == FlightSource::Internet && !k,
              "leoben is not a source (the owner: never Elminster): not understood, adsb.fi");

        HttpUrl u;
        Check(ParseHttpUrl("http://raspberrypi:8080/data/aircraft.json", u) &&
              u.host == "raspberrypi" && u.port == 8080 && u.path == "/data/aircraft.json", "receiver URL");
        Check(ParseHttpUrl("http://192.168.1.40/tar1090/data/aircraft.json", u) && u.port == 80,
              "default port 80");
        Check(ParseHttpUrl("http://pi", u) && u.path == "/", "no path is /");
        Check(!ParseHttpUrl("https://pi/data/aircraft.json", u), "https refused (a LAN receiver is http)");
        Check(!ParseHttpUrl("http://pi:0/x", u) && !ParseHttpUrl("http://pi:99999/x", u), "bad ports refused");
        Check(!ParseHttpUrl("http://pi/x?y=1", u) && !ParseHttpUrl("http://pi/../x", u) &&
              !ParseHttpUrl("http://user@pi/x", u), "query, .. and user refused");

        const std::string p = AdsbFiPath(33.8530, -112.1254, 40.0);
        Check(p == "/api/v3/lat/33.85/lon/-112.13/dist/23", "adsb.fi: site to 0.01 deg, 40 km = 22 nm + 1", p);
        Check(AdsbFiPath(33.85, -112.12, 5000) == "/api/v3/lat/33.85/lon/-112.12/dist/250", "capped at 250 nm");
        Check(AdsbFiPath(-0.001, 0.001, 1).find("-0.00") == std::string::npos, "no negative zero");
    }

    printf("%s\n", g_fail ? "FAILED" : "All flight feed checks passed");
    return g_fail ? 1 : 0;
}
