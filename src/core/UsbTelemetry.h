#pragma once
// ============================================================
// UsbTelemetry.h -- phase 197.0: what is plugged in, where, and whether
// it is causing trouble
// ============================================================
//
// The owner, 2026-12-05: "USB telemetry should show ... We have lots of
// USB connections. Camera, Mount, AF, Mouse, Keyboard, and a 2 TB drive.
// When I plug in, the telemetry should populate with what is plugged in,
// what it is plugged into, what is controlling it, and I should know if it
// is creating noise so I can adjust where things are plugged in."
//
// WHAT SOFTWARE CANNOT DO. Electrical noise on a USB cable is not visible
// to Windows: there is no counter for it, and the host controller corrects
// or retries what it can without telling anyone. So nothing here claims to
// measure noise. It reports the things that ARE measurable and that move
// with a bad layout, each labelled as a stand-in:
//
//   - two busy devices on one root controller (the camera and the drive
//     share the controller's bandwidth and its interrupt load);
//   - two busy devices behind one external hub;
//   - the speed each device actually negotiated (a USB3 camera that came
//     up at USB2 is a cable, port or hub problem, and it is the commonest);
//   - the camera's stream against the link and the USB % setting;
//   - the camera's dropped frames lining up, second by second, with bursts
//     of disk writes (only meaningful when the two share a controller);
//   - a device dropping off the bus and coming back (churn);
//   - what Windows itself reports: a problem code on the device, or a hub
//     port that says over-current, not enough power, not enough bandwidth,
//     or failed enumeration.
//
// From those it writes ONE plain advice line, for example "Camera shares a
// controller with the S: drive: move one to a port on another controller."
//
// This header is pure (no Windows calls): the device model, the rules, the
// panel's text and the telemetry.db rows. core/UsbScanWin.h fills the model
// from SetupAPI/CfgMgr32 and the hub driver, and watches for hot-plug.
// tests/usb_telemetry.cpp gates every rule here.
// ============================================================

#include "Telemetry.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace raduk::core::usb {

// ── The model ───────────────────────────────────────────────

// What the hub driver says the device negotiated (USB_DEVICE_SPEED, with
// SuperPlus from the V2 flags). Unknown when the hub could not be asked.
enum class Speed { Unknown, Low, Full, High, Super, SuperPlus };

enum class Role { Camera, Focuser, Mount, Serial, Storage, Keyboard, Mouse, Hub, Other };

// One external hub between the root and the device, nearest the root first.
struct HubHop {
    std::string id;     // instance id
    std::string name;
    int portOnParent = 0;
};

struct Node {
    std::string id;            // device instance id, e.g. USB\VID_03C3&PID_120A\...
    std::string name;          // friendly name, else device description
    uint16_t vid = 0, pid = 0;
    Speed speed = Speed::Unknown;
    bool superCapable = false; // the device can run at 5 Gb/s or more
    int port = 0;              // port number on its parent hub
    std::vector<HubHop> hubs;  // external hubs, root side first
    std::string rootId;        // the host controller's instance id
    std::string rootName;      // "Intel(R) USB 3.20 eXtensible Host Controller"
    std::string service;       // the device's own driver service (WinUSB, usbccgp, USBSTOR...)
    std::vector<std::string> childServices; // drivers below it (mouhid, kbdhid, disk, HidUsb...)
    std::string drives;        // drive letters on it, "S:" or "E: F:"
    std::string comPort;       // "COM3" when it is (or carries) a serial port
    int problem = 0;           // CM_PROB_* when Windows flags the device, else 0
    int connStatus = 1;        // USB_CONNECTION_STATUS from the hub; 1 = connected
    bool portOnly = false;     // a hub port in trouble with no device behind it
    Role role = Role::Other;
};

inline std::string Lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}
inline bool Has(const std::string& hay, const char* needle) {
    return Lower(hay).find(Lower(needle)) != std::string::npos;
}

// VID and PID from an instance id ("USB\VID_03C3&PID_120A\..."); false if absent.
inline bool ParseVidPid(const std::string& id, uint16_t& vid, uint16_t& pid) {
    const std::string u = Lower(id);
    const size_t v = u.find("vid_"), p = u.find("pid_");
    if (v == std::string::npos || p == std::string::npos) return false;
    auto hex4 = [&](size_t at, uint16_t& out) {
        if (at + 4 > u.size()) return false;
        unsigned x = 0;
        for (size_t k = at; k < at + 4; ++k) {
            const char c = u[k];
            x <<= 4;
            if (c >= '0' && c <= '9') x |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') x |= (unsigned)(c - 'a' + 10);
            else return false;
        }
        out = (uint16_t)x;
        return true;
    };
    return hex4(v + 4, vid) && hex4(p + 4, pid);
}

// Vendors of the USB-to-serial chips a NexStar cable or hand control uses:
// Prolific, FTDI, Silicon Labs, WCH (CH340).
inline bool IsSerialBridgeVid(uint16_t vid) {
    return vid == 0x067B || vid == 0x0403 || vid == 0x10C4 || vid == 0x1A86;
}
inline constexpr uint16_t kZwoVid = 0x03C3;

inline bool HasChildService(const Node& n, const char* svc) {
    for (const auto& s : n.childServices) if (Lower(s) == Lower(svc)) return true;
    return Lower(n.service) == Lower(svc);
}

// What the device is. mountPort is the COM port the app's mount is on
// ("" when not connected): a serial device on that port IS the mount; any
// other serial bridge is only "a serial adapter".
inline Role Classify(const Node& n, const std::string& mountPort) {
    const std::string svc = Lower(n.service);
    if (svc == "usbhub" || svc == "usbhub3" || Has(n.id, "root_hub")) return Role::Hub;
    if (!mountPort.empty() && !n.comPort.empty() && Lower(mountPort) == Lower(n.comPort)) return Role::Mount;
    if (n.vid == kZwoVid) {
        if (Has(n.name, "eaf") || Has(n.name, "focuser")) return Role::Focuser;
        if (Has(n.name, "efw") || Has(n.name, "filter wheel")) return Role::Other;
        // ZWO's EAF enumerates as a HID device; its cameras do not.
        if (HasChildService(n, "HidUsb") && !Has(n.name, "camera") && !Has(n.name, "asi")) return Role::Focuser;
        return Role::Camera;
    }
    if (!n.comPort.empty() || IsSerialBridgeVid(n.vid)) return Role::Serial;
    if (svc == "usbstor" || svc == "uaspstor" || HasChildService(n, "disk") || !n.drives.empty()) return Role::Storage;
    const bool kbd = HasChildService(n, "kbdhid"), mou = HasChildService(n, "mouhid");
    if (kbd) return Role::Keyboard;   // a combined receiver counts as the keyboard
    if (mou) return Role::Mouse;
    return Role::Other;
}

