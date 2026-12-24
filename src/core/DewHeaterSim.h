#pragma once
// ============================================================
// DewHeaterSim.h -- a stand-in Smart DewHeater Controller 2x for the
// emulator and the tests (2026-12-23).
//
// It answers the same AUX frames as the real unit (DewHeaterAux.h),
// echoes each request first the way a shared AUX line does, and has a
// small thermal model so the panel has something honest to draw:
//
//   - the air starts at 4 C, 86 % humidity and cools 0.6 C an hour;
//   - heater 1 has a dew ring of 12 ohm (12 W at 12 V full power) with
//     a thermistor; heater 2 a camera strap of 24 ohm (6 W) with its own
//     thermistor, on a camera body that runs 2 C over the air;
//   - a strap settles at that + 1.1 C per watt with a 90 s time constant;
//   - AUTO here holds the ring at dew point + 1 C + 0.6 C per
//     aggression step. That is this stand-in's own rule, not
//     Celestron's: their regulation is not published.
//
// Time comes from the caller, so the tests can run a night in a loop.
// ============================================================

#include "DewHeaterAux.h"

#include <cmath>
#include <deque>

namespace raduk::core::dew {

class Sim {
public:
    // Magnus formula, over water.
    static double DewPoint(double tC, double rh) {
        rh = std::clamp(rh, 1.0, 100.0);
        const double a = 17.62, b = 243.12;
        const double g = std::log(rh / 100.0) + a * tC / (b + tC);
        return b * g / (a - g);
    }

    explicit Sim(double t0Sec = 0) : m_t(t0Sec), m_t0(t0Sec) {
        for (int i = 0; i < kHeaters; ++i) m_ring[i] = BodyC(i);
    }

    // Faults the tests and the emulator can switch on.
    bool unplugged = false;        // nothing answers
    bool shorted2 = false;         // heater 2's strap is shorted
    bool noAirSensor = false;      // -50 C and 0 %
    double supplyVolts = 12.4;
    int model = 1;                 // 2 = the 4x, which the link refuses

    // Bytes the PC wrote; returns what comes back (echo, then reply).
    std::vector<uint8_t> Exchange(const std::vector<uint8_t>& written, double nowSec) {
        Advance(nowSec);
        std::vector<uint8_t> out;
        if (unplugged) return out;
        m_in.Feed(written);
        Frame f;
        while (m_in.Next(f)) {
            const std::vector<uint8_t> echo = Encode(f);
            out.insert(out.end(), echo.begin(), echo.end());
            if (f.src != kSource) continue;
            std::vector<uint8_t> data;
            if (!Answer(f, data)) continue;
            Frame r;
            r.src = f.dst; r.dst = f.src; r.cmd = f.cmd; r.data = std::move(data);
            const std::vector<uint8_t> b = Encode(r);
            out.insert(out.end(), b.begin(), b.end());
        }
        return out;
    }

    double AirC() const { return 4.0 - 0.6 * ((m_t - m_t0) / 3600.0); }
    double Humidity() const { return 86.0; }
    double RingC(int i) const { return m_ring[i]; }
    int Level(int i) const { return m_level[i]; }
    bool Auto(int i) const { return m_auto[i]; }
    bool Out12() const { return m_out12; }

private:
    static constexpr double kRingOhms = 12.0;
    static constexpr double kCameraOhms = 24.0;
    static constexpr double kCameraOverAirC = 2.0;
    static constexpr double kCPerWatt = 1.1;
    static constexpr double kTauSec = 90.0;

