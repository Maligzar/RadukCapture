#pragma once
// ============================================================
// DewView.h -- what the DEW tab draws, from one DewHeaterAux.h
// Snapshot (2026-12-23).
//
// The picture is the temperatures on one strip: the dew point, the air
// and each dew ring, with the strip coloured red below the dew point,
// amber within kNearDewC above it and green past that. A ring in the
// green is keeping the glass dry. Under it, each heater's power as a
// bar with its watts, then the supply and the 12 V jack.
//
// Advice is one line and only ever says what to do with this
// controller: raise the power, switch to AUTO, check a strap. If nothing
// needs doing it is empty.
// ============================================================

#include "DewHeaterAux.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace raduk::core::dew {

inline constexpr double kNearDewC  = 2.0;    // amber: glass this close to the dew point mists soon
inline constexpr double kLowVolts  = 11.5;   // amber supply
inline constexpr double kBadVolts  = 11.0;   // red supply: heaters weaken, the controller may cut out

enum class Tone { Good, Caution, Bad, Dim };

inline std::string Deg(double c) {
    char b[24];
    snprintf(b, sizeof b, "%.1f \xC2\xB0" "C", c);
    return b;
}

struct HeaterView {
    bool present = false;          // the controller answered for it
    bool off = true;
    Mode mode = Mode::Manual;
    int percent = 0;               // 0..100
    int aggression = 0;
    double watts = 0;
    bool haveRing = false;
    double ringC = 0;
    double marginC = 0;            // ring - dew point, when both are known
    bool haveMargin = false;
    Tone tone = Tone::Dim;
    std::string modeText;          // "OFF", "MANUAL 40 %", "AUTO 5", "SHORTED"
    std::string text;              // "ring 6.2 °C, 4.6 °C above the dew point"
    bool operator==(const HeaterView& o) const {
        return present == o.present && off == o.off && mode == o.mode && percent == o.percent &&
               aggression == o.aggression && std::lround(watts * 10) == std::lround(o.watts * 10) &&
               haveRing == o.haveRing && std::lround(ringC * 10) == std::lround(o.ringC * 10) &&
               tone == o.tone && modeText == o.modeText && text == o.text;
    }
};

struct Picture {
    bool connected = false;
    bool emulator = false;
    Tone linkTone = Tone::Dim;
    std::string linkText;          // "COM7 · firmware 1.1.1270" or why not
    bool haveEnv = false;
    double airC = 0, dewC = 0;
    int humidity = 0;
    Tone envTone = Tone::Dim;
    std::string envText;           // "air 3.8 °C · 86 % · dew point 1.6 °C"
    HeaterView heater[kHeaters];
    bool out12On = false;
    bool haveOut12 = false;
    std::string out12Text;         // "12 V output ON · 1.5 W"
    Tone supplyTone = Tone::Dim;
    std::string supplyText;        // "supply 12.4 V · 1.02 A"
    Tone adviceTone = Tone::Dim;
    std::string advice;
    // The strip's range, chosen so every mark fits with room each side.
    double stripLoC = 0, stripHiC = 10;

    bool operator==(const Picture& o) const {
        for (int i = 0; i < kHeaters; ++i) if (!(heater[i] == o.heater[i])) return false;
        return connected == o.connected && linkText == o.linkText && envText == o.envText &&
               envTone == o.envTone && out12On == o.out12On && out12Text == o.out12Text &&
               supplyText == o.supplyText && supplyTone == o.supplyTone &&
               advice == o.advice && adviceTone == o.adviceTone &&
               stripLoC == o.stripLoC && stripHiC == o.stripHiC;
    }
    bool operator!=(const Picture& o) const { return !(*this == o); }
};