inline const char* RoleName(Role r) {
    switch (r) {
    case Role::Camera:   return "CAMERA";
    case Role::Focuser:  return "FOCUSER";
    case Role::Mount:    return "MOUNT";
    case Role::Serial:   return "SERIAL";
    case Role::Storage:  return "DRIVE";
    case Role::Keyboard: return "KEYBOARD";
    case Role::Mouse:    return "MOUSE";
    case Role::Hub:      return "HUB";
    default:             return "OTHER";
    }
}
inline const char* RoleKey(Role r) {   // lower-case, for telemetry.db
    switch (r) {
    case Role::Camera:   return "camera";
    case Role::Focuser:  return "focuser";
    case Role::Mount:    return "mount";
    case Role::Serial:   return "serial";
    case Role::Storage:  return "storage";
    case Role::Keyboard: return "keyboard";
    case Role::Mouse:    return "mouse";
    case Role::Hub:      return "hub";
    default:             return "other";
    }
}
inline int RoleOrder(Role r) {
    switch (r) {
    case Role::Camera: return 0; case Role::Focuser: return 1; case Role::Mount: return 2;
    case Role::Serial: return 3; case Role::Storage: return 4; case Role::Keyboard: return 5;
    case Role::Mouse: return 6; default: return 7;
    }
}

inline const char* SpeedText(Speed s) {
    switch (s) {
    case Speed::Low:       return "USB1 1.5M";
    case Speed::Full:      return "USB1 12M";
    case Speed::High:      return "USB2 480M";
    case Speed::Super:     return "USB3 5G";
    case Speed::SuperPlus: return "USB3 10G";
    default:               return "speed ?";
    }
}
inline const char* SpeedKey(Speed s) {
    switch (s) {
    case Speed::Low: return "low"; case Speed::Full: return "full"; case Speed::High: return "high";
    case Speed::Super: return "super"; case Speed::SuperPlus: return "superplus"; default: return "unknown";
    }
}

// What a link of that speed carries in practice for a camera's bulk
// stream, in MB/s. AN ESTIMATE (typical figures for bulk transfers, not
// measured on this PC): it is used only to say "near the limit".
inline double UsableMBs(Speed s) {
    switch (s) {
    case Speed::Low:       return 0.15;
    case Speed::Full:      return 1.0;
    case Speed::High:      return 40.0;
    case Speed::Super:     return 380.0;
    case Speed::SuperPlus: return 800.0;
    default:               return 0.0;
    }
}

// USB_CONNECTION_STATUS, as the hub reports a port. 1 is a healthy device.
inline const char* ConnStatusText(int s) {
    switch (s) {
    case 0:  return "nothing connected";
    case 1:  return "connected";
    case 2:  return "failed to enumerate";
    case 3:  return "general failure";
    case 4:  return "over-current";
    case 5:  return "not enough power";
    case 6:  return "not enough bandwidth";
    case 7:  return "hubs nested too deeply";
    case 8:  return "USB3 device in a USB2-only hub";
    case 9:  return "enumerating";
    case 10: return "being reset";
    default: return "unknown port state";
    }
}
inline bool ConnStatusIsTrouble(int s) { return s >= 2 && s <= 8; }

// "C2 > hub p4 > p3": controller, external hubs with the port each is on,
// and the device's own port. ctrlIndex is 1-based.
inline std::string WhereText(const Node& n, int ctrlIndex) {
    char b[32];
    std::string o;
    if (ctrlIndex > 0) { snprintf(b, sizeof(b), "C%d", ctrlIndex); o = b; }
    else o = "C?";
    for (const auto& h : n.hubs) {
        snprintf(b, sizeof(b), " > hub p%d", h.portOnParent);
        o += b;
    }
    if (n.port > 0) { snprintf(b, sizeof(b), " > p%d", n.port); o += b; }
    return o;
}

// The controllers, numbered 1.. in instance-id order so the numbering is
// the same every scan while nothing is added or removed.
inline std::map<std::string, int> ControllerIndex(const std::vector<Node>& nodes) {
    std::set<std::string> ids;
    for (const auto& n : nodes) if (!n.rootId.empty()) ids.insert(n.rootId);
    std::map<std::string, int> m;
    int k = 0;
    for (const auto& id : ids) m[id] = ++k;
    return m;
}

// ── Stand-in 1: drops against disk-write bursts ─────────────
//
// One sample a second while recording: the camera's new dropped frames and
// the bytes written to disk in that second. A burst second is one that
// wrote at least 1.5x the median (and at least 1 MB). The drops line up
// when at least 3 drops were seen, at least 3 burst seconds exist, and the
// drop rate in burst seconds is at least 3x the rate in the rest. That is
// a correlation over two minutes, not a cause: it is shown as a stand-in.
class DropBurstCorrelator {
public:
    static constexpr size_t kWindow = 120;

    void AddSecond(long long drops, long long bytesWritten) {
        m_s.push_back({ (std::max)(0LL, drops), (std::max)(0LL, bytesWritten) });
        while (m_s.size() > kWindow) m_s.pop_front();
    }
    void Reset() { m_s.clear(); }

