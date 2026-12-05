#pragma once
// ============================================================
// UsbScanWin.h -- phase 197.0: the USB tree as Windows sees it, and a
// watcher that rescans when something is plugged in or pulled
// ============================================================
//
// Fills core/UsbTelemetry.h's Node list from three Windows sources, all
// read-only:
//
//   CfgMgr32 (the device tree): every present device the USB bus driver
//     enumerated, its friendly name, its driver service, its port number
//     (CM_DRP_ADDRESS), whether Windows flags a problem, its parent chain
//     up through hubs to the root hub and the host controller above it,
//     and the drivers and COM port below it.
//   The hub driver (IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX and _V2
//     on each hub's interface): the speed each device negotiated, whether
//     it could run faster, and the port's connection status (over-current,
//     not enough power, failed enumeration...). These are answered from
//     the hub driver's own state. No descriptor is requested from a
//     device, so a scan puts no traffic on the bus.
//   Storage (IOCTL_STORAGE_GET_DEVICE_NUMBER on each volume and disk):
//     which drive letters live on which USB disk.
//
// The hub IOCTL layouts are declared here rather than taken from
// usbioctl.h, so the build needs nothing beyond the SDK's cfgmgr32.h and
// setupapi.h. They are the documented, packed layouts (USBView uses the
// same); tests/usb_telemetry.cpp checks the sizes and codes on Windows.
//
// UsbMonitor runs the scan on its own thread with a hidden window for
// WM_DEVICECHANGE: a plug or unplug rescans 0.7 s later (Windows sends a
// burst of messages per device); otherwise it rescans every 30 s to catch
// a problem code that appears without a plug event, and NOT while a
// recording runs (SetQuiet), so the recording path is never competing
// with it. The UI thread only copies the latest snapshot.
// ============================================================

#ifdef _WIN32

#include "UsbTelemetry.h"

#include <windows.h>
#include <cfgmgr32.h>
#include <setupapi.h>
#include <winioctl.h>
#include <dbt.h>

#include <atomic>
#include <cwctype>
#include <chrono>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _MSC_VER
#pragma comment(lib, "cfgmgr32.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "advapi32.lib")   // RegQueryValueExW, RegCloseKey (PortName)
#endif

