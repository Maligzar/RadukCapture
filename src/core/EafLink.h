#pragma once
// ============================================================
//  EafLink.h -- phase 222: the EAF on Bluetooth while its cable is out
//
//  The owner, 2026-12-24: "the EAF has Bluetooth capability. I want the
//  bluetooth to pickup when I disconnect the hardware and then to switch
//  back to the hardware when I reconnect".
//
//  The EAF SDK (1.7.7, in external/EAF_SDK) connects to an EAF by its
//  Bluetooth name (EAFBLEScan, EAFBLEConnect) and then answers on the
//  returned id with the same calls as on USB: EAFMove, EAFGetPosition,
//  EAFIsMoving. The name can only be read over USB (EAFGetBLEName), so it
//  is read and remembered whenever the EAF opens on USB. An EAF with a
//  battery keeps running, and keeps its step count, with the cable out.
//
//  What this header decides, with no Windows and no SDK, so
//  tests/eaf_bluetooth.cpp reaches all of it:
//
//   - EafBleRecord: the remembered name (and address), one small file.
//   - PickBleDevice: which device a scan found is ours.
//   - FindEafLink: after the USB link is lost, USB first (the same EAF,
//     by serial), then Bluetooth, through IEafLinkPort, which the EAF
//     wrapper implements with SDK calls and the test with a fake.
//   - EafBleRetry: a Bluetooth try takes seconds (a 3 s scan, then the
//     connect), so it runs off the UI thread and is not repeated every
//     3 s like a USB re-open: 10 s, 20 s, 40 s, then once a minute.
//   - EafUsbReturn: while on Bluetooth, look for the cable every 5 s;
//     switch back once it has been seen twice running, and never while
//     the motor moves or autofocus runs.
//
//  Neither switch moves the motor. The EAF keeps its own step count, and
//  the wrapper checks the number against the record on every open, as on
//  any reconnect (FocuserTrust.h, phase 157.0e).
// ============================================================

#include <cctype>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace raduk::core {

// UNVERIFIED(item 183): written from the SDK header alone; no EAF has yet
// been driven over Bluetooth by this app. Whether a connect needs EAFBLEPair,
// whether USB can be probed while Bluetooth is connected, and the battery
// fields' units are for the first test with the real EAF.
enum class EafLinkKind { None, Usb, Bluetooth };

inline const char* EafLinkName(EafLinkKind k) {
    return k == EafLinkKind::Usb ? "USB" : k == EafLinkKind::Bluetooth ? "Bluetooth" : "none";
}

// The EAF's Bluetooth name, read over USB, and the address a scan found
// it at. data\eaf_bluetooth.ini, two lines.
struct EafBleRecord {
    std::string name;
    std::string address;

    bool Known() const { return !name.empty(); }

    static EafBleRecord Load(const std::string& path) {
        EafBleRecord r;
        std::ifstream f(path);
        std::string line;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("Name=", 0) == 0)    r.name = line.substr(5);
            if (line.rfind("Address=", 0) == 0) r.address = line.substr(8);
        }
        return r;
    }
    bool Save(const std::string& path) const {
        if (path.empty()) return false;
        std::ofstream f(path, std::ios::trunc);
        if (!f) return false;
        f << "# Phase 222: the EAF's Bluetooth name, read over USB, for when its cable is out\n";
        f << "Name=" << name << "\n";
        f << "Address=" << address << "\n";
        return (bool)f;
    }
};

struct BleSeen {
    std::string name;
    std::string address;
    int         rssi = 0;
};

inline bool StartsWithEaf(const std::string& s) {
    return s.size() >= 3 && std::toupper((unsigned char)s[0]) == 'E' &&
           std::toupper((unsigned char)s[1]) == 'A' && std::toupper((unsigned char)s[2]) == 'F';
}

// Ours: the remembered name, else the remembered address. With no record
// (the EAF never opened on USB here), the only EAF in range; two or more
// with no record and none is chosen, rather than moving someone else's.
inline int PickBleDevice(const std::vector<BleSeen>& seen, const EafBleRecord& rec) {
    if (rec.Known()) {
        for (size_t i = 0; i < seen.size(); ++i)
            if (seen[i].name == rec.name) return (int)i;
        if (!rec.address.empty())
            for (size_t i = 0; i < seen.size(); ++i)
                if (seen[i].address == rec.address) return (int)i;
        return -1;
    }
    int found = -1;
    for (size_t i = 0; i < seen.size(); ++i)
        if (StartsWithEaf(seen[i].name)) {
            if (found >= 0) return -1;
            found = (int)i;
        }
    return found;
}

// The SDK's part, one call per step.
struct IEafLinkPort {
    virtual ~IEafLinkPort() = default;
    // The same EAF on USB (by serial; any EAF when serial is empty): its id.
    virtual bool UsbFind(const std::string& serial, int& id) = 0;
    virtual std::vector<BleSeen> BleScan(int durationMs) = 0;
    // Connect (and pair, if it asks to be); the id to talk to it on.
    virtual bool BleConnect(const BleSeen& dev, int& id, std::string& why) = 0;
};

struct EafLinkFound {
    EafLinkKind kind = EafLinkKind::None;
    int         id = -1;
    BleSeen     dev;         // for Bluetooth: the device connected to
    std::string why;         // when none: what was tried
};

constexpr int kEafBleScanMs = 3000;

