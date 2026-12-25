// eaf_bluetooth: the EAF on Bluetooth while its cable is out, back on USB
// when it is in, and its battery on screen (phase 222, the owner's asks of
// 2026-12-24).
//
//   1. The record: the Bluetooth name read over USB, saved and loaded.
//   2. Which scanned device is ours: by name, by address, the only EAF.
//   3. FindEafLink through a fake SDK: USB first; Bluetooth only when
//      allowed; a failed scan or connect says why.
//   4. Pacing: Bluetooth tries at 10, 20, 40 s, then each minute; the
//      cable seen twice running before going back, and never while the
//      motor moves or autofocus runs.
//   5. The battery: shades, one notice per level, re-armed by a charge.
//   6. The emulated EAF with Bluetooth (RADUK_EMU_EAF_BLE=1), unplugged at
//      3 s and back at 15 s, through the app's own recovery timing: the
//      reads fail, Bluetooth takes over at the same number, nothing moves,
//      a move works on Bluetooth, and it goes back to USB by itself.
//      Must run in its own process (the emulated device lives as long).
#define RADUK_EMULATOR 1
#include "core/EAFEmulator.h"
#include "core/EafLink.h"
#include "core/FocuserTrust.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::core;
namespace fs = std::filesystem;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-64s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static double Since(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

struct FakePort : IEafLinkPort {
    bool usbThere = false;
    std::string usbSerial = "00001051db30537c";
    std::vector<BleSeen> around;
    bool connectOk = true;
    int usbFinds = 0, scans = 0, connects = 0;
    bool UsbFind(const std::string& serial, int& id) override {
        ++usbFinds;
        if (!usbThere || (!serial.empty() && serial != usbSerial)) return false;
        id = 0; return true;
    }
    std::vector<BleSeen> BleScan(int) override { ++scans; return around; }
    bool BleConnect(const BleSeen&, int& id, std::string& why) override {
        ++connects;
        if (!connectOk) { why = "EAFBLEConnect error 52"; return false; }
        id = 7; return true;
    }
};

int main() {
    printf("The EAF on Bluetooth while its cable is out (phase 222)\n");
    const fs::path dir = fs::temp_directory_path() / "raduk_eaf_bluetooth";
    std::error_code ec; fs::remove_all(dir, ec); fs::create_directories(dir, ec);

    printf("  1. the record\n");
    {
        const std::string p = (dir / "eaf_bluetooth.ini").string();
        Check(!EafBleRecord::Load(p).Known(), "no file: nothing known");
        EafBleRecord r; r.name = "EAF_1051"; r.address = "C0:FF:EE:00:12:34";
        Check(r.Save(p), "saved");
        const EafBleRecord l = EafBleRecord::Load(p);
        Check(l.name == "EAF_1051" && l.address == "C0:FF:EE:00:12:34", "and loaded back", l.name + " " + l.address);
    }

    printf("  2. which device is ours\n");
    {
        const std::vector<BleSeen> seen = { {"Phone", "AA", -40}, {"EAF_2222", "BB", -70}, {"EAF_1051", "CC", -60} };
        EafBleRecord r; r.name = "EAF_1051";
        Check(PickBleDevice(seen, r) == 2, "the remembered name");
        r.name = "EAF_renamed"; r.address = "BB";
        Check(PickBleDevice(seen, r) == 1, "renamed since: the remembered address");
        r.address = "ZZ";
        Check(PickBleDevice(seen, r) == -1, "neither: none, not a stranger's EAF");
        EafBleRecord none;
        Check(PickBleDevice(seen, none) == -1, "no record and two EAFs in range: none");
        const std::vector<BleSeen> one = { {"Phone", "AA", -40}, {"eaf_1051", "CC", -60} };
        Check(PickBleDevice(one, none) == 1, "no record and one EAF in range: that one");
    }

    printf("  3. USB first, then Bluetooth\n");
    {
        EafBleRecord r; r.name = "EAF_1051";
        FakePort port; port.usbThere = true; port.around = { {"EAF_1051", "CC", -60} };
        EafLinkFound f = FindEafLink(port, port.usbSerial, true, r);
        Check(f.kind == EafLinkKind::Usb && port.scans == 0, "the cable in: USB, no scan");
        port.usbThere = false;
        f = FindEafLink(port, port.usbSerial, false, r);
        Check(f.kind == EafLinkKind::None && port.scans == 0, "Bluetooth off (EafBluetooth=0): no scan", f.why);
        f = FindEafLink(port, port.usbSerial, true, r);
        Check(f.kind == EafLinkKind::Bluetooth && f.id == 7 && f.dev.name == "EAF_1051", "the cable out: Bluetooth",
              f.dev.name);
        port.around.clear();
        f = FindEafLink(port, port.usbSerial, true, r);
        Check(f.kind == EafLinkKind::None && f.why.find("not found by a Bluetooth scan") != std::string::npos,
              "out of range: says so", f.why);
        port.around = { {"EAF_1051", "CC", -60} }; port.connectOk = false;
        f = FindEafLink(port, port.usbSerial, true, r);
        Check(f.kind == EafLinkKind::None && f.why.find("error 52") != std::string::npos, "a failed connect: says why", f.why);
        port.usbThere = true; port.usbSerial = "someone_else";
        port.connectOk = true;
        f = FindEafLink(port, "00001051db30537c", true, r);
        Check(f.kind == EafLinkKind::Bluetooth, "another EAF on USB is not ours: Bluetooth to ours");
    }

    printf("  4. pacing\n");
    {
        EafBleRetry r;
        Check(r.Due(0), "the first try at once");
        r.Failed(0);
        Check(!r.Due(9999) && r.Due(10000), "after a failure: 10 s");
        r.Failed(10000);
        Check(!r.Due(29999) && r.Due(30000), "then 20 s");
        r.Failed(30000);
        Check(r.Due(70000) && !r.Due(69999), "then 40 s");
        r.Failed(70000); r.Failed(130000);
        Check(!r.Due(189999) && r.Due(190000), "then once a minute", std::to_string(r.WaitMs(130000)));
        r.Reset();
        Check(r.Due(0), "found: from the start again");

        EafUsbReturn u;
        Check(u.CheckDue(0), "on Bluetooth: looks for the cable at once");
        u.Checked(0, true);
        Check(!u.CheckDue(4999) && u.CheckDue(5000), "then every 5 s");
        Check(!u.Ready(false, false), "seen once: not yet (a cable half in)");
        u.Checked(5000, true);
        Check(u.Ready(false, false), "seen twice running: go back");
        Check(!u.Ready(true, false) && !u.Ready(false, true), "but not while it moves, nor during autofocus");
        u.Checked(10000, false);
        Check(!u.Ready(false, false) && u.Seen() == 0, "gone again: start over");
    }

    printf("  5. the battery\n");
    {
        Check(EafBatteryShade(-1) == -1 && EafBatteryShade(80) == 0 && EafBatteryShade(25) == 1 &&
              EafBatteryShade(10) == 2, "no reading, plenty, low at 25%, very low at 10%");
        EafBatteryWatch w;
        int said = 0;
        for (int p : { 80, 60, 40, 30, 26 }) said += w.OnReading(p) ? 1 : 0;
        Check(said == 0, "above 25%: no notice");
        Check(w.OnReading(25) == 25, "at 25%: plug it in soon");
        Check(w.OnReading(24) == 0 && w.OnReading(20) == 0, "said once, not every minute");
        Check(w.OnReading(10) == 10, "at 10%: plug it in now");
        Check(w.OnReading(9) == 0 && w.OnReading(-1) == 0, "said once; no reading says nothing");
        Check(w.OnReading(28) == 0 && w.OnReading(25) == 0, "charged only to 28%: 25% not said again");
        Check(w.OnReading(31) == 0 && w.OnReading(25) == 25, "charged past 30%: said again next time");
        EafBatteryWatch fresh;
        Check(fresh.OnReading(5) == 10, "starting at 5%: the urgent notice, not both");
        const std::string n = EafBatteryNotice(10, 8, true);
        Check(n.find("8%") != std::string::npos && n.find("now") != std::string::npos &&
              n.find("Bluetooth") != std::string::npos, "the notice says the figure and what to do", n);
    }

    printf("  6. the emulated EAF, unplugged at 3 s, back at 15 s\n");
    {
        _putenv("RADUK_EMU_EAF_BLE=1");
        _putenv("RADUK_EMU_EAF_BATTERY=64");
        _putenv("RADUK_EMU_FAULT=eaf-drop@3+12");
        const std::string mem = (dir / "focuser_position.ini").string();
        const std::string ble = (dir / "emu_bluetooth.ini").string();
        EAFFocuser f;
        f.SetPositionMemory(mem);
        f.SetBluetooth(true, ble);
        Check(f.Open(0), "opens on USB");
        _putenv("RADUK_EMU_FAULT=");
        Check(f.LinkName() == "USB", "on USB", f.LinkName());
        Check(EafBleRecord::Load(ble).name == "EAF_EMU", "its Bluetooth name remembered from USB", EafBleRecord::Load(ble).name);
        Check(f.BatteryPercent() == 64, "its battery read", std::to_string(f.BatteryPercent()));
        Check(f.MoveTo(f.GetPosition() + 300), "a move on USB");
        for (int i = 0; i < 200 && (f.IsMoving() || f.ApproachPending()); ++i) {
            f.Service(); std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        const int was = f.GetPosition();
        f.ResetExcursion();

        FocuserRecovery rec;
        const auto t0 = std::chrono::steady_clock::now();
        bool readFailed = false, onBt = false;
        double btAt = 0;
        int refused = 0;
        while (Since(t0) < 14.0 && !onBt) {
            int at = 0;
            const bool ok = f.IsOpen() && f.TryGetPosition(at);
            readFailed |= !ok;
            if (rec.OnRead(ok, Since(t0))) {
                if (f.Reconnect()) { onBt = true; btAt = Since(t0); rec.Reset(); } else ++refused;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        Check(readFailed, "the reads failed when the cable came out");
        Check(onBt && f.LinkName() == "Bluetooth", "Bluetooth took over, before the cable was back",
              onBt ? std::to_string(btAt).substr(0, 4) + " s, " + std::to_string(refused) + " calls first" : "no");
        Check(f.GetPosition() == was && f.PositionTrusted(), "at the same number, trusted", std::to_string(f.GetPosition()));
        Check(f.MaxExcursion() == 0, "nothing moved", std::to_string(f.MaxExcursion()) + " steps");
        Check(f.BatteryPercent() == 64, "the battery still read on Bluetooth");

        Check(f.MoveTo(was - 200), "a move works on Bluetooth");
        bool switchedMidMove = false;
        for (int i = 0; i < 300 && (f.IsMoving() || f.ApproachPending()); ++i) {
            f.Service();
            if (f.ReturnToUsbIfBack(false)) switchedMidMove = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        Check(!switchedMidMove, "no link switch during the move");
        const int moved = f.GetPosition();
        Check(std::abs(moved - (was - 200)) <= 2, "and arrives", std::to_string(moved));

        bool back = false;
        double backAt = 0;
        while (Since(t0) < 40.0 && !back) {
            if (f.ReturnToUsbIfBack(false)) { back = true; backAt = Since(t0); }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        Check(back && f.LinkName() == "USB", "back on USB by itself after the cable returned (15 s)",
              back ? std::to_string(backAt).substr(0, 4) + " s" : "no");
        Check(backAt >= 15.0, "not before the cable was in", std::to_string(backAt).substr(0, 4));
        Check(f.GetPosition() == moved && f.PositionTrusted(), "the same number on USB", std::to_string(f.GetPosition()));
        f.Close();
        _putenv("RADUK_EMU_EAF_BLE=");
        _putenv("RADUK_EMU_EAF_BATTERY=");
    }

    fs::remove_all(dir, ec);
    printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
