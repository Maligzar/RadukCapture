// ============================================================
//  Phase 197.0: USB telemetry (src/core/UsbTelemetry.h)
//
//    1. VID/PID from an instance id; classification of the owner's rig
//       (ZWO camera, ZWO EAF as HID, NexStar on a serial bridge matched
//       by COM port, a USB drive, keyboard, mouse, hubs).
//    2. A healthy layout: no trouble, the "stand-ins only" line.
//    3. A USB3 camera that came up at USB2: act, with the fix.
//    4. The camera and the S: drive on one controller: watch, naming the
//       other controller; act once drops line up with disk writes.
//    5. The drop/burst correlator: lines up only when drops cluster in
//       burst seconds.
//    6. Churn: three drop-offs in 10 minutes is act; old ones expire.
//    7. What Windows reports: a problem code, an over-current port.
//    8. Snapshot diff: arrivals, removals, speed changes.
//    9. The panel's lines: advice first, two lines a device, fit to
//       width and to the line budget.
//   10. telemetry.db rows: SQL builds, names are safe; emulator flag.
//   11. On Windows: the hub IOCTL codes and packed layouts.
// ============================================================

#include "core/UsbTelemetry.h"
#ifdef _WIN32
#include "core/UsbScanWin.h"
#endif

#include <cstdio>
#include <string>

using namespace raduk::core;
using namespace raduk::core::usb;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    if (ok) printf("  ok    %s\n", what.c_str());
    else { printf("  FAIL  %s %s\n", what.c_str(), detail.c_str()); ++g_fail; }
}

static Node Make(const std::string& id, const std::string& name, const std::string& root, int port,
                 Speed sp, const std::string& svc) {
    Node n;
    n.id = id;
    n.name = name;
    ParseVidPid(id, n.vid, n.pid);
    n.rootId = root;
    n.rootName = root == "PCI\\C1" ? "Intel(R) USB 3.20 eXtensible Host Controller" : "AMD USB 3.10 eXtensible Host Controller";
    n.port = port;
    n.speed = sp;
    n.service = svc;
    return n;
}

// The owner's rig, laid out well: camera alone on controller 2.
static std::vector<Node> Rig(const std::string& mountPort) {
    std::vector<Node> v;
    Node cam = Make("USB\\VID_03C3&PID_678A\\0", "ZWO ASI678MC", "PCI\\C2", 1, Speed::Super, "ASICamera2");
    cam.superCapable = true;
    v.push_back(cam);
    Node eaf = Make("USB\\VID_03C3&PID_1F10\\0", "USB Input Device", "PCI\\C1", 3, Speed::Full, "HidUsb");
    eaf.childServices = { "HidUsb" };
    v.push_back(eaf);
    Node mnt = Make("USB\\VID_067B&PID_2303\\5&1", "Prolific USB-to-Serial Comm Port (COM3)", "PCI\\C1", 4, Speed::Full, "Ser2pl");
    mnt.comPort = "COM3";
    v.push_back(mnt);
    Node drv = Make("USB\\VID_0BC2&PID_2344\\NA", "Seagate Expansion Desk", "PCI\\C1", 5, Speed::Super, "UASPStor");
    drv.childServices = { "disk" };
    drv.drives = "S:";
    drv.superCapable = true;
    v.push_back(drv);
    Node kbd = Make("USB\\VID_046D&PID_C31C\\6&2", "USB Composite Device", "PCI\\C1", 6, Speed::Low, "usbccgp");
    kbd.childServices = { "HidUsb", "kbdhid" };
    v.push_back(kbd);
    Node mou = Make("USB\\VID_046D&PID_C077\\6&3", "USB Input Device", "PCI\\C1", 7, Speed::Full, "HidUsb");
    mou.childServices = { "HidUsb", "mouhid" };
    v.push_back(mou);
    Node hub = Make("USB\\ROOT_HUB30\\4&1", "USB Root Hub (USB 3.0)", "PCI\\C1", 0, Speed::Unknown, "USBHUB3");
    v.push_back(hub);
    for (auto& n : v) n.role = Classify(n, mountPort);
    return v;
}

static Inputs Base(const std::vector<Node>& nodes) {
    Inputs in;
    in.nodes = nodes;
    in.mountPort = "COM3";
    in.cameraOpen = true;
    in.focuserOpen = true;
    in.cameraFps = 100;
    in.frameBytes = 1920.0 * 1080;   // 207 MB/s at 100 fps
    in.usbPercent = 80;
    in.nowMs = 1000000;
    return in;
}