inline Picture Build(const Snapshot& s) {
    Picture p;
    p.connected = s.Connected();
    p.emulator = s.emulator;
    char b[160];
    if (p.connected) {
        p.linkTone = Tone::Good;
        snprintf(b, sizeof b, "%s \xC2\xB7 firmware %s%s", s.port.c_str(),
                 s.firmware.empty() ? "?" : s.firmware.c_str(), s.emulator ? " \xC2\xB7 emulator stand-in" : "");
        p.linkText = b;
    } else {
        p.linkTone = s.link == Snapshot::Link::Searching ? Tone::Dim : Tone::Bad;
        const char* head = s.link == Snapshot::Link::Lost ? "lost: "
                         : s.link == Snapshot::Link::Refused ? "refused: " : "not found: ";
        p.linkText = head + (s.why.empty() ? std::string("looking...") : s.why);
        p.advice = s.link == Snapshot::Link::Lost
            ? "The controller keeps heating on its last settings. Check its USB-C cable."
            : std::string();
        p.adviceTone = p.advice.empty() ? Tone::Dim : Tone::Caution;
        return p;
    }

    // The air.
    p.haveEnv = s.env.valid;
    if (p.haveEnv) {
        p.airC = s.env.ambientC; p.dewC = s.env.dewPointC; p.humidity = s.env.humidity;
        const double spread = p.airC - p.dewC;
        p.envTone = spread < kNearDewC ? Tone::Bad : spread < 2 * kNearDewC ? Tone::Caution : Tone::Good;
        snprintf(b, sizeof b, "air %s \xC2\xB7 %d %% humidity \xC2\xB7 dew point %s",
                 Deg(p.airC).c_str(), p.humidity, Deg(p.dewC).c_str());
        p.envText = b;
    } else {
        p.envTone = Tone::Dim;
        p.envText = "no air sensor reading: the strip has no dew point to measure against";
    }

    double lo = p.haveEnv ? std::min(p.airC, p.dewC) : 0, hi = p.haveEnv ? std::max(p.airC, p.dewC) : 10;
    bool any = p.haveEnv;
    int worst = -1; double worstMargin = 1e9;
    for (int i = 0; i < kHeaters; ++i) {
        const Heater& h = s.heater[i];
        HeaterView& v = p.heater[i];
        v.present = h.valid;
        if (!h.valid) { v.modeText = "no answer"; v.text = "the controller did not report this port"; continue; }
        v.mode = h.mode; v.percent = h.Percent(); v.aggression = h.aggression; v.watts = h.watts;
        v.off = h.Off();
        v.haveRing = h.haveRing; v.ringC = h.ringC;
        if (h.mode == Mode::Shorted) v.modeText = "SHORTED";
        else if (h.mode == Mode::Auto) { snprintf(b, sizeof b, "AUTO %d", h.aggression); v.modeText = b; }
        else if (v.off) v.modeText = "OFF";
        else { snprintf(b, sizeof b, "MANUAL %d %%", v.percent); v.modeText = b; }

        if (h.mode == Mode::Shorted) {
            v.tone = Tone::Bad;
            v.text = "the strap or its cable is shorted";
        } else if (v.haveRing && p.haveEnv) {
            v.haveMargin = true;
            v.marginC = v.ringC - p.dewC;
            v.tone = v.marginC < 0 ? Tone::Bad : v.marginC < kNearDewC ? Tone::Caution : Tone::Good;
            snprintf(b, sizeof b, "ring %s, %.1f \xC2\xB0" "C %s the dew point", Deg(v.ringC).c_str(),
                     std::fabs(v.marginC), v.marginC >= 0 ? "above" : "below");
            v.text = b;
            if (v.marginC < worstMargin) { worstMargin = v.marginC; worst = i; }
        } else if (v.haveRing) {
            v.tone = Tone::Dim;
            v.text = "ring " + Deg(v.ringC);
        } else if (h.watts < 0.05 && !v.off) {
            v.tone = Tone::Caution;
            v.text = "drawing no power: nothing plugged in?";
        } else {
            v.tone = Tone::Dim;
            v.text = v.off ? "nothing plugged in, or off" : "no ring thermistor plugged in";
        }
        if (v.haveRing) { lo = any ? std::min(lo, v.ringC) : v.ringC; hi = any ? std::max(hi, v.ringC) : v.ringC; any = true; }
    }
    // Round the strip to whole degrees with 2 C each side, at least 10 C wide.
    p.stripLoC = std::floor(lo - 2.0);
    p.stripHiC = std::ceil(hi + 2.0);
    if (p.stripHiC - p.stripLoC < 10) p.stripHiC = p.stripLoC + 10;

    // The 12 V jack and the supply.
    p.haveOut12 = s.out12.valid;
    p.out12On = s.out12.valid && s.out12.enabled;
    if (s.out12.valid) {
        if (s.out12.shorted) snprintf(b, sizeof b, "12 V output SHORTED");
        else if (p.out12On) snprintf(b, sizeof b, "12 V output ON \xC2\xB7 %.1f W", s.out12.watts);
        else snprintf(b, sizeof b, "12 V output OFF");
        p.out12Text = b;
    }
    if (s.input.valid) {
        p.supplyTone = s.input.overCurrent || s.input.volts < kBadVolts ? Tone::Bad
                     : s.input.volts < kLowVolts ? Tone::Caution : Tone::Good;
        snprintf(b, sizeof b, "supply %.2f V \xC2\xB7 %.2f A%s", s.input.volts, s.input.amps,
                 s.input.overCurrent ? " \xC2\xB7 OVER CURRENT" : "");
        p.supplyText = b;
    }

    // One thing to do, the most urgent first.
    auto say = [&](Tone t, const std::string& a) { if (p.advice.empty()) { p.adviceTone = t; p.advice = a; } };
    if (s.input.valid && s.input.overCurrent)
        say(Tone::Bad, "Over current: the controller has cut power. Unplug the straps and check each one.");
    for (int i = 0; i < kHeaters; ++i)
        if (p.heater[i].present && p.heater[i].mode == Mode::Shorted) {
            snprintf(b, sizeof b, "Heater %d is shorted: unplug its strap and check the cable.", i + 1);
            say(Tone::Bad, b);
        }
    if (s.input.valid && s.input.volts < kBadVolts) {
        snprintf(b, sizeof b, "The supply is at %.1f V: the heaters are weak and the controller may cut out. "
                              "Charge or change the battery.", s.input.volts);
        say(Tone::Bad, b);
    }
    if (worst >= 0 && worstMargin < kNearDewC) {
        const HeaterView& v = p.heater[worst];
        if (v.mode == Mode::Auto && v.aggression < kMaxAggression)
            snprintf(b, sizeof b, "Heater %d's ring is %.1f \xC2\xB0" "C from the dew point: raise AUTO above %d.",
                     worst + 1, v.marginC, v.aggression);
        else if (v.mode == Mode::Auto)
            snprintf(b, sizeof b, "Heater %d is at AUTO %d and still %.1f \xC2\xB0" "C from the dew point: "
                     "the strap is too weak for tonight, or loose on the tube.", worst + 1, v.aggression, v.marginC);
        else if (v.off)
            snprintf(b, sizeof b, "Heater %d is off and its ring is %.1f \xC2\xB0" "C from the dew point: "
                     "press AUTO.", worst + 1, v.marginC);
        else
            snprintf(b, sizeof b, "Heater %d's ring is %.1f \xC2\xB0" "C from the dew point: raise POWER "
                     "above %d %%, or press AUTO.", worst + 1, v.marginC, v.percent);
        say(worstMargin < 0 ? Tone::Bad : Tone::Caution, b);
    }
    if (p.haveEnv && p.airC - p.dewC < kNearDewC) {
        bool allOff = true;
        for (int i = 0; i < kHeaters; ++i) if (p.heater[i].present && !p.heater[i].off) allOff = false;
        if (allOff) say(Tone::Caution, "The air is within 2 \xC2\xB0" "C of the dew point and every heater is off: press AUTO on the dew ring's heater.");
    }
    if (s.input.valid && s.input.volts < kLowVolts) {
        snprintf(b, sizeof b, "The supply is at %.1f V and falling below what the heaters want.", s.input.volts);
        say(Tone::Caution, b);
    }
    return p;
}

} // namespace raduk::core::dew