// USB first; then, when allowed, Bluetooth. Nothing here moves anything.
inline EafLinkFound FindEafLink(IEafLinkPort& port, const std::string& serial,
                                bool tryBluetooth, const EafBleRecord& rec) {
    EafLinkFound f;
    int id = -1;
    if (port.UsbFind(serial, id)) { f.kind = EafLinkKind::Usb; f.id = id; return f; }
    if (!tryBluetooth) { f.why = "not on USB"; return f; }
    const auto seen = port.BleScan(kEafBleScanMs);
    const int pick = PickBleDevice(seen, rec);
    if (pick < 0) {
        char b[160];
        if (rec.Known())
            std::snprintf(b, sizeof b, "not on USB, and \"%s\" not found by a Bluetooth scan (%d device(s) seen)",
                          rec.name.c_str(), (int)seen.size());
        else
            std::snprintf(b, sizeof b, "not on USB, and no single EAF found by a Bluetooth scan (%d device(s) seen)",
                          (int)seen.size());
        f.why = b;
        return f;
    }
    std::string why;
    if (!port.BleConnect(seen[pick], id, why)) {
        f.why = "not on USB; Bluetooth to \"" + seen[pick].name + "\" failed" + (why.empty() ? "" : ": " + why);
        return f;
    }
    f.kind = EafLinkKind::Bluetooth;
    f.id = id;
    f.dev = seen[pick];
    return f;
}

// When the next Bluetooth try may start, after a failed one.
class EafBleRetry {
public:
    static constexpr long long kFirstGapMs = 10000;
    static constexpr long long kCapMs = 60000;
    bool Due(long long nowMs) const { return m_fails == 0 || nowMs >= m_nextMs; }
    void Failed(long long nowMs) {
        long long gap = kFirstGapMs;
        for (int i = 0; i < m_fails && gap < kCapMs; ++i) gap *= 2;
        if (gap > kCapMs) gap = kCapMs;
        ++m_fails;
        m_nextMs = nowMs + gap;
    }
    void Reset() { m_fails = 0; m_nextMs = 0; }
    int Fails() const { return m_fails; }
    long long WaitMs(long long nowMs) const { return m_nextMs > nowMs ? m_nextMs - nowMs : 0; }
private:
    int       m_fails = 0;
    long long m_nextMs = 0;
};

// While on Bluetooth: is the cable back, and may the link switch now?
class EafUsbReturn {
public:
    static constexpr long long kCheckEveryMs = 5000;
    static constexpr int kSeenNeeded = 2;   // a cable half in enumerates and drops
    bool CheckDue(long long nowMs) const { return m_lastMs < 0 || nowMs - m_lastMs >= kCheckEveryMs; }
    void Checked(long long nowMs, bool usbPresent) {
        m_lastMs = nowMs;
        m_seen = usbPresent ? m_seen + 1 : 0;
    }
    bool Ready(bool moving, bool autofocusBusy) const {
        return m_seen >= kSeenNeeded && !moving && !autofocusBusy;
    }
    void Reset() { m_lastMs = -1; m_seen = 0; }
    int Seen() const { return m_seen; }
private:
    long long m_lastMs = -1;
    int       m_seen = 0;
};

// ── The battery (the owner, 2026-12-24: "report the EAF's battery charge
// level ... so I know when to plug it in") ──
//
// EAFGetBatteryInfo gives the charge in percent (battery_percentage), with
// voltage, charge and discharge current, temperature, health and cycles in
// units the SDK header does not state. Only the percentage is shown; the
// rest goes to the log as the SDK gives it. Nothing is estimated: no
// reading, no figure.
constexpr int kEafBatteryLowPct  = 25;   // amber, and a notice: plug it in soon
constexpr int kEafBatteryVeryLowPct = 10;   // red, and a second notice
constexpr int kEafBatteryRearmPct = 5;   // charged back past a level by this much

// 0 normal, 1 low, 2 very low; -1 when there is no reading.
inline int EafBatteryShade(int pct) {
    if (pct < 0) return -1;
    return pct <= kEafBatteryVeryLowPct ? 2 : pct <= kEafBatteryLowPct ? 1 : 0;
}

// One notice per level on the way down; a charge back past it re-arms it.
class EafBatteryWatch {
public:
    // The level just crossed (25 or 10), or 0.
    int OnReading(int pct) {
        if (pct < 0) return 0;
        if (pct > kEafBatteryLowPct + kEafBatteryRearmPct)     m_saidLow = false;
        if (pct > kEafBatteryVeryLowPct + kEafBatteryRearmPct) m_saidVeryLow = false;
        if (pct <= kEafBatteryVeryLowPct && !m_saidVeryLow) { m_saidVeryLow = m_saidLow = true; return kEafBatteryVeryLowPct; }
        if (pct <= kEafBatteryLowPct && !m_saidLow)         { m_saidLow = true; return kEafBatteryLowPct; }
        return 0;
    }
private:
    bool m_saidLow = false, m_saidVeryLow = false;
};

// The FOCUS tab's addition to its state line: the link when it is
// Bluetooth, and the battery when there is a reading. Empty otherwise.
inline std::wstring EafLinkSuffix(const std::string& link, int pct) {
    const bool bt = link == "Bluetooth";
    if (!bt && pct < 0) return {};
    std::wstring s = L"  \u00B7  ";
    if (bt) s += L"on Bluetooth";
    if (pct >= 0) s += (bt ? L", battery " : L"battery ") + std::to_wstring(pct) + L"%";
    return s;
}

// The notice, in the owner's terms.
inline std::string EafBatteryNotice(int level, int pct, bool onBluetooth) {
    char b[200];
    if (level == kEafBatteryVeryLowPct)
        std::snprintf(b, sizeof b, "Focuser battery %d%%: plug the EAF's cable in now%s", pct,
                      onBluetooth ? " (it is running on Bluetooth)" : "");
    else
        std::snprintf(b, sizeof b, "Focuser battery %d%%: plug the EAF in soon", pct);
    return b;
}

} // namespace raduk::core