    struct Result {
        int burstSeconds = 0, otherSeconds = 0;
        long long dropsInBurst = 0, dropsOther = 0;
        bool linesUp = false;
    };
    Result Evaluate() const {
        Result r;
        if (m_s.empty()) return r;
        std::vector<long long> b;
        for (const auto& s : m_s) b.push_back(s.bytes);
        std::sort(b.begin(), b.end());
        const double median = (double)b[b.size() / 2];
        const double thr = (std::max)(1.5 * median, 1.0e6);
        for (const auto& s : m_s) {
            if ((double)s.bytes >= thr) { ++r.burstSeconds; r.dropsInBurst += s.drops; }
            else { ++r.otherSeconds; r.dropsOther += s.drops; }
        }
        const long long total = r.dropsInBurst + r.dropsOther;
        if (total >= 3 && r.burstSeconds >= 3) {
            const double rb = (double)r.dropsInBurst / r.burstSeconds;
            const double ro = r.otherSeconds > 0 ? (double)r.dropsOther / r.otherSeconds : 0.0;
            r.linesUp = rb >= 3.0 * ro && r.dropsInBurst >= 3;
        }
        return r;
    }
private:
    struct S { long long drops, bytes; };
    std::deque<S> m_s;
};

// ── Stand-in 2: churn ───────────────────────────────────────
//
// Each removal of a device, kept 10 minutes. A device that keeps dropping
// off the bus and returning is a loose plug, a marginal cable, or a supply
// that sags (a common cause on a camera with a long cable or a bus-powered
// hub). Keyed by instance id, which for a device with a serial number is
// the same on every port.
class ChurnTracker {
public:
    static constexpr long long kWindowMs = 10LL * 60 * 1000;

    void Removed(const Node& n, long long nowMs) {
        m_ev.push_back({ n.id, n.name, n.role, nowMs });
        Trim(nowMs);
    }
    void Trim(long long nowMs) {
        while (!m_ev.empty() && nowMs - m_ev.front().t > kWindowMs) m_ev.pop_front();
    }
    int Removals(const std::string& id, long long nowMs) const {
        int k = 0;
        for (const auto& e : m_ev) if (e.id == id && nowMs - e.t <= kWindowMs) ++k;
        return k;
    }
    struct Gone { std::string id, name; Role role; long long t; };
    // The most recent removal of each device in the window, newest first.
    std::vector<Gone> Recent(long long nowMs) const {
        std::vector<Gone> out;
        std::set<std::string> seen;
        for (auto it = m_ev.rbegin(); it != m_ev.rend(); ++it) {
            if (nowMs - it->t > kWindowMs || seen.count(it->id)) continue;
            seen.insert(it->id);
            out.push_back({ it->id, it->name, it->role, it->t });
        }
        return out;
    }
private:
    struct E { std::string id, name; Role role; long long t; };
    std::deque<E> m_ev;
};

// ── Snapshot diff ───────────────────────────────────────────

struct Diff {
    std::vector<Node> arrived, removed;
    std::vector<std::pair<Node, std::string>> changed;   // node (new state), what changed
};

inline Diff Compare(const std::vector<Node>& before, const std::vector<Node>& after) {
    Diff d;
    std::map<std::string, const Node*> b, a;
    for (const auto& n : before) b[n.id] = &n;
    for (const auto& n : after)  a[n.id] = &n;
    for (const auto& n : after) {
        auto it = b.find(n.id);
        if (it == b.end()) { d.arrived.push_back(n); continue; }
        const Node& o = *it->second;
        std::string what;
        if (o.speed != n.speed) what += std::string(what.empty() ? "" : "; ") + "speed " + SpeedKey(o.speed) + " to " + SpeedKey(n.speed);
        if (o.problem != n.problem) what += std::string(what.empty() ? "" : "; ") + "problem " + std::to_string(o.problem) + " to " + std::to_string(n.problem);
        if (o.connStatus != n.connStatus) what += std::string(what.empty() ? "" : "; ") + "port " + ConnStatusText(o.connStatus) + " to " + ConnStatusText(n.connStatus);
        if (o.rootId != n.rootId || o.port != n.port || o.hubs.size() != n.hubs.size())
            what += std::string(what.empty() ? "" : "; ") + "moved";
        if (!what.empty()) d.changed.push_back({ n, what });
    }
    for (const auto& n : before) if (!a.count(n.id)) d.removed.push_back(n);
    return d;
}

// ── The rules ───────────────────────────────────────────────

enum class Sev { Ok = 0, Info = 1, Watch = 2, Act = 3 };

struct Finding {
    Sev sev = Sev::Info;
    std::string deviceId;   // the line it marks ("" for none)
    std::string tag;        // short text on the device's line
    std::string advice;     // the sentence for the advice line
};

struct Inputs {
    std::vector<Node> nodes;     // classified, hubs included or not
    std::string mountPort;       // the app's mount COM port, "" if none
    bool cameraOpen = false, focuserOpen = false;
    bool emulator = false;       // the camera is emulated: not on USB
    bool recording = false;
    double cameraFps = 0.0;
    double frameBytes = 0.0;
    int usbPercent = 0;          // the CAMERA tab's USB % (40..100), 0 unknown
    long long framesLastMin = 0, dropsLastMin = 0, errorsLastMin = 0;
    DropBurstCorrelator::Result burst;
    const ChurnTracker* churn = nullptr;
    long long nowMs = 0;
};

struct Verdict {
    std::vector<Finding> findings;
    Sev worst = Sev::Ok;
    std::string advice;
};

inline std::string DriveName(const Node& n) {
    return n.drives.empty() ? std::string("USB drive") : "the " + n.drives + " drive";
}