namespace raduk::core::usb {

namespace win {

// GUID_DEVINTERFACE_USB_DEVICE, _USB_HUB and _DISK, spelled out so no
// translation unit has to own them through initguid.h.
inline const GUID kGuidUsbDevice = { 0xA5DCBF10, 0x6530, 0x11D2, { 0x90, 0x1F, 0x00, 0xC0, 0x4F, 0xB9, 0x51, 0xED } };
inline const GUID kGuidUsbHub    = { 0xF18A0E88, 0xC30C, 0x11D0, { 0x88, 0x15, 0x00, 0xA0, 0xC9, 0x06, 0xBE, 0xD8 } };
inline const GUID kGuidDisk      = { 0x53F56307, 0xB6BF, 0x11D0, { 0x94, 0xF2, 0x00, 0xA0, 0xC9, 0x1E, 0xFB, 0x8B } };

// CTL_CODE(FILE_DEVICE_USB = 0x22, function, METHOD_BUFFERED, FILE_ANY_ACCESS).
inline constexpr DWORD kIoctlNodeInfo   = (0x22u << 16) | (258u << 2);   // 0x220408
inline constexpr DWORD kIoctlConnInfoEx = (0x22u << 16) | (274u << 2);   // 0x220448
inline constexpr DWORD kIoctlConnInfoV2 = (0x22u << 16) | (279u << 2);   // 0x22045C

#pragma pack(push, 1)
struct DeviceDescriptor {
    UCHAR bLength, bDescriptorType;
    USHORT bcdUSB;
    UCHAR bDeviceClass, bDeviceSubClass, bDeviceProtocol, bMaxPacketSize0;
    USHORT idVendor, idProduct, bcdDevice;
    UCHAR iManufacturer, iProduct, iSerialNumber, bNumConfigurations;
};
struct ConnInfoEx {              // USB_NODE_CONNECTION_INFORMATION_EX, pipes not read
    ULONG ConnectionIndex;
    DeviceDescriptor DeviceDescriptor;
    UCHAR CurrentConfigurationValue;
    UCHAR Speed;                 // USB_DEVICE_SPEED: 0 low, 1 full, 2 high, 3 super
    BOOLEAN DeviceIsHub;
    USHORT DeviceAddress;
    ULONG NumberOfOpenPipes;
    ULONG ConnectionStatus;      // USB_CONNECTION_STATUS
};
struct ConnInfoV2 {              // USB_NODE_CONNECTION_INFORMATION_EX_V2
    ULONG ConnectionIndex;
    ULONG Length;
    ULONG SupportedUsbProtocols; // bit 0 USB 1.1, 1 USB 2.0, 2 USB 3.0
    ULONG Flags;                 // bit 0 operating at SS+, 1 SS capable, 2 operating at SSP, 3 SSP capable
};
#pragma pack(pop)
static_assert(sizeof(DeviceDescriptor) == 18, "USB_DEVICE_DESCRIPTOR is 18 bytes");
static_assert(sizeof(ConnInfoEx) == 35, "USB_NODE_CONNECTION_INFORMATION_EX fixed part is 35 bytes");
static_assert(sizeof(ConnInfoV2) == 16, "USB_NODE_CONNECTION_INFORMATION_EX_V2 is 16 bytes");

inline std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

inline std::wstring Prop(DEVINST dn, ULONG prop) {
    wchar_t buf[512];
    ULONG len = sizeof(buf);
    ULONG type = 0;
    if (CM_Get_DevNode_Registry_PropertyW(dn, prop, &type, buf, &len, 0) != CR_SUCCESS) return {};
    if (type != REG_SZ && type != REG_MULTI_SZ) return {};
    buf[511] = 0;
    return buf;
}
inline int PropDword(DEVINST dn, ULONG prop) {
    DWORD v = 0;
    ULONG len = sizeof(v);
    ULONG type = 0;
    if (CM_Get_DevNode_Registry_PropertyW(dn, prop, &type, &v, &len, 0) != CR_SUCCESS || type != REG_DWORD) return 0;
    return (int)v;
}
inline std::wstring DevId(DEVINST dn) {
    wchar_t buf[MAX_DEVICE_ID_LEN + 1] = {};
    if (CM_Get_Device_IDW(dn, buf, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS) return {};
    return buf;
}
inline std::wstring NameOf(DEVINST dn) {
    std::wstring n = Prop(dn, CM_DRP_FRIENDLYNAME);
    return n.empty() ? Prop(dn, CM_DRP_DEVICEDESC) : n;
}
inline std::wstring PortName(DEVINST dn) {
    HKEY hk = nullptr;
    if (CM_Open_DevNode_Key(dn, KEY_READ, 0, RegDisposition_OpenExisting, &hk, CM_REGISTRY_HARDWARE) != CR_SUCCESS)
        return {};
    wchar_t buf[64] = {};
    DWORD len = sizeof(buf) - sizeof(wchar_t), type = 0;
    std::wstring out;
    if (RegQueryValueExW(hk, L"PortName", nullptr, &type, (BYTE*)buf, &len) == ERROR_SUCCESS && type == REG_SZ)
        out = buf;
    RegCloseKey(hk);
    return out;
}
inline bool StartsWithI(const std::wstring& s, const wchar_t* p) {
    const size_t n = wcslen(p);
    return s.size() >= n && _wcsnicmp(s.c_str(), p, n) == 0;
}
inline bool ContainsI(const std::wstring& s, const wchar_t* p) {
    std::wstring a = s, b = p;
    for (auto& c : a) c = (wchar_t)towlower(c);
    for (auto& c : b) c = (wchar_t)towlower(c);
    return a.find(b) != std::wstring::npos;
}

// Disk device node -> its drive letters ("S:" or "E: F:").
inline std::map<DEVINST, std::string> DiskLetters() {
    std::map<DWORD, std::string> byNumber;
    const DWORD mask = GetLogicalDrives();
    for (int i = 2; i < 26; ++i) {   // C: onward; A: and B: are floppies
        if (!(mask & (1u << i))) continue;
        wchar_t root[] = { (wchar_t)(L'A' + i), L':', L'\\', 0 };
        const UINT t = GetDriveTypeW(root);
        if (t != DRIVE_REMOVABLE && t != DRIVE_FIXED) continue;
        wchar_t path[] = { L'\\', L'\\', L'.', L'\\', (wchar_t)(L'A' + i), L':', 0 };
        HANDLE h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        STORAGE_DEVICE_NUMBER sdn{};
        DWORD got = 0;
        if (DeviceIoControl(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &sdn, sizeof(sdn), &got, nullptr) &&
            sdn.DeviceType == FILE_DEVICE_DISK) {
            std::string& s = byNumber[sdn.DeviceNumber];
            if (!s.empty()) s += ' ';
            s += (char)('A' + i);
            s += ':';
        }
        CloseHandle(h);
    }
    std::map<DEVINST, std::string> out;
    if (byNumber.empty()) return out;
    HDEVINFO set = SetupDiGetClassDevsW(&kGuidDisk, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return out;
    SP_DEVICE_INTERFACE_DATA ifd{};
    ifd.cbSize = sizeof(ifd);
    for (DWORD k = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &kGuidDisk, k, &ifd); ++k) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &ifd, nullptr, 0, &need, nullptr);
        if (need == 0 || need > 4096) continue;
        std::vector<BYTE> buf(need);
        auto* det = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*)buf.data();
        det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        SP_DEVINFO_DATA dev{};
        dev.cbSize = sizeof(dev);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, det, need, nullptr, &dev)) continue;
        HANDLE h = CreateFileW(det->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        STORAGE_DEVICE_NUMBER sdn{};
        DWORD got = 0;
        if (DeviceIoControl(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &sdn, sizeof(sdn), &got, nullptr)) {
            auto it = byNumber.find(sdn.DeviceNumber);
            if (it != byNumber.end()) out[dev.DevInst] = it->second;
        }
        CloseHandle(h);
    }
    SetupDiDestroyDeviceInfoList(set);
    return out;
}

