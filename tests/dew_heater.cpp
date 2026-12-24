// ============================================================
//  2026-12-23: the Smart DewHeater Controller 2x
//  (src/core/DewHeaterAux.h, DewHeaterSim.h, DewHeaterLink.h, DewView.h)
//
//    1. Frames: the bytes AlpacaBridge's encoder gives, the checksum.
//    2. The deframer: junk, a bad sum, a frame split across reads.
//    3. Heater level <-> percent.
//    4. Decoders: a heater with and without a ring, the 12 V jack, the
//       air (and no air sensor), the supply, the version.
//    5. What each panel command puts on the wire; OFF is MANUAL 0.
//    6. The link on the stand-in: found, polled, a command lands and the
//       next poll shows it; an echo is never the answer; the 4x and an
//       unplugged unit are refused or not found; no port, no probe.
//    7. The stand-in's night: AUTO keeps the ring clear of the dew point.
//    8. The picture: tones, the strip, and the one line of advice.
// ============================================================

#include "core/DewHeaterAux.h"
#include "core/DewHeaterSim.h"
#include "core/DewHeaterLink.h"
#include "core/DewView.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>

using namespace raduk::core::dew;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    if (ok) printf("  ok    %s\n", what.c_str());
    else { printf("  FAIL  %s %s\n", what.c_str(), detail.c_str()); ++g_fail; }
}
static std::string Hex(const std::vector<uint8_t>& b) {
    std::string s; char t[4];
    for (uint8_t x : b) { snprintf(t, sizeof t, "%02X ", x); s += t; }
    return s;
}
template <class F> static bool WaitUntil(F f, int ms) {
    for (int i = 0; i < ms / 20; ++i) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
    return f();
}