// Every rule, in the order they are reported. The first finding at the
// highest severity is the advice line.
inline Verdict Analyze(const Inputs& in) {
    Verdict v;
    auto ctrl = ControllerIndex(in.nodes);
    auto add = [&](Sev s, const std::string& id, std::string tag, std::string advice) {
        v.findings.push_back({ s, id, std::move(tag), std::move(advice) });
    };
    const Node* cam = nullptr;
    std::vector<const Node*> drives;
    for (const auto& n : in.nodes) {
        if (n.role == Role::Camera && !cam) cam = &n;
        if (n.role == Role::Storage) drives.push_back(&n);
    }

    // 2026-12-23 (the owner): advice names only a fix this PC can carry
    // out. "Another controller" is said only when there is one.
    const bool twoCtrl = ctrl.size() >= 2;

    // What Windows reports, for every device: these are facts, not stand-ins.
    for (const auto& n : in.nodes) {
        if (n.role == Role::Hub) continue;
        const std::string who = n.portOnly ? std::string("A device") : std::string("The ") + Lower(RoleName(n.role));
        if (ConnStatusIsTrouble(n.connStatus)) {
            const std::string st = ConnStatusText(n.connStatus);
            std::string fix = n.connStatus == 4 || n.connStatus == 5
                ? "use a powered hub or a port on the PC itself"
                : n.connStatus == 6 ? (twoCtrl ? "move it to a port on the other controller, or lower USB %"
                                               : "lower USB % by 10")
                : n.connStatus == 8 ? "use a USB3 hub or a port on the PC"
                : "unplug it, wait 5 s, and try another port or cable";
            char b[64];
            snprintf(b, sizeof(b), "port %d", n.port);
            add(Sev::Act, n.id, "Windows: " + st,
                who + " on " + (n.port > 0 ? std::string(b) : std::string("a hub port")) + " reports " + st + ": " + fix + ".");
        } else if (n.problem != 0) {
            add(Sev::Act, n.id, "Windows problem code " + std::to_string(n.problem),
                who + " has a Windows problem (code " + std::to_string(n.problem) +
                "): unplug it, wait 5 s, and plug it into another port.");
        }
    }

    // The camera: missing, negotiated speed, stream against the link.
    if (!cam && !in.emulator) {
        add(Sev::Watch, "", "", "No ZWO camera seen on USB: check its cable at both ends.");
    }
    const double needMBs = in.cameraFps * in.frameBytes / 1.0e6;
    if (cam) {
        if (cam->speed == Speed::High && cam->superCapable) {
            add(Sev::Act, cam->id, "USB3 camera running at USB2",
                "The camera is running at USB2 speed: plug it straight into a USB3 port on the PC with a USB3 cable.");
        } else if ((cam->speed == Speed::High || cam->speed == Speed::Full) && needMBs > UsableMBs(cam->speed) * 0.85) {
            char b[160];
            snprintf(b, sizeof(b), "The camera needs about %.0f MB/s, more than its %s link carries: use a USB3 port and cable.",
                     needMBs, SpeedText(cam->speed));
            add(Sev::Act, cam->id, "stream over link (est.)", b);
        }
        if (cam->hubs.size() >= 2) {
            add(Sev::Watch, cam->id, "behind " + std::to_string(cam->hubs.size()) + " hubs",
                "The camera is behind " + std::to_string(cam->hubs.size()) + " hubs: plug it nearer the PC, into a port on the PC itself if you can.");
        }
        // The stream against the USB % ceiling, both estimates.
        const double usable = UsableMBs(cam->speed);
        if (usable > 0 && in.usbPercent > 0 && needMBs > 0) {
            const double ceiling = usable * in.usbPercent / 100.0;
            if (needMBs > 0.9 * ceiling) {
                char b[180];
                snprintf(b, sizeof(b), "The camera's stream (about %.0f MB/s) is near what USB %d%% allows on %s (estimate): expect a lower frame rate.",
                         needMBs, in.usbPercent, SpeedText(cam->speed));
                add(Sev::Info, cam->id, "near USB % ceiling (est.)", b);
            }
        }
    }

    // Sharing: the camera and a drive on one controller, or one hub.
    // 2026-12-23 (the owner): sharing alone is a fact, not trouble. It is
    // advice only when frames drop in step with the drive's writes, and
    // then the fix offered is one this PC has: the other controller when
    // there is one, else recording to a drive that is not on USB.
    if (cam && !cam->rootId.empty()) {
        for (const Node* d : drives) {
            const bool sameCtrl = d->rootId == cam->rootId;
            bool sameHub = false;
            if (!cam->hubs.empty() && !d->hubs.empty())
                for (const auto& h1 : cam->hubs) for (const auto& h2 : d->hubs) if (h1.id == h2.id) sameHub = true;
            if (!sameCtrl) continue;
            // The other controller: the one with the fewest devices.
            std::map<std::string, int> load;
            for (const auto& [id, k] : ctrl) load[id] = 0;
            for (const auto& n : in.nodes) if (n.role != Role::Hub && !n.rootId.empty()) load[n.rootId]++;
            std::string other;
            int best = 1 << 30;
            for (const auto& [id, k] : load)
                if (id != cam->rootId && k < best) { best = k; other = id; }
            const std::string tagC = std::string(sameHub ? "shares a hub with " : "shares C") +
                                     (sameHub ? DriveName(*d) : std::to_string(ctrl[cam->rootId]) + " with " + DriveName(*d));
            const bool linesUp = in.recording && in.burst.linesUp;
            if (!linesUp) {
                add(Sev::Info, cam->id, tagC,
                    "The camera shares " + std::string(sameHub ? "a hub" : "controller C" + std::to_string(ctrl[cam->rootId])) +
                    " with " + DriveName(*d) + "; no frames dropped in step with its writes.");
                continue;
            }
            const std::string fix = sameHub && twoCtrl
                ? "plug " + DriveName(*d) + " into a port on controller C" + std::to_string(ctrl[other]) + ", off the camera's hub"
                : sameHub ? "plug " + DriveName(*d) + " into a port on the PC, off the camera's hub"
                : !other.empty() ? "plug " + DriveName(*d) + " into a port on controller C" + std::to_string(ctrl[other])
                : "record to a drive that is not on USB (this PC has one USB controller)";
            add(Sev::Act, cam->id, tagC,
                "Dropped frames line up with writes to " + DriveName(*d) + ", on the camera's " +
                (sameHub ? std::string("hub") : std::string("controller")) + ": " + fix + ".");
            if (in.usbPercent >= 90) {
                add(Sev::Info, cam->id, "",
                    "USB % is " + std::to_string(in.usbPercent) + " with " + DriveName(*d) +
                    " on the same controller: set it to 80 to leave the drive room.");
            }
        }
    }

    // Dropped frames while recording.
    if (in.recording && in.framesLastMin > 0 && in.dropsLastMin > 0) {
        const double pct = 100.0 * in.dropsLastMin / (double)(in.framesLastMin + in.dropsLastMin);
        if (pct >= 0.5) {
            char b[200];
            if (in.burst.linesUp)
                snprintf(b, sizeof(b), "The camera dropped %lld frames in the last minute (%.1f%%), in step with disk writes: %s.",
                         in.dropsLastMin, pct,
                         twoCtrl ? "record to another drive, or plug the drive into the other controller"
                                 : "record to a drive that is not on USB");
            else
                snprintf(b, sizeof(b), "The camera dropped %lld frames in the last minute (%.1f%%): try USB %% 10 lower, or a shorter cable.",
                         in.dropsLastMin, pct);
            add(in.burst.linesUp ? Sev::Act : Sev::Watch, cam ? cam->id : "", "drops", b);
        }
    }
    if (in.errorsLastMin >= 5) {
        add(Sev::Watch, cam ? cam->id : "", "frame errors",
            "The camera returned " + std::to_string(in.errorsLastMin) +
            " frame errors or timeouts in the last minute: reseat its cable at both ends.");
    }

    // Churn: a device that keeps dropping off the bus.
    if (in.churn) {
        for (const auto& g : in.churn->Recent(in.nowMs)) {
            const int k = in.churn->Removals(g.id, in.nowMs);
            const std::string who = std::string("The ") + Lower(RoleName(g.role));
            if (k >= 3)
                add(Sev::Act, g.id, "dropped off " + std::to_string(k) + "x",
                    who + " dropped off the bus " + std::to_string(k) +
                    " times in 10 minutes: reseat or swap its cable; check its power.");
            else if (g.role == Role::Camera || g.role == Role::Focuser || g.role == Role::Mount) {
                bool present = false;
                for (const auto& n : in.nodes) if (n.id == g.id) present = true;
                if (!present)
                    add(Sev::Watch, g.id, "unplugged", who + " was unplugged: check its cable.");
            }
        }
    }

    // The mount's port, when the app has one but USB does not.
    if (!in.mountPort.empty()) {
        bool found = false;
        for (const auto& n : in.nodes) if (n.role == Role::Mount) found = true;
        if (!found)
            add(Sev::Info, "", "", "The mount's " + in.mountPort + " is not a USB serial adapter (or is not plugged in).");
    }

    // The advice line: the first finding at the worst severity.
    for (const auto& f : v.findings) if ((int)f.sev > (int)v.worst) v.worst = f.sev;
    if (v.worst >= Sev::Watch) {
        for (const auto& f : v.findings) if (f.sev == v.worst) { v.advice = f.advice; break; }
    } else {
        v.advice = "No USB trouble seen. Stand-ins only: software can't measure electrical noise.";
    }
    return v;
}