    double Watts(int i) const {
        const double v = supplyVolts * m_level[i] / 255.0;
        return v * v / (i == 0 ? kRingOhms : kCameraOhms);
    }
    double BodyC(int i) const { return AirC() + (i == 1 ? kCameraOverAirC : 0.0); }
    double Target(int i) const {
        return DewPoint(AirC(), Humidity()) + 1.0 + 0.6 * m_aggr[i];
    }
    void Advance(double now) {
        double dt = now - m_t;
        if (dt <= 0) return;
        while (dt > 0) {
            const double step = std::min(dt, 5.0);
            m_t += step; dt -= step;
            for (int i = 0; i < kHeaters; ++i) {
                if (m_auto[i]) {
                    const double err = Target(i) - m_ring[i];
                    m_level[i] = (int)std::clamp(std::lround(err * 60.0 + 40.0), 0L, 255L);
                }
                const double eq = BodyC(i) + kCPerWatt * Watts(i);
                m_ring[i] += (eq - m_ring[i]) * (1.0 - std::exp(-step / kTauSec));
            }
        }
    }
    static void Put16(std::vector<uint8_t>& d, double v) {
        const int x = (int)std::lround(std::clamp(v, 0.0, 65535.0));
        d.push_back((uint8_t)(x >> 8)); d.push_back((uint8_t)x);
    }
    static void Put32(std::vector<uint8_t>& d, double v) {
        const uint32_t x = (uint32_t)(int32_t)std::lround(v);
        d.push_back((uint8_t)(x >> 24)); d.push_back((uint8_t)(x >> 16));
        d.push_back((uint8_t)(x >> 8)); d.push_back((uint8_t)x);
    }
    bool Answer(const Frame& f, std::vector<uint8_t>& d) {
        const Cmd c = (Cmd)f.cmd;
        if (f.dst == kIdentity) {
            if (c == Cmd::GetVersion) { d = { 1, 1, 0x04, 0xF6 }; return true; }   // 1.1.1270
            if (c == Cmd::GetModel) { d = { (uint8_t)model }; return true; }
            return false;
        }
        if (f.dst != kPorts) return false;
        const int idx = f.data.empty() ? -1 : f.data[0];
        switch (c) {
            case Cmd::GetNumberOfPorts: d = { 3 }; return true;
            case Cmd::GetPortInfo: {
                static const uint8_t layout[3] = { 0x01, 0x02, 0x11 };
                if (idx < 0 || idx > 2) return false;
                d = { layout[idx] };
                d.push_back(idx == 2 ? (m_out12 ? 1 : 0) : 1);
                d.push_back(0);
                Put16(d, idx == 2 ? (m_out12 ? 150.0 : 0.0) : Watts(idx) * 100.0);   // a 1.5 W fan on 12 V
                Put16(d, supplyVolts * 1000.0 - (m_out12 ? 60.0 : 0.0));
                return true;
            }
            case Cmd::GetDhPortInfo: {
                if (idx < 0 || idx >= kHeaters) return false;
                d = { (uint8_t)(idx + 1) };
                d.push_back(idx == 1 && shorted2 ? 0xFF : m_auto[idx] ? 1 : 0);
                d.push_back((uint8_t)m_level[idx]);
                Put16(d, Watts(idx) * 100.0);
                d.push_back((uint8_t)m_aggr[idx]);
                Put32(d, m_ring[idx] * 1000.0);   // both straps have a thermistor
                return true;
            }
            case Cmd::GetEnvironment: {
                if (noAirSensor) { Put32(d, -50000); Put32(d, -50000); d.push_back(0); return true; }
                Put32(d, AirC() * 1000.0);
                Put32(d, DewPoint(AirC(), Humidity()) * 1000.0);
                d.push_back((uint8_t)std::lround(Humidity()));
                return true;
            }
            case Cmd::GetInputPower: {
                double w = (m_out12 ? 1.5 : 0.0) + 0.6;   // the controller itself
                for (int i = 0; i < kHeaters; ++i) w += Watts(i);
                Put16(d, supplyVolts * 1000.0);
                Put16(d, w / supplyVolts * 1000.0);
                d.push_back(0);
                d.push_back(0);
                return true;
            }
            case Cmd::DhEnableManual:
                if (idx < 0 || idx >= kHeaters || f.data.size() < 2) return false;
                m_auto[idx] = false; m_level[idx] = f.data[1];
                return true;   // an empty acknowledgement
            case Cmd::DhEnableAuto:
                if (idx < 0 || idx >= kHeaters || f.data.size() < 2) return false;
                m_auto[idx] = true; m_aggr[idx] = f.data[1];
                return true;
            case Cmd::SetPortEnabled:
                if (idx != kPowerPortIndex || f.data.size() < 2) return false;
                m_out12 = f.data[1] != 0;
                return true;
            default:
                return false;
        }
    }

    double m_t = 0;
    double m_t0 = 0;   // when the night began: the air cools from here
    Deframer m_in;
    double m_ring[kHeaters] = {};
    int m_level[kHeaters] = { 0, 0 };
    bool m_auto[kHeaters] = { false, false };
    int m_aggr[kHeaters] = { 5, 5 };
    bool m_out12 = false;
};

} // namespace raduk::core::dew
