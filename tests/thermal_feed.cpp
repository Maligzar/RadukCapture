// thermal_feed: phase 189.1. Thermal readiness fed from the Focus and
// temperature window's history (core/ThermalFeed.h), as the app feeds it:
// a point every 10 s, the focuser in whole degrees (the EAF's resolution),
// the air from the weather source. Checks each state, its line in both
// units, the gap rule, the log line and the observation record's fields.
#include "core/ThermalFeed.h"
#include "core/FocusHud.h"
#include "core/ObservationRecord.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <string>

using namespace raduk::core;
namespace tf = raduk::core::thermalfeed;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static bool Has(const std::wstring& s, const wchar_t* t) { return s.find(t) != std::wstring::npos; }
static std::string Narrow(const std::wstring& w) {
    std::string o;
    for (wchar_t c : w) o += (c == L'°') ? '~' : (c < 128 ? (char)c : '?');
    return o;
}

static const int64_t kT0 = 1797465600000LL;   // 2026-12-16 18:00 local-ish; any epoch works

// A tube carried out of a room at `room` into air starting at `air0` and
// changing `rateCph` an hour, tube tau `tauMin`. Pushed every second as
// the readout loop does (the history keeps one in ten seconds). The EAF
// reads in whole degrees (FocusEnv.h), plus a little noise.
static void Cool(focusenv::History& h, double tauMin, double room, double air0, double rateCph,
                 double minutes, unsigned seed, int64_t t0 = kT0, bool withAir = true, double eafRes = 1.0) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> g(0.0, 0.1);
    double tube = room;
    for (double t = 0; t <= minutes * 60; t += 1.0) {
        const double air = air0 + rateCph * t / 3600.0;
        tube = air + (tube - air) * std::exp(-1.0 / (tauMin * 60));
        focusenv::Sample s;
        s.unixMs = t0 + (int64_t)(t * 1000);
        s.focC = std::round((tube + g(rng)) / eafRes) * eafRes;
        s.airC = withAir ? std::round(air * 10.0) / 10.0 : NAN;
        h.Push(s);
    }
}