// ── The panel's text ────────────────────────────────────────

// Tone of a line: how the panel colours it.
enum class Tone { Dim = 0, Normal = 1, Good = 2, Caution = 3, Bad = 4 };

struct Line {
    std::string text;
    Tone tone = Tone::Dim;
};

inline std::string Fit(std::string s, size_t maxChars) {
    if (maxChars < 4 || s.size() <= maxChars) return s;
    s.resize(maxChars - 3);
    return s + "...";
}

// A short vendor name for the VIDs a rig like this one has.
inline const char* VendorName(uint16_t vid) {
    switch (vid) {
    case 0x03C3: return "ZWO";       case 0x067B: return "Prolific";  case 0x0403: return "FTDI";
    case 0x10C4: return "Silicon Labs"; case 0x1A86: return "WCH";    case 0x046D: return "Logitech";
    case 0x045E: return "Microsoft"; case 0x0BC2: return "Seagate";   case 0x1058: return "WD";
    case 0x0781: return "SanDisk";   case 0x04E8: return "Samsung";   case 0x1532: return "Razer";
    case 0x1B1C: return "Corsair";   case 0x174C: return "ASMedia";   case 0x152D: return "JMicron";
    case 0x2109: return "VIA";       case 0x05E3: return "Genesys";   case 0x0BDA: return "Realtek";
    default:     return "";
    }
}

// Windows' name, unless it is one of its generic ones ("USB Input
// Device"), in which case the vendor and what the device is.
inline std::string DisplayName(const Node& n) {
    static const char* kGeneric[] = { "usb input device", "usb composite device", "usb mass storage device",
                                      "hid-compliant", "usb attached scsi", "unknown usb device" };
    bool generic = n.name.empty();
    for (const char* g : kGeneric) generic = generic || Lower(n.name).rfind(g, 0) == 0;
    if (!generic) return n.name;
    const std::string v = VendorName(n.vid);
    std::string what;
    switch (n.role) {
    case Role::Focuser:  what = n.vid == kZwoVid ? "EAF" : "focuser"; break;
    case Role::Keyboard: what = "keyboard"; break;
    case Role::Mouse:    what = "mouse"; break;
    case Role::Storage:  what = "drive"; break;
    default:             what = n.name.empty() ? "device" : n.name;
    }
    return v.empty() ? what : v + " " + what;
}

// The driver, as Windows names it, and who has it open: the app knows its
// own camera, focuser and mount. Which OTHER program holds a device is not
// something Windows tells an app, so nothing is guessed.
inline std::string ControlledBy(const Node& n, const Inputs& in) {
    std::string drv = n.service.empty() ? std::string("no driver") : n.service;
    // The driver below it that says what it is, by role, else the first known one.
    const char* want = n.role == Role::Keyboard ? "kbdhid" : n.role == Role::Mouse ? "mouhid"
                     : n.role == Role::Storage ? "disk" : nullptr;
    std::string child;
    if (want && HasChildService(n, want) && Lower(n.service) != want) child = want;
    if (child.empty())
        for (const auto& c : n.childServices) {
            const std::string lc = Lower(c);
            if (lc == "hidusb" || lc == "winusb" || lc == "ftser2k" || lc == "usbser" || lc == "silabser" ||
                lc == "ch341ser64" || lc == "ser2pl") {
                if (Lower(drv) != lc) child = c;
                break;
            }
        }
    if (!child.empty()) drv += " > " + child;
    const bool mine = (n.role == Role::Camera && in.cameraOpen) || (n.role == Role::Focuser && in.focuserOpen) ||
                      n.role == Role::Mount;
    if (mine) drv += ", open in RadukCapture";
    if (!n.comPort.empty()) drv += ", " + n.comPort;
    return drv;
}