int main() {
    printf("1. frames\n");
    {
        const auto v = Request(kIdentity, Cmd::GetVersion);
        Check(v == std::vector<uint8_t>({ 0x3B, 0x03, 0x21, 0xBB, 0xFE, 0x23 }), "GET_VERSION is 3B 03 21 BB FE 23", Hex(v));
        const auto m = Request(kIdentity, Cmd::GetModel);
        Check(m == std::vector<uint8_t>({ 0x3B, 0x03, 0x21, 0xBB, 0x05, 0x1C }), "GET_MODEL is 3B 03 21 BB 05 1C", Hex(m));
        const auto n = Request(kPorts, Cmd::GetNumberOfPorts);
        Check(n == std::vector<uint8_t>({ 0x3B, 0x03, 0x21, 0x17, 0x10, 0xB5 }), "GET_NUMBER_OF_PORTS is 3B 03 21 17 10 B5", Hex(n));
        const auto pi = Request(kPorts, Cmd::GetPortInfo, { 0 });
        Check(pi == std::vector<uint8_t>({ 0x3B, 0x04, 0x21, 0x17, 0x11, 0x00, 0xB3 }), "GET_PORT_INFO 0 is 3B 04 21 17 11 00 B3", Hex(pi));
    }

    printf("2. deframer\n");
    {
        Deframer d;
        auto a = Request(kPorts, Cmd::GetEnvironment);
        auto b = Request(kPorts, Cmd::GetDhPortInfo, { 1 });
        std::vector<uint8_t> stream = { 0x00, 0x55, 0x3B };          // junk, then a lone start
        auto bad = a; bad.back() ^= 0xFF;                               // a wrong sum
        stream.insert(stream.end(), bad.begin(), bad.end());
        stream.insert(stream.end(), a.begin(), a.end());
        d.Feed(stream.data(), stream.size());
        d.Feed(b.data(), 3);                                            // half a frame
        Frame f;
        Check(d.Next(f) && f.cmd == (uint8_t)Cmd::GetEnvironment && f.data.empty(), "finds the good frame past junk and a bad sum");
        Check(!d.Next(f), "waits for the rest of a split frame");
        d.Feed(b.data() + 3, b.size() - 3);
        Check(d.Next(f) && f.cmd == (uint8_t)Cmd::GetDhPortInfo && f.data.size() == 1 && f.data[0] == 1, "then decodes it whole");
        Check(d.Dropped() > 0, "and counted what it threw away");
    }

    printf("3. level and percent\n");
    {
        Check(LevelFromPercent(0) == 0 && LevelFromPercent(100) == 255 && LevelFromPercent(50) == 128, "0/50/100 % -> 0/128/255");
        Check(LevelFromPercent(150) == 255 && LevelFromPercent(-5) == 0, "clamped");
        bool round = true;
        for (int p = 0; p <= 100; ++p) if (PercentFromLevel(LevelFromPercent(p)) != p) round = false;
        Check(round, "every percent survives the round trip");
    }

    printf("4. decoders\n");
    {
        // heater 1, auto, level 0x80, 6.00 W, aggression 5, ring 3.250 C
        auto h = DecodeHeater({ 1, 1, 0x80, 0x02, 0x58, 5, 0x00, 0x00, 0x0C, 0xB2 });
        Check(h.valid && h.mode == Mode::Auto && h.level == 128 && h.watts == 6.0 && h.aggression == 5, "heater: mode, level, watts, aggression");
        Check(h.haveRing && h.ringC == 3.25, "heater: ring 3.25 C", std::to_string(h.ringC));
        auto h6 = DecodeHeater({ 2, 0, 0, 0, 0, 0 });
        Check(h6.valid && !h6.haveRing && h6.Off(), "a 6-byte heater has no ring and reads OFF");
        Check(DecodeHeater({ 2, 0xFF, 0, 0, 0, 0 }).mode == Mode::Shorted, "0xFF is shorted");
        auto neg = DecodeHeater({ 1, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0xF8, 0x30 });   // -2.000 C
        Check(neg.haveRing && neg.ringC == -2.0, "a ring below zero", std::to_string(neg.ringC));
        Check(!DecodeHeater({ 1, 0, 0, 0, 0, 0, 0xFF, 0xFE, 0x0C, 0x18 }).haveRing, "-127 C is no thermistor");
        auto o = DecodePowerPort({ 0x11, 1, 0, 0x00, 0x96, 0x30, 0x0C });   // 1.50 W, 12.300 V
        Check(o.valid && o.enabled && !o.shorted && o.watts == 1.5 && o.volts == 12.3, "12 V jack");
        auto e = DecodeEnvironment({ 0x00, 0x00, 0x0F, 0xA0, 0x00, 0x00, 0x07, 0x08, 86 });   // 4.000, 1.800, 86
        Check(e.valid && e.ambientC == 4.0 && e.dewPointC == 1.8 && e.humidity == 86, "air, dew point, humidity");
        auto none = DecodeEnvironment({ 0xFF, 0xFF, 0x3C, 0xB0, 0xFF, 0xFF, 0x3C, 0xB0, 0 });  // -50, -50, 0
        Check(!none.valid, "-50 C and 0 % is no air sensor");
        auto in = DecodeInputPower({ 0x30, 0x70, 0x03, 0xE8, 0, 1 });   // 12.400 V, 1.000 A, over current
        Check(in.valid && in.volts == 12.4 && in.amps == 1.0 && in.overCurrent, "supply and over current");
        Check(DecodeVersion({ 1, 1, 0x04, 0xF6 }) == "1.1.1270" && DecodeVersion({ 2, 3 }) == "2.3", "version");
        Check(!DecodeHeater({ 1, 2 }).valid && !DecodeEnvironment({}).valid && !DecodeInputPower({ 1 }).valid, "short replies are not readings");
    }

    printf("5. commands on the wire\n");
    {
        auto f = Frames({ Command::Kind::Off, 1, 0 });
        Check(f.size() == 1 && f[0] == Request(kPorts, Cmd::DhEnableManual, { 1, 0 }), "OFF is MANUAL 0, never AUTO 0");
        f = Frames({ Command::Kind::Manual, 0, 40 });
        Check(f[0] == Request(kPorts, Cmd::DhEnableManual, { 0, (uint8_t)LevelFromPercent(40) }), "MANUAL 40 % is level 102");
        f = Frames({ Command::Kind::Auto, 0, 0 });
        Check(f[0] == Request(kPorts, Cmd::DhEnableAuto, { 0, 1 }), "AUTO is never sent at 0");
        f = Frames({ Command::Kind::Auto, 1, 99 });
        Check(f[0] == Request(kPorts, Cmd::DhEnableAuto, { 1, 10 }), "AUTO clamps at 10");
        f = Frames({ Command::Kind::Out12, 0, 1 });
        Check(f[0] == Request(kPorts, Cmd::SetPortEnabled, { 2, 1 }), "12 V ON is port 2 enabled");
        Check(Describe({ Command::Kind::Manual, 0, 40 }) == "heater 1 MANUAL 40 %", "described for the log");
    }

    printf("6. the link on the stand-in\n");
    {
        // An echo is never the answer: the stand-in echoes every request.
        auto sim = std::make_shared<Sim>(SimTransport::Now());
        SimTransport t(sim);
        std::string why;
        t.Open("SIM", why);
        Link probe([] { return std::unique_ptr<Transport>(); }, nullptr, true);
        std::vector<uint8_t> r;
        Check(probe.ExchangeForTest(t, kIdentity, Cmd::GetModel, {}, r) && r.size() == 1 && r[0] == 1,
              "GET_MODEL answered past its own echo");

        Link link([sim] { return std::unique_ptr<Transport>(new SimTransport(sim)); },
                  [] { return std::vector<std::string>{ "COM9" }; }, true);
        link.Start();
        Check(WaitUntil([&] { return link.Get().Connected() && link.Get().polls >= 1; }, 3000), "connects and polls");
        Snapshot s = link.Get();
        Check(s.port == "COM9" && s.firmware == "1.1.1270", "port and firmware", s.port + " " + s.firmware);
        Check(s.heater[0].valid && s.heater[0].haveRing && s.heater[1].valid && s.heater[1].haveRing, "both straps report a temperature");
        Check(s.heater[1].Off() && s.heater[1].ringC > s.env.ambientC + 1.0, "the camera strap reads while its heater is off", std::to_string(s.heater[1].ringC));
        Check(s.env.valid && s.input.valid && s.out12.valid && !s.out12.enabled, "air, supply and 12 V read");
        Check(sim->Level(0) == 0 && !sim->Auto(0) && !sim->Out12(), "connecting wrote nothing");
        Check(link.Send({ Command::Kind::Manual, 0, 60 }), "a command is accepted while connected");
        Check(WaitUntil([&] { return link.Get().heater[0].Percent() == 60; }, 1500), "and the next poll shows it");
        link.Send({ Command::Kind::Out12, 0, 1 });
        link.Send({ Command::Kind::Auto, 1, 7 });
        Check(WaitUntil([&] { auto q = link.Get(); return q.out12.enabled && q.heater[1].mode == Mode::Auto && q.heater[1].aggression == 7; }, 1500),
              "12 V and AUTO 7 land in order");
        sim->unplugged = true;
        // Three silent polls: each is five exchanges of up to 500 ms and a
        // 2 s wait, so up to ~13.5 s (CI, 2026-12-24: 9 s was too short).
        Check(WaitUntil([&] { return !link.Get().Connected(); }, 20000), "three silent polls lose it");
        Check(link.Get().link == Snapshot::Link::Lost && !link.Send({ Command::Kind::Off, 0, 0 }), "lost, and commands refused");
        sim->unplugged = false;
        Check(WaitUntil([&] { return link.Get().Connected(); }, 15000), "found again when it answers");
        const int lvl = sim->Level(0);
        link.Stop();
        Check(sim->Level(0) == lvl && sim->Out12() && sim->Auto(1), "stop leaves the controller on its settings");

        auto sim4 = std::make_shared<Sim>(SimTransport::Now());
        sim4->model = 2;
        Link l4([sim4] { return std::unique_ptr<Transport>(new SimTransport(sim4)); },
                [] { return std::vector<std::string>{ "COM5" }; }, true);
        l4.Start();
        Check(WaitUntil([&] { return l4.Get().link == Snapshot::Link::Refused; }, 3000), "the 4x is refused");
        Check(l4.Get().why.find("4x") != std::string::npos, "and says so", l4.Get().why);
        l4.Stop();

        Link none([] { return std::unique_ptr<Transport>(); }, [] { return std::vector<std::string>{}; }, false);
        none.Start();
        Check(WaitUntil([&] { return !none.Get().why.empty(); }, 2000), "no candidate port: nothing opened");
        Check(none.Get().why.find("15A2:A50F") != std::string::npos && none.Get().why.find("DewHeaterPort") != std::string::npos,
              "and says how to fix it", none.Get().why);
        none.Stop();
    }

    printf("7. the stand-in's night\n");
    {
        Sim sim(0);
        auto send = [&](const std::vector<uint8_t>& req, double t) {
            Deframer d; d.Feed(sim.Exchange(req, t)); Frame f, last; bool got = false;
            while (d.Next(f)) if (f.dst == kSource) { last = f; got = true; }
            return got ? last.data : std::vector<uint8_t>{};
        };
        send(Request(kPorts, Cmd::DhEnableAuto, { 0, 5 }), 1);
        Environment e = DecodeEnvironment(send(Request(kPorts, Cmd::GetEnvironment), 1800));
        Heater h = DecodeHeater(send(Request(kPorts, Cmd::GetDhPortInfo, { 0 }), 1800));
        Check(e.valid && h.haveRing, "readings after half an hour");
        const double m = h.ringC - e.dewPointC;
        Check(m > 3.0 && m < 5.0, "AUTO 5 holds the ring about 4 C above the dew point", std::to_string(m));
        send(Request(kPorts, Cmd::DhEnableManual, { 0, 0 }), 1801);
        h = DecodeHeater(send(Request(kPorts, Cmd::GetDhPortInfo, { 0 }), 3600));
        e = DecodeEnvironment(send(Request(kPorts, Cmd::GetEnvironment), 3600));
        Check(std::fabs(h.ringC - e.ambientC) < 0.2 && h.watts == 0, "OFF: the ring falls to the air");
        Check(e.ambientC - e.dewPointC < kNearDewC + 0.5, "and the stand-in's air is near the dew point", std::to_string(e.ambientC - e.dewPointC));
    }

    printf("8. the picture\n");
    {
        Snapshot s;
        s.link = Snapshot::Link::Connected; s.port = "COM7"; s.firmware = "1.1.1270";
        s.env = { true, 4.0, 2.5, 90 };
        s.input = { true, 12.4, 1.0, 0, false };
        s.out12 = { true, false, false, 0, 12.3 };
        s.heater[0] = DecodeHeater({ 1, 1, 0x80, 0x02, 0x58, 5, 0x00, 0x00, 0x1B, 0x58 });   // ring 7.0
        s.heater[1] = DecodeHeater({ 2, 0, 0, 0, 0, 0 });
        Picture p = Build(s);
        Check(p.connected && p.linkText.find("COM7") != std::string::npos, "link line");
        Check(p.envTone == Tone::Bad, "air 1.5 C from the dew point is red");
        Check(p.heater[0].tone == Tone::Good && p.heater[0].modeText == "AUTO 5" && std::fabs(p.heater[0].marginC - 4.5) < 1e-9, "ring 4.5 C above: green, AUTO 5");
        Check(p.heater[1].modeText == "OFF" && p.heater[1].tone == Tone::Dim, "heater 2 OFF, dim");
        Check(p.advice.empty(), "a heater is keeping it clear: no advice", p.advice);
        Check(p.stripLoC <= 0.5 && p.stripHiC >= 9.0 && p.stripHiC - p.stripLoC >= 10, "the strip holds every mark");
        Check(Build(s) == p, "the same reading draws the same picture");

        Snapshot c = s;
        c.heater[0] = DecodeHeater({ 1, 0, 0x33, 0x00, 0x64, 0, 0x00, 0x00, 0x0D, 0xAC });   // manual 20 %, ring 3.5
        p = Build(c);
        Check(p.heater[0].tone == Tone::Caution && p.advice.find("raise POWER above 20 %") != std::string::npos, "manual and close: raise POWER", p.advice);
        c.heater[0] = DecodeHeater({ 1, 1, 0x33, 0x00, 0x64, 10, 0x00, 0x00, 0x07, 0xD0 });  // auto 10, ring 2.0
        p = Build(c);
        Check(p.heater[0].tone == Tone::Bad && p.advice.find("too weak") != std::string::npos, "AUTO 10 below dew point: the strap", p.advice);
        c.heater[0] = DecodeHeater({ 1, 0, 0, 0, 0, 0, 0x00, 0x00, 0x0F, 0xA0 });            // off, ring 4.0
        p = Build(c);
        Check(p.advice.find("every heater is off") != std::string::npos, "all off near the dew point: press AUTO", p.advice);
        // The camera's strap left OFF close to the dew point, the ring on and
        // clear: shown, not nagged about.
        Snapshot cam = s;
        cam.heater[1] = DecodeHeater({ 2, 0, 0, 0, 0, 0, 0x00, 0x00, 0x0C, 0xE4 });   // off, 3.3 C
        p = Build(cam);
        Check(p.heater[1].haveMargin && p.heater[1].tone == Tone::Caution && p.advice.empty(), "an unused camera strap is shown, not nagged", p.advice);
        Check(p.heater[1].text.find("camera 3.3") == 0 && p.heater[0].name == "RING", "named by what is plugged in", p.heater[1].text);
        Names nm; nm.h[0] = "SCOPE RING"; nm.h[1] = "GUIDER";
        Check(Build(cam, nm).heater[1].text.find("guider") == 0, "names come from rig.ini");
        Check(SensorName("CAMERA", 1) == "dew_heater_camera" && SensorName("SCOPE RING", 0) == "dew_heater_scope_ring" &&
              SensorName("", 1) == "dew_heater_2", "telemetry sensor names");

        Snapshot d = s;
        d.heater[1] = DecodeHeater({ 2, 0xFF, 0, 0, 0, 0 });
        p = Build(d);
        Check(p.heater[1].modeText == "SHORTED" && p.adviceTone == Tone::Bad && p.advice.find("Heater 2 (camera) is shorted") == 0, "shorted strap first", p.advice);
        d.input.overCurrent = true;
        Check(Build(d).advice.find("Over current") == 0, "over current comes before everything");
        Snapshot v = s; v.input.volts = 10.8;
        Check(Build(v).supplyTone == Tone::Bad && Build(v).advice.find("10.8 V") != std::string::npos, "a flat battery is red, and said");
        v.input.volts = 11.3;
        Check(Build(v).supplyTone == Tone::Caution, "11.3 V is amber");

        Snapshot n = s; n.env.valid = false;
        p = Build(n);
        Check(!p.heater[0].haveMargin && p.envText.find("no air sensor") == 0, "no air sensor: no margin claimed");

        Snapshot lost; lost.link = Snapshot::Link::Lost; lost.why = "COM7 stopped answering";
        p = Build(lost);
        Check(!p.connected && p.linkTone == Tone::Bad && p.advice.find("keeps heating") != std::string::npos, "lost: it keeps heating, check the cable");
        Snapshot look; look.why = "no USB serial port";
        Check(Build(look).linkText.find("not found: no USB") == 0 && Build(look).advice.empty(), "not found: no advice, just why");
    }

    printf(g_fail ? "\nFAILED: %d\n" : "\nALL PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