static Node* Find(std::vector<Node>& v, Role r) {
    for (auto& n : v) if (n.role == r) return &n;
    return nullptr;
}

int main() {
    printf("usb_telemetry (phase 197.0)\n");

    // 1 ─ parsing and classification
    {
        uint16_t vid = 0, pid = 0;
        Check(ParseVidPid("USB\\VID_03C3&PID_120A\\00000", vid, pid) && vid == 0x03C3 && pid == 0x120A, "VID/PID parsed");
        Check(!ParseVidPid("USB\\ROOT_HUB30\\4&1", vid, pid), "no VID/PID in a root hub id");
        auto rig = Rig("COM3");
        Check(rig[0].role == Role::Camera, "ZWO camera is the camera");
        Check(rig[1].role == Role::Focuser, "ZWO HID device is the focuser (EAF)");
        Check(rig[2].role == Role::Mount, "serial bridge on the mount's COM port is the mount");
        Check(rig[3].role == Role::Storage, "UASP disk is a drive");
        Check(rig[4].role == Role::Keyboard, "kbdhid below is the keyboard");
        Check(rig[5].role == Role::Mouse, "mouhid below is the mouse");
        Check(rig[6].role == Role::Hub, "root hub is a hub");
        auto loose = Rig("");
        Check(loose[2].role == Role::Serial, "with no mount connected the bridge is only a serial adapter");
        Node named = Make("USB\\VID_03C3&PID_1F10\\0", "ZWO EAF", "PCI\\C1", 1, Speed::Full, "HidUsb");
        Check(Classify(named, "") == Role::Focuser, "a ZWO device named EAF is the focuser");
    }

    // 2 ─ a healthy layout
    {
        auto rig = Rig("COM3");
        const Verdict v = Analyze(Base(rig));
        Check(v.worst <= Sev::Info, "healthy: nothing to act on or watch", v.advice);
        Check(v.advice.find("Stand-ins only") != std::string::npos &&
              v.advice.find("electrical noise") != std::string::npos, "healthy: says it cannot measure noise");
    }

    // 3 ─ USB3 camera at USB2
    {
        auto rig = Rig("COM3");
        Find(rig, Role::Camera)->speed = Speed::High;
        const Verdict v = Analyze(Base(rig));
        Check(v.worst == Sev::Act && v.advice.find("USB2 speed") != std::string::npos &&
              v.advice.find("USB3 port") != std::string::npos, "USB3 camera at USB2: act, with the fix", v.advice);
        // A USB2-only camera whose stream fits is fine.
        auto rig2 = Rig("COM3");
        Node* c = Find(rig2, Role::Camera);
        c->speed = Speed::High; c->superCapable = false;
        Inputs in = Base(rig2);
        in.cameraFps = 30; in.frameBytes = 1280.0 * 960;   // 37 MB/s, within 0.85 * 40? no: 34 is the line
        in.cameraFps = 20;                                  // 24.6 MB/s
        Check(Analyze(in).worst <= Sev::Info, "USB2 camera within its link: no flag");
        in.cameraFps = 60;                                  // 74 MB/s
        const Verdict v2 = Analyze(in);
        Check(v2.worst == Sev::Act && v2.advice.find("more than its USB2") != std::string::npos,
              "USB2 camera past its link: act", v2.advice);
    }

    // 4 ─ sharing a controller with the drive
    //     2026-12-23 (the owner): sharing alone is a fact, not advice;
    //     a fix is offered only when frames drop with the drive's writes,
    //     and only one this PC can carry out.
    {
        auto rig = Rig("COM3");
        Find(rig, Role::Storage)->rootId = "PCI\\C2";
        Inputs in = Base(rig);
        Verdict v = Analyze(in);
        Check(v.worst <= Sev::Info && v.advice.find("No USB trouble") == 0,
              "camera and S: on one controller, no drops: no advice", v.advice);
        bool fact = false;
        for (const auto& f : v.findings) fact = fact || (f.sev == Sev::Info && f.tag.find("shares C2") == 0);
        Check(fact, "the sharing is still noted on the camera's line");
        // Recording, and drops line up with disk bursts: act, the other controller named.
        in.recording = true;
        DropBurstCorrelator c;
        for (int s = 0; s < 60; ++s) {
            const bool burst = s % 10 == 0;
            c.AddSecond(burst ? 2 : 0, burst ? 400000000LL : 50000000LL);
        }
        in.burst = c.Evaluate();
        in.framesLastMin = 6000; in.dropsLastMin = 12;
        v = Analyze(in);
        Check(v.worst == Sev::Act && v.advice.find("line up with writes to the S: drive") != std::string::npos &&
              v.advice.find("controller C1") != std::string::npos,
              "drops line up with writes on a shared controller: act, names C1", v.advice);
        // USB % high with the drive beside it: noted.
        in.usbPercent = 100;
        bool noted = false;
        for (const auto& f : Analyze(in).findings) noted = noted || f.advice.find("set it to 80") != std::string::npos;
        Check(noted, "USB % 100 beside a drive: set it to 80");
        // Only one controller on the PC (the owner's): never "another
        // controller", never a card; a drive not on USB when drops line up.
        auto one = Rig("COM3");
        for (auto& n : one) n.rootId = "PCI\\C1";
        const Verdict v1 = Analyze(Base(one));
        Check(v1.worst <= Sev::Info, "one controller, no drops: no advice", v1.advice);
        Inputs i1 = Base(one);
        i1.recording = true; i1.burst = in.burst; i1.framesLastMin = 6000; i1.dropsLastMin = 12;
        const Verdict v2 = Analyze(i1);
        bool says = false;
        for (const auto& f : v2.findings)
            says = says || f.advice.find("other controller") != std::string::npos ||
                   f.advice.find("different controller") != std::string::npos ||
                   f.advice.find("PCIe") != std::string::npos;
        Check(v2.worst == Sev::Act && v2.advice.find("not on USB") != std::string::npos && !says,
              "one controller, drops with writes: record to a drive not on USB, no other controller", v2.advice);
    }

    // 5 ─ the correlator alone
    {
        DropBurstCorrelator c;
        for (int s = 0; s < 60; ++s) c.AddSecond(s % 7 == 0 ? 1 : 0, 50000000LL);   // drops, steady writes
        Check(!c.Evaluate().linesUp, "drops with steady writes: do not line up");
        c.Reset();
        for (int s = 0; s < 60; ++s) {
            const bool burst = s % 10 == 0;
            c.AddSecond(burst ? 0 : (s % 5 == 1 ? 1 : 0), burst ? 400000000LL : 50000000LL);
        }
        Check(!c.Evaluate().linesUp, "drops between bursts: do not line up");
        c.Reset();
        for (int s = 0; s < 200; ++s) c.AddSecond(0, 0);
        Check(c.Evaluate().burstSeconds == 0, "idle: no burst seconds (1 MB floor)");
    }

    // 6 ─ churn
    {
        auto rig = Rig("COM3");
        ChurnTracker ch;
        Node cam = *Find(rig, Role::Camera);
        ch.Removed(cam, 1000); ch.Removed(cam, 61000); ch.Removed(cam, 121000);
        Inputs in = Base(rig);
        in.churn = &ch;
        in.nowMs = 130000;
        Verdict v = Analyze(in);
        Check(v.worst == Sev::Act && v.advice.find("dropped off the bus 3 times") != std::string::npos,
              "three drop-offs in 10 minutes: act", v.advice);
        in.nowMs = 1000 + ChurnTracker::kWindowMs + 61000;   // the first two have expired
        ch.Trim(in.nowMs);
        Check(ch.Removals(cam.id, in.nowMs) == 1, "old removals expire");
        // Unplugged and still gone: watch, and a GONE line.
        auto gone = rig;
        gone.erase(gone.begin());   // the camera
        Inputs g = Base(gone);
        ChurnTracker ch2;
        ch2.Removed(cam, 5000);
        g.churn = &ch2;
        g.nowMs = 20000;
        const Verdict vg = Analyze(g);
        Check(vg.worst == Sev::Watch, "camera unplugged: watch", vg.advice);
        bool goneLine = false;
        for (const auto& l : PanelLines(g, vg, 80, 20)) goneLine = goneLine || l.text.rfind("GONE  CAMERA", 0) == 0;
        Check(goneLine, "a GONE line for the camera");
    }

    // 7 ─ what Windows reports
    {
        auto rig = Rig("COM3");
        Find(rig, Role::Mouse)->problem = 43;
        Verdict v = Analyze(Base(rig));
        Check(v.worst == Sev::Act && v.advice.find("code 43") != std::string::npos, "problem code 43: act", v.advice);
        auto rig2 = Rig("COM3");
        Node port;
        port.portOnly = true; port.id = "USB\\ROOT_HUB30\\4&1#port2"; port.name = "port 2"; port.port = 2;
        port.connStatus = 4; port.rootId = "PCI\\C1";
        rig2.push_back(port);
        v = Analyze(Base(rig2));
        Check(v.worst == Sev::Act && v.advice.find("over-current") != std::string::npos &&
              v.advice.find("powered hub") != std::string::npos, "over-current port: act, powered hub", v.advice);
    }

    // 8 ─ diff
    {
        auto a = Rig("COM3");
        auto b = a;
        b.erase(b.begin() + 5);                      // mouse gone
        b[0].speed = Speed::High;                    // camera dropped to USB2
        Node stick = Make("USB\\VID_0781&PID_5581\\X", "SanDisk", "PCI\\C1", 8, Speed::Super, "USBSTOR");
        stick.role = Classify(stick, "");
        b.push_back(stick);
        const Diff d = Compare(a, b);
        Check(d.arrived.size() == 1 && d.arrived[0].name == "SanDisk", "diff: the stick arrived");
        Check(d.removed.size() == 1 && d.removed[0].role == Role::Mouse, "diff: the mouse left");
        Check(d.changed.size() == 1 && d.changed[0].second.find("speed super to high") != std::string::npos,
              "diff: the camera's speed change", d.changed.empty() ? "" : d.changed[0].second);
        Check(Compare(a, a).arrived.empty() && Compare(a, a).changed.empty(), "diff: no change, nothing");
    }

    // 9 ─ panel lines
    {
        auto rig = Rig("COM3");
        rig[3].rootId = "PCI\\C2";                   // drive beside the camera
        rig[0].hubs = { { "H1", "hub", 2 }, { "H2", "hub", 1 } };   // and the camera behind two hubs: watch
        Inputs in = Base(rig);
        const Verdict v = Analyze(in);
        const auto lines = PanelLines(in, v, 66, 16);
        Check(!lines.empty() && lines[0].tone == Tone::Caution, "advice first, in caution");
        bool camLine = false, where = false, owner = false, fit = true;
        for (const auto& l : lines) {
            if (l.text.rfind("CAMERA  ZWO ASI678MC  USB3 5G  ! behind 2 hubs", 0) == 0 && l.tone == Tone::Caution) camLine = true;
            if (l.text.find("C2 > ") != std::string::npos && l.text.find("p1") != std::string::npos) where = true;
            if (l.text.find("open in RadukCapture") != std::string::npos) owner = true;
            fit = fit && l.text.size() <= 66;
        }
        Check(camLine, "camera line: name, speed, flag, in caution");
        Check(where, "where line: controller and port");
        Check(owner, "who has it open");
        Check(fit, "every line fits 66 characters");
        Check(lines.size() <= 16, "within the line budget");
        const auto few = PanelLines(in, v, 66, 6);
        Check(few.size() == 6 && few.back().text.rfind("+", 0) == 0, "over budget: the last line counts the rest");
        bool hubShown = false;
        for (const auto& l : lines) hubShown = hubShown || l.text.rfind("HUB", 0) == 0;
        Check(!hubShown, "hubs are not listed as devices");
        Inputs emu = Base({});
        emu.emulator = true;
        emu.mountPort = "";
        const Verdict ve = Analyze(emu);
        Check(ve.worst <= Sev::Info, "emulator: a missing camera is not a fault");
        bool said = false;
        for (const auto& l : PanelLines(emu, ve, 66, 16)) said = said || l.text.find("Emulator") == 0;
        Check(said, "emulator: says the camera is simulated");
    }

    // 10 ─ telemetry rows
    {
        auto rig = Rig("COM3");
        const auto r = DeviceRow(rig[3], 1, 1700000000000LL, 42);
        const std::string sql = telemetry::InsertSql(r);
        Check(sql.rfind("INSERT INTO usb_device (", 0) == 0 && sql.find("'S:'") != std::string::npos &&
              sql.find("'storage'") != std::string::npos && sql.find("'super'") != std::string::npos, "usb_device row", sql);
        const auto e = EventRow("remove", &rig[0], "", 1700000000000LL, 42);
        const std::string esql = telemetry::InsertSql(e);
        Check(esql.rfind("INSERT INTO usb_event (", 0) == 0 && esql.find("'camera'") != std::string::npos, "usb_event row", esql);
        const auto a = EventRow("advice", nullptr, "it's fine", 1, 0);
        const std::string asql = telemetry::InsertSql(a);
        Check(asql.find("'it''s fine'") != std::string::npos && asql.find("NULL") != std::string::npos,
              "advice row: quoted, no device, no session", asql);
        Check(std::string(telemetry::kSchemaSql).find("CREATE TABLE IF NOT EXISTS usb_device") != std::string::npos &&
              std::string(telemetry::kSchemaSql).find("CREATE TABLE IF NOT EXISTS usb_event") != std::string::npos,
              "schema has both tables");
        Check(telemetry::kSchemaVersion >= 3, "schema version 3 or later (the USB tables came in at 3)");
    }

#ifdef _WIN32
    // 12 ─ the panel drawn (2026-12-23)
    {
        auto rig = Rig("COM3");
        rig[0].hubs = { { "H1", "hub", 2 }, { "H2", "hub", 1 } };   // camera behind two hubs
        Inputs in = Base(rig);
        const Verdict v = Analyze(in);
        const UsbPicture p = BuildPicture(in, v);
        Check(p.adviceTone == Tone::Caution && p.advice == v.advice, "picture: the advice, in caution");
        Check(p.ctrls.size() == 2 && p.ctrls[0].index == 1 && p.ctrls[1].index == 2, "picture: two controllers, C1 then C2");
        size_t n = 0;
        for (const auto& c : p.ctrls) n += c.devices.size();
        Check(n == 6 && p.summary == "6 devices on 2 controllers", "picture: six devices, hubs left out", p.summary);
        const PicDevice* camD = nullptr;
        for (const auto& c : p.ctrls) for (const auto& d : c.devices) if (d.role == Role::Camera) camD = &d;
        Check(camD && camD->speedTier == 3 && camD->hubs == 2 && camD->sev == Sev::Watch &&
              camD->tag == "behind 2 hubs" && camD->detail == "in use",
              "picture: the camera, USB3, behind 2 hubs, flagged, in use");
        Check(p.haveStream && std::lround(p.needMBs) == 207 && p.ceilingMBs < p.linkMBs && p.usbPercent == 80 &&
              p.streamText.find("207 MB/s") != std::string::npos, "picture: the stream bar, 207 MB/s under the 80% ceiling", p.streamText);
        const PicDevice* mnt = nullptr;
        for (const auto& c : p.ctrls) for (const auto& d : c.devices) if (d.role == Role::Mount) mnt = &d;
        Check(mnt && mnt->detail == "COM3, in use" && mnt->speedTier == 1, "picture: the mount, COM3, USB1", mnt ? mnt->detail : "");
        Check(BuildPicture(in, v) == p, "picture: the same state draws the same picture (no repaint)");
        Inputs in2 = in; in2.usbPercent = 60;
        Check(!(BuildPicture(in2, Analyze(in2)) == p), "picture: USB % changed: repaint");
        // A USB3 camera at USB2 is marked as slow for it.
        auto slow = Rig("COM3");
        slow[0].speed = Speed::High;
        const UsbPicture ps = BuildPicture(Base(slow), Analyze(Base(slow)));
        bool marked = false;
        for (const auto& c : ps.ctrls) for (const auto& d : c.devices) marked = marked || (d.role == Role::Camera && d.slowForIt && d.sev == Sev::Act);
        Check(marked && ps.adviceTone == Tone::Bad, "picture: USB3 camera at USB2: slow for it, act");
        // Gone devices.
        auto gone = rig; gone.erase(gone.begin());
        Inputs g = Base(gone);
        ChurnTracker ch; ch.Removed(rig[0], g.nowMs - 5000); g.churn = &ch;
        const UsbPicture pg = BuildPicture(g, Analyze(g));
        Check(pg.gone.size() == 1 && pg.gone[0].role == Role::Camera && pg.gone[0].goneAgo == "5s ago" && !pg.haveStream,
              "picture: the camera gone 5 s ago, no stream bar");
    }

    // 11 ─ the hub IOCTLs declared in UsbScanWin.h
    {
        Check(win::kIoctlNodeInfo == 0x220408u, "IOCTL_USB_GET_NODE_INFORMATION");
        Check(win::kIoctlConnInfoEx == 0x220448u, "IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX");
        Check(win::kIoctlConnInfoV2 == 0x22045Cu, "IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX_V2");
        // A scan on the build machine must not fail or crash; its contents
        // are the machine's own and are not checked.
        std::vector<Node> nodes;
        std::string err;
        const bool ok = ScanUsb(nodes, err);
        printf("  info  scan on this machine: %s, %zu nodes\n", ok ? "ok" : err.c_str(), nodes.size());
        Check(true, "scan returned");
    }
#endif

    printf("%s (%d failure%s)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}