inline std::string AgoText(long long ms) {
    char b[32];
    if (ms < 60000) snprintf(b, sizeof(b), "%llds ago", ms / 1000);
    else snprintf(b, sizeof(b), "%lldm ago", ms / 60000);
    return b;
}

// The lines under USB on the CAMERA tab: the advice, a summary, then two
// lines a device (what it is and its speed; where it is and its driver),
// then what was unplugged in the last 10 minutes. maxLines bounds the
// whole block; what does not fit is counted on the last line.
inline std::vector<Line> PanelLines(const Inputs& in, const Verdict& v, size_t maxChars, size_t maxLines) {
    std::vector<Line> out;
    const Tone adviceTone = v.worst == Sev::Act ? Tone::Bad : v.worst == Sev::Watch ? Tone::Caution : Tone::Good;
    out.push_back({ Fit(v.advice, maxChars), adviceTone });
    // A long advice sentence wraps onto a second line rather than losing its fix.
    if (v.advice.size() > maxChars && maxChars > 8) {
        size_t cut = v.advice.rfind(' ', maxChars - 1);
        if (cut == std::string::npos || cut < maxChars / 2) cut = maxChars - 1;
        out.back().text = v.advice.substr(0, cut);
        out.push_back({ Fit("  " + v.advice.substr(cut + 1), maxChars), adviceTone });
    }

    auto ctrl = ControllerIndex(in.nodes);
    std::vector<const Node*> dev;
    for (const auto& n : in.nodes) if (n.role != Role::Hub) dev.push_back(&n);
    std::stable_sort(dev.begin(), dev.end(), [](const Node* a, const Node* b) {
        return RoleOrder(a->role) < RoleOrder(b->role);
    });
    char b[96];
    snprintf(b, sizeof(b), "%zu device%s on %zu controller%s. Flags are stand-ins, not noise.",
             dev.size(), dev.size() == 1 ? "" : "s", ctrl.size(), ctrl.size() == 1 ? "" : "s");
    out.push_back({ Fit(b, maxChars), Tone::Dim });
    if (in.emulator) out.push_back({ Fit("Emulator: the camera is simulated, so it is not on USB.", maxChars), Tone::Dim });

    auto worstFor = [&](const std::string& id, std::string& tag) {
        Sev w = Sev::Ok;
        for (const auto& f : v.findings)
            if (f.deviceId == id && (int)f.sev > (int)w) { w = f.sev; tag = f.tag; }
        return w;
    };

    std::vector<Line> body;
    for (const Node* n : dev) {
        std::string tag;
        const Sev w = worstFor(n->id, tag);
        std::string l1 = std::string(RoleName(n->role)) + "  " + (n->portOnly ? std::string("(no device)") : DisplayName(*n));
        if (!n->drives.empty()) l1 += " " + n->drives;
        l1 += "  " + std::string(n->portOnly ? "" : SpeedText(n->speed));
        if (!tag.empty() && w >= Sev::Watch) l1 += "  ! " + tag;
        const Tone t1 = w == Sev::Act ? Tone::Bad : w == Sev::Watch ? Tone::Caution : Tone::Normal;
        body.push_back({ Fit(l1, maxChars), t1 });
        auto it = ctrl.find(n->rootId);
        const std::string l2 = "   " + WhereText(*n, it == ctrl.end() ? 0 : it->second) + "  |  " + ControlledBy(*n, in);
        body.push_back({ Fit(l2, maxChars), Tone::Dim });
    }
    if (in.churn) {
        for (const auto& g : in.churn->Recent(in.nowMs)) {
            bool present = false;
            for (const auto& n : in.nodes) if (n.id == g.id) present = true;
            if (present) continue;
            body.push_back({ Fit(std::string("GONE  ") + RoleName(g.role) + "  " + g.name + "  unplugged " + AgoText(in.nowMs - g.t), maxChars),
                             Tone::Caution });
        }
    }
    // The controllers by name, last: long names, but the only way to tell
    // which physical ports belong to which.
    for (const auto& [id, k] : ctrl) {
        std::string name;
        for (const auto& n : in.nodes) if (n.rootId == id && !n.rootName.empty()) { name = n.rootName; break; }
        snprintf(b, sizeof(b), "C%d  ", k);
        body.push_back({ Fit(b + (name.empty() ? std::string("host controller") : name), maxChars), Tone::Dim });
    }

    const size_t room = maxLines > out.size() ? maxLines - out.size() : 0;
    if (body.size() <= room) {
        out.insert(out.end(), body.begin(), body.end());
    } else if (room > 0) {
        out.insert(out.end(), body.begin(), body.begin() + (room - 1));
        snprintf(b, sizeof(b), "+%zu more lines: see the log's [USB] lines", body.size() - (room - 1));
        out.push_back({ b, Tone::Dim });
    }
    return out;
}

// ── 2026-12-23: the panel drawn ─────────────────────────────
//
// The owner: "update the USB activity panel with graphic representations".
// What the CAMERA tab's USB block draws (gui/ControlPanel UsbPanel): the
// advice on top, the camera's stream against its link and the USB %
// ceiling as a bar, then each controller as a trunk with its devices off
// it, each with a speed badge, the hubs it sits behind and its flag.
// A pure function of the same Inputs and Verdict as the text, so it is
// tested on the bench.
struct PicDevice {
    Role role = Role::Other;
    std::string roleText;        // "CAMERA"
    std::string name;            // "ZWO ASI678MC"
    std::string detail;          // "E:", "COM4", "open in RadukCapture"
    std::string speed;           // "USB3 5G"
    int speedTier = 0;           // 0 unknown, 1 USB1, 2 USB2, 3 USB3 and up
    bool slowForIt = false;      // a USB3 device running at USB2
    int hubs = 0;                // external hubs between it and the controller
    int port = 0;
    Sev sev = Sev::Ok;
    std::string tag;             // the worst finding's tag (an Info one is a fact, drawn dim)
    bool gone = false;
    std::string goneAgo;
};
struct PicController {
    int index = 0;
    std::string name;            // "Intel(R) USB 3.20 eXtensible Host Controller"
    std::vector<PicDevice> devices;
};
struct UsbPicture {
    std::string advice;
    Tone adviceTone = Tone::Good;
    std::string summary;         // "8 devices on 1 controller"
    bool emulator = false;
    // The camera's stream, when there is one to show.
    bool haveStream = false;
    double needMBs = 0, linkMBs = 0, ceilingMBs = 0;
    int usbPercent = 0;
    std::string streamText;      // "camera ~312 MB/s of ~400 on USB3 5G"
    long long dropsLastMin = 0;
    std::vector<PicController> ctrls;
    std::vector<PicDevice> gone;
    bool operator==(const UsbPicture& o) const;
};