// Drivers, COM port and drive letters below a device, depth-limited.
inline void Descend(DEVINST dn, int depth, Node& n, const std::map<DEVINST, std::string>& disks) {
    if (depth > 6) return;
    DEVINST c = 0;
    if (CM_Get_Child(&c, dn, 0) != CR_SUCCESS) return;
    for (int guard = 0; guard < 64; ++guard) {
        const std::string svc = Narrow(Prop(c, CM_DRP_SERVICE));
        if (!svc.empty()) {
            bool have = false;
            for (const auto& s : n.childServices) have = have || Lower(s) == Lower(svc);
            if (!have) n.childServices.push_back(svc);
        }
        if (n.comPort.empty()) n.comPort = Narrow(PortName(c));
        auto it = disks.find(c);
        if (it != disks.end()) { if (!n.drives.empty()) n.drives += ' '; n.drives += it->second; }
        Descend(c, depth + 1, n, disks);
        DEVINST s = 0;
        if (CM_Get_Sibling(&s, c, 0) != CR_SUCCESS) break;
        c = s;
    }
}

inline std::wstring HubInterfacePath(const std::wstring& hubId) {
    ULONG len = 0;
    std::wstring id = hubId;
    if (CM_Get_Device_Interface_List_SizeW(&len, const_cast<LPGUID>(&kGuidUsbHub), id.data(),
                                           CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS || len <= 1)
        return {};
    std::vector<wchar_t> buf(len + 1, 0);
    if (CM_Get_Device_Interface_ListW(const_cast<LPGUID>(&kGuidUsbHub), id.data(), buf.data(), len,
                                      CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS)
        return {};
    return buf.data();   // the first interface
}

} // namespace win

// One scan. False with `error` set when the device list itself could not
// be read; a hub that cannot be opened only leaves its devices' speed
// unknown.
inline bool ScanUsb(std::vector<Node>& out, std::string& error) {
    using namespace win;
    out.clear();
    error.clear();

    ULONG len = 0;
    const ULONG flags = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    if (CM_Get_Device_ID_List_SizeW(&len, L"USB", flags) != CR_SUCCESS || len == 0) {
        error = "the USB device list could not be read";
        return false;
    }
    std::vector<wchar_t> ids(len + 1, 0);
    if (CM_Get_Device_ID_ListW(L"USB", ids.data(), len, flags) != CR_SUCCESS) {
        error = "the USB device list could not be read";
        return false;
    }

    struct Raw {
        DEVINST dn = 0, parent = 0;
        std::wstring id, name, service;
        int address = 0;
        bool hub = false, rootHub = false;
    };
    std::map<DEVINST, Raw> raw;
    for (const wchar_t* p = ids.data(); *p; p += wcslen(p) + 1) {
        DEVINST dn = 0;
        if (CM_Locate_DevNodeW(&dn, const_cast<DEVINSTID_W>(p), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) continue;
        Raw r;
        r.dn = dn;
        r.id = p;
        r.name = NameOf(dn);
        r.service = Prop(dn, CM_DRP_SERVICE);
        r.address = PropDword(dn, CM_DRP_ADDRESS);
        CM_Get_Parent(&r.parent, dn, 0);
        r.rootHub = ContainsI(r.id, L"ROOT_HUB");
        r.hub = r.rootHub || _wcsicmp(r.service.c_str(), L"usbhub") == 0 || _wcsicmp(r.service.c_str(), L"usbhub3") == 0;
        raw[dn] = r;
    }

    const auto disks = DiskLetters();

    // The chain from a node up to its root hub: external hubs (root side
    // first) and the controller above the root hub.
    auto place = [&](DEVINST parent, Node& n) {
        std::vector<HubHop> hops;
        DEVINST p = parent;
        for (int guard = 0; guard < 12; ++guard) {
            auto it = raw.find(p);
            if (it == raw.end() || !it->second.hub) break;
            if (it->second.rootHub) {
                DEVINST ctrl = 0;
                if (CM_Get_Parent(&ctrl, p, 0) == CR_SUCCESS) {
                    n.rootId = Narrow(DevId(ctrl));
                    n.rootName = Narrow(NameOf(ctrl));
                }
                break;
            }
            hops.insert(hops.begin(), HubHop{ Narrow(it->second.id), Narrow(it->second.name), it->second.address });
            p = it->second.parent;
        }
        n.hubs = std::move(hops);
    };

    // Devices: USB\VID_..., not an interface of a composite device, not a hub.
    std::map<DEVINST, std::vector<size_t>> byHub;   // parent hub -> indices into out
    for (const auto& [dn, r] : raw) {
        if (r.hub || !StartsWithI(r.id, L"USB\\VID_") || ContainsI(r.id, L"&MI_")) continue;
        auto pit = raw.find(r.parent);
        if (pit == raw.end() || !pit->second.hub) continue;   // a child of a composite device
        Node n;
        n.id = Narrow(r.id);
        n.name = Narrow(r.name);
        ParseVidPid(n.id, n.vid, n.pid);
        n.service = Narrow(r.service);
        n.port = r.address;
        ULONG status = 0, problem = 0;
        if (CM_Get_DevNode_Status(&status, &problem, dn, 0) == CR_SUCCESS && (status & DN_HAS_PROBLEM))
            n.problem = (int)problem;
        n.comPort = Narrow(PortName(dn));
        Descend(dn, 0, n, disks);
        place(r.parent, n);
        byHub[r.parent].push_back(out.size());
        out.push_back(std::move(n));
    }

    // Each hub once: the negotiated speed of its devices, and any port in
    // trouble with nothing (that Windows could name) behind it.
    for (const auto& [hubDn, hr] : raw) {
        if (!hr.hub) continue;
        const std::wstring path = HubInterfacePath(hr.id);
        if (path.empty()) continue;
        HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            h = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;

        BYTE nodeInfo[256] = {};
        DWORD got = 0;
        int ports = 0;
        if (DeviceIoControl(h, kIoctlNodeInfo, nodeInfo, sizeof(nodeInfo), nodeInfo, sizeof(nodeInfo), &got, nullptr) && got > 6)
            ports = nodeInfo[6];   // NodeType (4) + bDescriptorLength + bDescriptorType, then bNumberOfPorts

        std::map<int, size_t> devAtPort;
        for (size_t i : byHub[hubDn]) devAtPort[out[i].port] = i;

        for (int port = 1; port <= ports && port <= 127; ++port) {
            BYTE buf[1024] = {};
            auto* ci = (ConnInfoEx*)buf;
            ci->ConnectionIndex = (ULONG)port;
            if (!DeviceIoControl(h, kIoctlConnInfoEx, buf, sizeof(buf), buf, sizeof(buf), &got, nullptr)) continue;
            ConnInfoV2 v2{};
            v2.ConnectionIndex = (ULONG)port;
            v2.Length = sizeof(v2);
            v2.SupportedUsbProtocols = 0x7;
            const bool haveV2 = DeviceIoControl(h, kIoctlConnInfoV2, &v2, sizeof(v2), &v2, sizeof(v2), &got, nullptr) != 0;

            auto dit = devAtPort.find(port);
            if (dit != devAtPort.end()) {
                Node& n = out[dit->second];
                n.connStatus = (int)ci->ConnectionStatus;
                switch (ci->Speed) {
                case 0: n.speed = Speed::Low; break;
                case 1: n.speed = Speed::Full; break;
                case 2: n.speed = Speed::High; break;
                case 3: n.speed = Speed::Super; break;
                default: n.speed = Speed::Unknown;
                }
                if (haveV2) {
                    if (v2.Flags & 0x4) n.speed = Speed::SuperPlus;
                    else if ((v2.Flags & 0x1) && n.speed != Speed::SuperPlus) n.speed = Speed::Super;
                    n.superCapable = (v2.Flags & 0x2) != 0;
                }
                if (n.speed == Speed::Super || n.speed == Speed::SuperPlus) n.superCapable = true;
            } else if (ConnStatusIsTrouble((int)ci->ConnectionStatus) && !ci->DeviceIsHub) {
                Node n;
                n.portOnly = true;
                n.id = Narrow(hr.id) + "#port" + std::to_string(port);
                n.name = "port " + std::to_string(port);
                n.port = port;
                n.connStatus = (int)ci->ConnectionStatus;
                n.vid = ci->DeviceDescriptor.idVendor;
                n.pid = ci->DeviceDescriptor.idProduct;
                if (hr.rootHub) place(hubDn, n);
                else {
                    place(hr.parent, n);
                    n.hubs.push_back(HubHop{ Narrow(hr.id), Narrow(hr.name), hr.address });
                }
                out.push_back(std::move(n));
            }
        }
        CloseHandle(h);
    }
    return true;
}

// ── The watcher ─────────────────────────────────────────────

class UsbMonitor {
public:
    struct Snapshot {
        std::vector<Node> nodes;     // unclassified (role Other); the app classifies
        unsigned generation = 0;     // bumps on every completed scan
        std::string error;           // the last scan's failure, "" if it worked
    };

    UsbMonitor() = default;
    ~UsbMonitor() { Stop(); }
    UsbMonitor(const UsbMonitor&) = delete;
    UsbMonitor& operator=(const UsbMonitor&) = delete;

    // Starts the thread and its first scan. Idempotent.
    void Start() {
        if (m_thread.joinable()) return;
        m_quit = false;
        m_thread = std::thread([this] { Run(); });
    }

    // Stops and joins. Safe to call twice, and from the destructor.
    void Stop() {
        m_quit = true;
        if (HWND h = m_hwnd.load()) PostMessageW(h, WM_CLOSE, 0, 0);
        if (m_thread.joinable()) m_thread.join();
    }

    Snapshot Get() const {
        std::lock_guard<std::mutex> lk(m_mu);
        return m_snap;
    }
    unsigned Generation() const {
        std::lock_guard<std::mutex> lk(m_mu);
        return m_snap.generation;
    }

    // While recording: no periodic rescans (plug events still rescan).
    void SetQuiet(bool quiet) { m_quiet = quiet; }
    void RequestScan() { m_pendingAt = NowMs(); }

private:
    static long long NowMs() {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    void Scan() {
        std::vector<Node> nodes;
        std::string err;
        const bool ok = ScanUsb(nodes, err);
        std::lock_guard<std::mutex> lk(m_mu);
        if (ok) m_snap.nodes = std::move(nodes);   // a failed scan keeps the last good list
        m_snap.error = err;
        ++m_snap.generation;
        m_lastScan = NowMs();
    }

    static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = (UsbMonitor*)GetWindowLongPtrW(h, GWLP_USERDATA);
        switch (msg) {
        case WM_DEVICECHANGE:
            // Arrival, removal, and DBT_DEVNODES_CHANGED (a problem code,
            // a driver change): all rescan, once the burst settles.
            if (self && (wp == DBT_DEVICEARRIVAL || wp == DBT_DEVICEREMOVECOMPLETE || wp == DBT_DEVNODES_CHANGED))
                self->m_pendingAt = NowMs() + 700;
            return TRUE;
        case WM_TIMER:
            if (self) {
                const long long now = NowMs();
                const long long due = self->m_pendingAt.load();
                if ((due != 0 && now >= due) || (!self->m_quiet && now - self->m_lastScan >= 30000)) {
                    self->m_pendingAt = 0;
                    self->Scan();
                }
            }
            return 0;
        case WM_CLOSE:
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(h, msg, wp, lp);
    }

    void Run() {
        static const wchar_t* kClass = L"RadukUsbWatch";
        WNDCLASSW wc{};
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kClass;
        RegisterClassW(&wc);   // fails harmlessly if already registered
        // A hidden top-level window (never shown), so it also receives the
        // DBT_DEVNODES_CHANGED broadcast a message-only window would not.
        HWND h = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, L"", WS_POPUP, 0, 0, 0, 0,
                                 nullptr, nullptr, wc.hInstance, nullptr);
        if (!h) {
            Scan();   // no hot-plug, but one list
            return;
        }
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)this);
        DEV_BROADCAST_DEVICEINTERFACE_W f{};
        f.dbcc_size = sizeof(f);
        f.dbcc_devicetype = DBT_DEVTYP_DEVICEINTERFACE;
        f.dbcc_classguid = win::kGuidUsbDevice;
        HDEVNOTIFY note = RegisterDeviceNotificationW(h, &f, DEVICE_NOTIFY_WINDOW_HANDLE);
        SetTimer(h, 1, 250, nullptr);
        m_hwnd = h;
        Scan();
        // Stop() may have run before m_hwnd was set: it could not post.
        if (m_quit) PostMessageW(h, WM_CLOSE, 0, 0);
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        m_hwnd = nullptr;
        if (note) UnregisterDeviceNotification(note);
        // The window is already destroyed (WM_CLOSE); its timer went with it.
    }

    std::thread m_thread;
    std::atomic<bool> m_quit{false};
    std::atomic<bool> m_quiet{false};
    std::atomic<HWND> m_hwnd{nullptr};
    std::atomic<long long> m_pendingAt{0};
    long long m_lastScan = 0;   // monitor thread only
    mutable std::mutex m_mu;
    Snapshot m_snap;
};

} // namespace raduk::core::usb

#endif // _WIN32
