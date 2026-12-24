#pragma once
// ============================================================
// DewHeaterAux.h -- the Celestron Smart DewHeater Controller 2x on its
// own USB-C port (2026-12-23, the owner: "build a heater control panel
// into the tabs ... it needs to control this, which will have a dew
// ring").
//
// The controller speaks Celestron's AUX protocol over USB serial,
// 115200 8N1, no handshaking. Celestron does not publish it; what is
// here comes from community work that was checked on a real 2x
// (AlpacaBridge's Celestron dew heater driver, firmware 1.1.1270, and
// the platini2/celestron-aux toolkit). The byte layouts are theirs;
// that RadukCapture drives a real one correctly is clear-night item
// 172 until the owner's own unit has answered.
//
//   frame   3B | len | src | dst | cmd | data... | sum
//           len counts src, dst, cmd and data; sum is the two's
//           complement of len..last data byte.
//   PC      0x21 (source)
//   0xBB    identity: GET_VERSION 0xFE, GET_MODEL 0x05 (model 1 = 2x)
//   0x17    ports: 0 and 1 are the heaters, 2 the switched 12 V jack
//
// A reply swaps the addresses (src = the device, dst = 0x21) and keeps
// the command, so a request that echoes back is never taken for its own
// answer. Multi-byte values are big-endian.
//
// Pure: no Windows, no threads. DewHeaterLink.h does the talking,
// DewHeaterSim.h is the stand-in the emulator and the tests talk to.
// ============================================================

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core::dew {

// UNVERIFIED(item 173): the owner's own 2x answers on these addresses and commands, and obeys OFF, MANUAL, AUTO and 12 V
inline constexpr uint8_t kStart    = 0x3B;
inline constexpr uint8_t kSource   = 0x21;   // the PC
inline constexpr uint8_t kPorts    = 0x17;   // heaters and the 12 V jack
inline constexpr uint8_t kIdentity = 0xBB;   // version and model
inline constexpr int     kHeaters  = 2;
inline constexpr uint8_t kPowerPortIndex = 2;
inline constexpr int     kBaud     = 115200;
inline constexpr size_t  kMaxFrame = 32;
inline constexpr int     kMaxAggression = 10;
// USB id the 2x enumerates with (shared with Celestron's CGX mounts, so
// the model reply, not the id, says what answered).
inline constexpr uint16_t kUsbVid = 0x15A2, kUsbPid = 0xA50F;

enum class Cmd : uint8_t {
    GetInputPower    = 0x00,
    GetModel         = 0x05,
    GetNumberOfPorts = 0x10,
    GetPortInfo      = 0x11,
    GetDhPortInfo    = 0x12,
    SetPortEnabled   = 0x14,
    DhEnableAuto     = 0x16,
    DhEnableManual   = 0x17,
    GetEnvironment   = 0x18,
    GetVersion       = 0xFE,
};

struct Frame {
    uint8_t src = 0, dst = 0, cmd = 0;
    std::vector<uint8_t> data;
};

// Two's complement of the sum of len..last data byte.
inline uint8_t Checksum(const uint8_t* p, size_t n) {
    unsigned s = 0;
    for (size_t i = 0; i < n; ++i) s += p[i];
    return (uint8_t)(0u - s);
}

inline std::vector<uint8_t> Encode(const Frame& f) {
    std::vector<uint8_t> b;
    b.reserve(6 + f.data.size());
    b.push_back(kStart);
    b.push_back((uint8_t)(3 + f.data.size()));
    b.push_back(f.src);
    b.push_back(f.dst);
    b.push_back(f.cmd);
    b.insert(b.end(), f.data.begin(), f.data.end());
    b.push_back(Checksum(b.data() + 1, b.size() - 1));
    return b;
}
inline std::vector<uint8_t> Request(uint8_t dst, Cmd c, std::vector<uint8_t> data = {}) {
    Frame f;
    f.src = kSource; f.dst = dst; f.cmd = (uint8_t)c; f.data = std::move(data);
    return Encode(f);
}

// Bytes in, whole frames out. A byte that is not a start, or a frame
// whose sum is wrong, costs one byte and the hunt starts again, so line
// noise or a half frame from before a reconnect cannot wedge it.
class Deframer {
public:
    void Feed(const uint8_t* p, size_t n) { m_buf.insert(m_buf.end(), p, p + n); }
    void Feed(const std::vector<uint8_t>& v) { Feed(v.data(), v.size()); }
    bool Next(Frame& out) {
        for (;;) {
            size_t i = 0;
            while (i < m_buf.size() && m_buf[i] != kStart) ++i;
            if (i) { m_buf.erase(m_buf.begin(), m_buf.begin() + (long)i); m_dropped += i; }
            if (m_buf.size() < 2) return false;
            const size_t len = m_buf[1];
            // An AUX frame is 32 bytes at most: a stray start byte read as a
            // length of 59 would otherwise stall the hunt for 62 bytes.
            if (len < 3 || len + 3 > kMaxFrame) { Drop1(); continue; }
            if (m_buf.size() < len + 3) return false;
            if (Checksum(m_buf.data() + 1, len + 1) != m_buf[len + 2]) { Drop1(); continue; }
            out.src = m_buf[2]; out.dst = m_buf[3]; out.cmd = m_buf[4];
            out.data.assign(m_buf.begin() + 5, m_buf.begin() + 2 + (long)len);
            m_buf.erase(m_buf.begin(), m_buf.begin() + 3 + (long)len);
            return true;
        }
    }
    void Clear() { m_buf.clear(); }
    size_t Dropped() const { return m_dropped; }
private:
    void Drop1() { m_buf.erase(m_buf.begin()); ++m_dropped; }
    std::vector<uint8_t> m_buf;
    size_t m_dropped = 0;
};

// The heater level is 0..255 on the wire; the panel speaks percent.
inline int LevelFromPercent(int pct) {
    pct = std::clamp(pct, 0, 100);
    return (pct * 255 * 2 + 100) / 200;
}
inline int PercentFromLevel(int level) {
    level = std::clamp(level, 0, 255);
    return (level * 100 * 2 + 255) / 510;
}

inline uint16_t U16(const std::vector<uint8_t>& p, size_t i) {
    return (uint16_t)((p[i] << 8) | p[i + 1]);
}
inline int32_t S32(const std::vector<uint8_t>& p, size_t i) {
    return (int32_t)(((uint32_t)p[i] << 24) | ((uint32_t)p[i + 1] << 16) |
                     ((uint32_t)p[i + 2] << 8) | (uint32_t)p[i + 3]);
}

enum class Mode { Manual, Auto, Shorted };

// GET_DH_PORT_INFO (0x12) [heater]: 6 bytes, or 10 when a ring
// thermistor is plugged in.
struct Heater {
    bool valid = false;
    int number = 0;
    Mode mode = Mode::Manual;
    int level = 0;            // 0..255
    double watts = 0;
    int aggression = 0;       // 1..10 in AUTO
    bool haveRing = false;    // a thermistor on the strap
    double ringC = 0;
    int Percent() const { return PercentFromLevel(level); }
    bool Off() const { return mode == Mode::Manual && level == 0; }
};
inline Heater DecodeHeater(const std::vector<uint8_t>& p) {
    Heater h;
    if (p.size() < 6) return h;
    h.valid = true;
    h.number = p[0];
    h.mode = p[1] == 0xFF ? Mode::Shorted : p[1] == 1 ? Mode::Auto : Mode::Manual;
    h.level = p[2];
    h.watts = U16(p, 3) / 100.0;
    h.aggression = p[5];
    if (p.size() >= 10) {
        h.ringC = S32(p, 6) / 1000.0;
        // A thermistor that is not there reads as nonsense; past these
        // limits it is not a dew ring on a telescope.
        h.haveRing = h.ringC > -60.0 && h.ringC < 150.0;
    }
    return h;
}

// GET_PORT_INFO (0x11) [2]: the switched 12 V jack, 7 bytes.
struct PowerPort {
    bool valid = false;
    bool enabled = false;
    bool shorted = false;
    double watts = 0;
    double volts = 0;
};
inline PowerPort DecodePowerPort(const std::vector<uint8_t>& p) {
    PowerPort o;
    if (p.size() < 7) return o;
    o.valid = true;
    o.enabled = p[1] != 0;
    o.shorted = p[2] != 0;
    o.watts = U16(p, 3) / 100.0;
    o.volts = U16(p, 5) / 1000.0;
    return o;
}

// GET_ENVIRONMENT (0x18): the controller's own air sensor, 9 bytes.
// With no sensor fitted it reports exactly -50 C and 0 %.
struct Environment {
    bool valid = false;
    double ambientC = 0;
    double dewPointC = 0;
    int humidity = 0;
};
inline Environment DecodeEnvironment(const std::vector<uint8_t>& p) {
    Environment e;
    if (p.size() < 9) return e;
    e.ambientC = S32(p, 0) / 1000.0;
    e.dewPointC = S32(p, 4) / 1000.0;
    e.humidity = p[8];
    e.valid = !(e.ambientC == -50.0 && e.humidity == 0);
    return e;
}

// GET_INPUT_POWER (0x00): what the supply delivers, 6 bytes.
struct InputPower {
    bool valid = false;
    double volts = 0;
    double amps = 0;
    int voltageStatus = 0;    // meaning not published; logged, not shown
    bool overCurrent = false;
};
inline InputPower DecodeInputPower(const std::vector<uint8_t>& p) {
    InputPower in;
    if (p.size() < 6) return in;
    in.valid = true;
    in.volts = U16(p, 0) / 1000.0;
    in.amps = U16(p, 2) / 1000.0;
    in.voltageStatus = (int8_t)p[4];
    in.overCurrent = p[5] != 0;
    return in;
}

// GET_VERSION (0xFE) at 0xBB: major.minor, .build when it is sent.
inline std::string DecodeVersion(const std::vector<uint8_t>& p) {
    if (p.size() < 2) return {};
    char b[32];
    if (p.size() >= 4) snprintf(b, sizeof b, "%d.%d.%d", p[0], p[1], (int)U16(p, 2));
    else snprintf(b, sizeof b, "%d.%d", p[0], p[1]);
    return b;
}

// What the panel asks for. OFF is MANUAL at 0: AUTO at aggression 0
// keeps heating (about 18 W, seen on hardware by AlpacaBridge), so it
// is never how a heater is turned off.
struct Command {
    enum class Kind { Off, Manual, Auto, Out12 } kind = Kind::Off;
    int heater = 0;           // 0 or 1; unused for Out12
    int value = 0;            // percent for Manual, 1..10 for Auto, 0/1 for Out12
};
inline std::vector<std::vector<uint8_t>> Frames(const Command& c) {
    const uint8_t h = (uint8_t)std::clamp(c.heater, 0, kHeaters - 1);
    switch (c.kind) {
        case Command::Kind::Off:
            return { Request(kPorts, Cmd::DhEnableManual, { h, 0 }) };
        case Command::Kind::Manual:
            return { Request(kPorts, Cmd::DhEnableManual, { h, (uint8_t)LevelFromPercent(c.value) }) };
        case Command::Kind::Auto:
            return { Request(kPorts, Cmd::DhEnableAuto,
                             { h, (uint8_t)std::clamp(c.value, 1, kMaxAggression) }) };
        case Command::Kind::Out12:
            return { Request(kPorts, Cmd::SetPortEnabled, { kPowerPortIndex, (uint8_t)(c.value ? 1 : 0) }) };
    }
    return {};
}
inline std::string Describe(const Command& c) {
    char b[64];
    switch (c.kind) {
        case Command::Kind::Off:    snprintf(b, sizeof b, "heater %d OFF", c.heater + 1); break;
        case Command::Kind::Manual: snprintf(b, sizeof b, "heater %d MANUAL %d %%", c.heater + 1, std::clamp(c.value, 0, 100)); break;
        case Command::Kind::Auto:   snprintf(b, sizeof b, "heater %d AUTO %d", c.heater + 1, std::clamp(c.value, 1, kMaxAggression)); break;
        case Command::Kind::Out12:  snprintf(b, sizeof b, "12 V output %s", c.value ? "ON" : "OFF"); break;
    }
    return b;
}

// Everything one poll learned, plus the link's own state.
struct Snapshot {
    enum class Link { Searching, Connected, Lost, Refused } link = Link::Searching;
    std::string port;         // "COM7"
    std::string firmware;     // "1.1.1270"
    std::string why;          // what the last search or fault found
    Heater heater[kHeaters];
    PowerPort out12;
    Environment env;
    InputPower input;
    uint64_t polls = 0;       // completed polls since connect
    bool emulator = false;
    bool Connected() const { return link == Link::Connected; }
};

} // namespace raduk::core::dew