inline bool operator==(const PicDevice& a, const PicDevice& b) {
    return a.role == b.role && a.name == b.name && a.detail == b.detail && a.speed == b.speed &&
           a.slowForIt == b.slowForIt && a.hubs == b.hubs && a.port == b.port && a.sev == b.sev &&
           a.tag == b.tag && a.gone == b.gone && a.goneAgo == b.goneAgo;
}
inline bool UsbPicture::operator==(const UsbPicture& o) const {
    if (advice != o.advice || adviceTone != o.adviceTone || summary != o.summary || emulator != o.emulator ||
        haveStream != o.haveStream || std::lround(needMBs) != std::lround(o.needMBs) ||
        std::lround(ceilingMBs) != std::lround(o.ceilingMBs) || usbPercent != o.usbPercent ||
        dropsLastMin != o.dropsLastMin || ctrls.size() != o.ctrls.size() || gone.size() != o.gone.size())
        return false;
    for (size_t i = 0; i < ctrls.size(); ++i) {
        if (ctrls[i].index != o.ctrls[i].index || ctrls[i].name != o.ctrls[i].name ||
            ctrls[i].devices.size() != o.ctrls[i].devices.size()) return false;
        for (size_t k = 0; k < ctrls[i].devices.size(); ++k)
            if (!(ctrls[i].devices[k] == o.ctrls[i].devices[k])) return false;
    }
    for (size_t i = 0; i < gone.size(); ++i) if (!(gone[i] == o.gone[i])) return false;
    return true;
}

inline int SpeedTier(Speed s) {
    return s == Speed::Low || s == Speed::Full ? 1 : s == Speed::High ? 2 : s == Speed::Super || s == Speed::SuperPlus ? 3 : 0;
}

inline UsbPicture BuildPicture(const Inputs& in, const Verdict& v) {
    UsbPicture p;
    p.advice = v.advice;
    p.adviceTone = v.worst == Sev::Act ? Tone::Bad : v.worst == Sev::Watch ? Tone::Caution : Tone::Good;
    p.emulator = in.emulator;
    p.dropsLastMin = in.dropsLastMin;
    auto ctrl = ControllerIndex(in.nodes);

    auto worstFor = [&](const std::string& id, std::string& tag) {
        Sev w = Sev::Ok;
        for (const auto& f : v.findings)
            if (f.deviceId == id && (int)f.sev > (int)w) { w = f.sev; tag = f.tag; }
        return w;
    };
    size_t nDev = 0;
    const Node* cam = nullptr;
    for (const auto& [id, k] : ctrl) {
        PicController c;
        c.index = k;
        for (const auto& n : in.nodes) if (n.rootId == id && !n.rootName.empty()) { c.name = n.rootName; break; }
        if (c.name.empty()) c.name = "host controller";
        std::vector<const Node*> dev;
        for (const auto& n : in.nodes) if (n.rootId == id && n.role != Role::Hub) dev.push_back(&n);
        std::stable_sort(dev.begin(), dev.end(), [](const Node* a, const Node* b) {
            return RoleOrder(a->role) < RoleOrder(b->role);
        });
        for (const Node* n : dev) {
            if (n->role == Role::Camera && !cam) cam = n;
            PicDevice d;
            d.role = n->role;
            d.roleText = RoleName(n->role);
            d.name = n->portOnly ? std::string("(no device on this port)") : DisplayName(*n);
            std::string det;
            if (!n->drives.empty()) det = n->drives;
            if (!n->comPort.empty()) det += (det.empty() ? "" : " ") + n->comPort;
            const bool mine = (n->role == Role::Camera && in.cameraOpen) || (n->role == Role::Focuser && in.focuserOpen) ||
                              n->role == Role::Mount;
            if (mine) det += std::string(det.empty() ? "" : ", ") + "in use";
            d.detail = det;
            d.speed = n->portOnly ? std::string() : SpeedText(n->speed);
            d.speedTier = n->portOnly ? 0 : SpeedTier(n->speed);
            d.slowForIt = n->superCapable && d.speedTier == 2;
            d.hubs = (int)n->hubs.size();
            d.port = n->port;
            std::string tag;
            d.sev = worstFor(n->id, tag);
            if (d.sev >= Sev::Info) d.tag = tag;
            c.devices.push_back(d);
            ++nDev;
        }
        p.ctrls.push_back(std::move(c));
    }
    char b[160];
    snprintf(b, sizeof(b), "%zu device%s on %zu controller%s", nDev, nDev == 1 ? "" : "s",
             ctrl.size(), ctrl.size() == 1 ? "" : "s");
    p.summary = b;

    // The stream against the link and the USB % ceiling.
    const double need = in.cameraFps * in.frameBytes / 1.0e6;
    if (cam && need > 0) {
        p.haveStream = true;
        p.needMBs = need;
        p.linkMBs = UsableMBs(cam->speed);
        p.usbPercent = in.usbPercent;
        p.ceilingMBs = in.usbPercent > 0 ? p.linkMBs * in.usbPercent / 100.0 : p.linkMBs;
        snprintf(b, sizeof(b), "camera ~%.0f MB/s of ~%.0f on %s%s", need, p.linkMBs, SpeedText(cam->speed),
                 in.usbPercent > 0 ? (", USB " + std::to_string(in.usbPercent) + "%").c_str() : "");
        p.streamText = b;
    }

    if (in.churn) {
        for (const auto& g : in.churn->Recent(in.nowMs)) {
            bool present = false;
            for (const auto& n : in.nodes) if (n.id == g.id) present = true;
            if (present) continue;
            PicDevice d;
            d.role = g.role; d.roleText = RoleName(g.role); d.name = g.name;
            d.gone = true; d.goneAgo = AgoText(in.nowMs - g.t);
            p.gone.push_back(d);
        }
    }
    return p;
}