int main() {
    // 1. Nothing to say without a focuser reading; a focuser and no weather
    //    says what is missing.
    {
        focusenv::History h;
        CHECK(tf::Assess(h).state == tf::State::NoFocuser);
        focusenv::Sample s; s.unixMs = kT0; s.camC = 10; h.Push(s);
        CHECK(tf::Assess(h).state == tf::State::NoFocuser);
        CHECK(tf::Describe(tf::Assess(h)).text.empty());
        focushud::Line l;
        CHECK(!focushud::ThermalLine(tf::Assess(h), l));

        focusenv::History n;
        Cool(n, 20, 20, 8, 0, 15, 1, kT0, /*withAir*/false);
        const auto a = tf::Assess(n);
        CHECK(a.state == tf::State::NoAir);
        CHECK(Has(tf::Describe(a).text, L"needs the air temperature"));
        CHECK(focushud::ThermalLine(a, l) && l.tone == focushud::Tone::Dim && l.kind == focushud::Kind::Thermal);
    }

    // 2. The first minutes: learning, with tube minus air in the unit chosen.
    {
        focusenv::History h;
        Cool(h, 20, 20, 8, 0, 5, 2);
        const auto a = tf::Assess(h);
        CHECK(a.state == tf::State::Learning && a.ReadyInMin() < 0);
        SetTempUnit(TempUnit::F);
        const auto t = tf::Describe(a);
        std::printf("5 min: %s\n", Narrow(t.text).c_str());
        CHECK(Has(t.text, L"learning how fast it cools") && Has(t.text, L"°F"));
    }

    // 3. Half an hour in, steady air, a whole-degree focuser: fitted, the
    //    mirror forecast. Truth (mirror tau 40 min, 20 C to 8 C): the mirror
    //    reaches 1 C at 40 ln 12 = 99 min after setting out, so about 69
    //    more minutes from 30.
    {
        focusenv::History h;
        Cool(h, 20, 20, 8, 0, 30, 3);
        const auto a = tf::Assess(h);
        std::printf("30 min, whole degrees: %s\n", tf::LogLine(a).c_str());
        CHECK(a.state == tf::State::Cooling);
        CHECK(a.v.fitted && std::fabs(a.v.tauMin - 20) < 4);
        CHECK(std::fabs(a.ReadyInMin() - 69) < 15);
        CHECK(std::fabs(a.spanMin - 30) < 0.5);
        SetTempUnit(TempUnit::F);
        auto t = tf::Describe(a);
        std::printf("  F: %s\n", Narrow(t.text).c_str());
        CHECK(Has(t.text, L"Mirror about +") && Has(t.text, L"°F against the air, ready in about "));
        CHECK(t.tone == tf::Text::Tone::Warn);
        CHECK(Has(t.shortText, L"ready ~"));
        SetTempUnit(TempUnit::C);
        t = tf::Describe(a);
        std::printf("  C: %s\n", Narrow(t.text).c_str());
        CHECK(Has(t.text, L"°C against the air"));
        SetTempUnit(TempUnit::F);
        CHECK(tf::LogLine(a).find("state=cooling") == 0);
        CHECK(tf::LogLine(a).find("C/h") != std::string::npos);   // logs stay in Celsius
    }

    // 4. Two hours in: ready.
    {
        focusenv::History h;
        Cool(h, 20, 20, 8, 0, 130, 4);
        const auto a = tf::Assess(h);
        std::printf("130 min: %s\n", Narrow(tf::Describe(a).text).c_str());
        CHECK(a.state == tf::State::Ready && a.ReadyInMin() == 0.0);
        CHECK(Has(tf::Describe(a).text, L": ready") && tf::Describe(a).tone == tf::Text::Tone::Text);
    }

    // 5. The air falling 2 C an hour: the mirror trails it and the line
    //    says so instead of promising a time.
    {
        focusenv::History h;
        Cool(h, 20, 20, 8, -2.0, 60, 5);
        const auto a = tf::Assess(h);
        SetTempUnit(TempUnit::C);
        const auto t = tf::Describe(a);
        std::printf("falling 2 C/h: %s\n", Narrow(t.text).c_str());
        CHECK(a.state == tf::State::Trailing && a.ReadyInMin() < 0);
        CHECK(Has(t.text, L"the air is falling 2.0°C/h") && Has(t.text, L"trail by about 1."));
        SetTempUnit(TempUnit::F);
    }

    // 6. A tube that sits two degrees above the air and does not move (the
    //    weather is the area's, not the garden's): steady, probably settled,
    //    not "learning" all night.
    {
        focusenv::History h;
        for (int i = 0; i <= 25 * 60; ++i) {
            focusenv::Sample s; s.unixMs = kT0 + i * 1000LL; s.focC = 10.0; s.airC = 8.0; h.Push(s);
        }
        const auto a = tf::Assess(h);
        std::printf("steady +2 C: %s\n", Narrow(tf::Describe(a).text).c_str());
        CHECK(a.state == tf::State::Steady && a.ReadyInMin() < 0);
        CHECK(Has(tf::Describe(a).text, L"probably settled"));
        // Only 15 minutes of it: still learning.
        focusenv::History b;
        for (int i = 0; i <= 15 * 60; ++i) {
            focusenv::Sample s; s.unixMs = kT0 + i * 1000LL; s.focC = 10.0; s.airC = 8.0; b.Push(s);
        }
        CHECK(tf::Assess(b).state == tf::State::Learning);
    }

    // 7. A gap: half an hour of cooling, then the weather goes stale for ten
    //    minutes, then three minutes more. The stretch starts again after the
    //    gap, so the model does not join two different tubes.
    {
        focusenv::History h;
        Cool(h, 20, 20, 8, 0, 30, 7);
        Cool(h, 20, 12, 8, 0, 10, 8, kT0 + 31 * 60000LL, /*withAir*/false);
        Cool(h, 20, 11, 8, 0, 3, 9, kT0 + 42 * 60000LL);
        const auto a = tf::Assess(h);
        CHECK(a.state == tf::State::Learning && a.spanMin < 4);
        // The stretch itself.
        const auto s = tf::Stretch(h.Points());
        CHECK(!s.empty() && s.size() < 25);
    }

    // 8. The panel shows it last, after tube minus air.
    {
        focusenv::History h;
        Cool(h, 20, 20, 8, 0, 30, 10);
        const auto r = focushud::Build(h, nullptr, nullptr, kT0 / 1000 + 1800, "");
        CHECK(!r.panel.lines.empty() && r.panel.lines.back().kind == focushud::Kind::Thermal);
        CHECK(r.thermal.state == tf::State::Cooling);
    }

    // 9. Rounded minutes: to the minute under a quarter of an hour, then to 5.
    {
        CHECK(tf::RoundMinutes(0.2) == 1);
        CHECK(tf::RoundMinutes(7.4) == 7);
        CHECK(tf::RoundMinutes(43) == 45);
        CHECK(tf::RoundMinutes(-3) == 0);
    }

    // 10. The observation record keeps the estimate at a run's start, and
    //     a record without it reads back unknown.
    {
        ObservationRecord r;
        r.file = "Jupiter_1.ser";
        r.thermal = "cooling"; r.mirrorMinusAirC = 3.24; r.thermalReadyMin = 42.4; r.tubeTauMin = 19.96;
        const std::string text = SerializeObservation(r);
        CHECK(text.find("thermal = cooling\n") != std::string::npos);
        CHECK(text.find("mirror_minus_air_c = 3.2\n") != std::string::npos);
        ObservationRecord b; std::string why;
        CHECK(ParseObservation(text, b, &why));
        CHECK(b.thermal == "cooling" && std::fabs(b.mirrorMinusAirC - 3.2) < 1e-9 &&
              std::fabs(b.thermalReadyMin - 42) < 1e-9 && std::fabs(b.tubeTauMin - 20.0) < 1e-9);
        ObservationRecord e; e.file = "x.ser";
        ObservationRecord eb;
        CHECK(ParseObservation(SerializeObservation(e), eb, &why));
        CHECK(eb.thermal.empty() && !ObsKnown(eb.mirrorMinusAirC) && !ObsKnown(eb.thermalReadyMin));
    }

    if (fails) { std::printf("thermal_feed: %d failure(s)\n", fails); return 1; }
    std::printf("thermal_feed: all passed\n");
    return 0;
}