// The emulator's stand-in for a real rig's USB (RADUK_EMU_USB_RIG=1), so
// a scenario can draw the panel with a camera, a drive behind a hub and a
// mount on it: the layout of the 2026-12-21 log, one controller.
inline std::vector<Node> StandInRig(const std::string& mountPort) {
    auto mk = [](const char* id, const char* name, int port, Speed sp, bool sup, const char* svc) {
        Node n;
        n.id = id; n.name = name; n.port = port; n.speed = sp; n.superCapable = sup; n.service = svc;
        n.rootId = "PCI\\VEN_8086&DEV_STANDIN"; n.rootName = "Intel(R) USB 3.20 eXtensible Host Controller";
        ParseVidPid(n.id, n.vid, n.pid);
        return n;
    };
    std::vector<Node> v;
    v.push_back(mk("USB\\VID_03C3&PID_678B\\SI0", "ZWO ASI678MC Camera", 18, Speed::Super, true, "ASICAMUSB3"));
    v.push_back(mk("USB\\VID_03C3&PID_1F10\\SI1", "USB Input Device", 1, Speed::Full, false, "HidUsb"));
    Node m = mk("USB\\VID_067B&PID_23A3\\SI2", "Prolific PL2303GL USB Serial COM Port", 2, Speed::Full, false, "plser");
    m.comPort = mountPort.empty() ? "COM4" : mountPort;
    v.push_back(m);
    Node d = mk("USB\\VID_174C&PID_55AA\\SI3", "USB Attached SCSI (UAS) Mass Storage Device", 1, Speed::Super, true, "UASPStor");
    d.drives = "E:"; d.hubs = { { "USB\\VID_174C&PID_3074\\SIH", "USB hub", 21 } };
    v.push_back(d);
    v.push_back(mk("USB\\VID_046D&PID_C246\\SI4", "USB Composite Device", 8, Speed::Full, false, "usbccgp"));
    v.push_back(mk("USB\\VID_8087&PID_0032\\SI5", "Intel(R) Wireless Bluetooth(R)", 12, Speed::Full, false, "BTHUSB"));
    for (auto& n : v) n.role = Classify(n, m.comPort);
    return v;
}

// One line for the session log, per device.
inline std::string LogLine(const Node& n, int ctrlIndex) {
    char b[24];
    snprintf(b, sizeof(b), "%04X:%04X", n.vid, n.pid);
    return std::string(RoleName(n.role)) + " " + n.name + (n.drives.empty() ? "" : " " + n.drives) + " [" + b + "] " +
           SpeedText(n.speed) + (n.superCapable ? " (USB3-capable)" : "") + " at " + WhereText(n, ctrlIndex) +
           ", driver " + (n.service.empty() ? "none" : n.service) +
           (n.comPort.empty() ? "" : ", " + n.comPort) +
           (n.problem ? ", problem " + std::to_string(n.problem) : "") +
           (n.connStatus != 1 ? std::string(", port ") + ConnStatusText(n.connStatus) : "");
}

// ── telemetry.db rows (phase 196 schema version 3) ──────────

inline std::string HubPathText(const Node& n) {
    std::string o;
    for (const auto& h : n.hubs) { if (!o.empty()) o += " > "; o += h.name + " p" + std::to_string(h.portOnParent); }
    return o;
}

inline telemetry::Record DeviceRow(const Node& n, int ctrlIndex, long long tUtcMs, long long sessionId) {
    using telemetry::Value;
    telemetry::Record r;
    r.table = "usb_device";
    char vid[8], pid[8];
    snprintf(vid, sizeof(vid), "%04x", n.vid);
    snprintf(pid, sizeof(pid), "%04x", n.pid);
    std::string kids;
    for (const auto& c : n.childServices) { if (!kids.empty()) kids += ","; kids += c; }
    r.Set("session_id", sessionId > 0 ? Value::I(sessionId) : Value::N())
     .Set("t_utc_ms", Value::I(tUtcMs)).Set("instance", Value::T(n.id))
     .Set("role", Value::T(RoleKey(n.role))).Set("name", Value::T(n.name))
     .Set("vid", Value::T(vid)).Set("pid", Value::T(pid))
     .Set("speed", Value::T(SpeedKey(n.speed))).Set("super_capable", Value::I(n.superCapable ? 1 : 0))
     .Set("controller", Value::I(ctrlIndex)).Set("controller_name", Value::T(n.rootName))
     .Set("hub_path", Value::T(HubPathText(n))).Set("port", Value::I(n.port))
     .Set("driver", Value::T(n.service)).Set("child_driver", Value::T(kids))
     .Set("drives", Value::T(n.drives)).Set("com_port", Value::T(n.comPort))
     .Set("problem", Value::I(n.problem)).Set("conn_status", Value::T(ConnStatusText(n.connStatus)))
     .Set("source", Value::T("app"));
    return r;
}

// kind: arrive, remove, change, advice, scan_error.
inline telemetry::Record EventRow(const std::string& kind, const Node* n, const std::string& detail,
                                  long long tUtcMs, long long sessionId) {
    using telemetry::Value;
    telemetry::Record r;
    r.table = "usb_event";
    r.Set("session_id", sessionId > 0 ? Value::I(sessionId) : Value::N())
     .Set("t_utc_ms", Value::I(tUtcMs)).Set("kind", Value::T(kind))
     .Set("instance", n ? Value::T(n->id) : Value::N())
     .Set("role", n ? Value::T(RoleKey(n->role)) : Value::N())
     .Set("name", n ? Value::T(n->name) : Value::N())
     .Set("detail", Value::T(detail)).Set("source", Value::T("app"));
    return r;
}

} // namespace raduk::core::usb
