// mount_stop_all: 2026-12-12. Every STOP (Space, Esc, the mount window's
// STOP, the panel's STOP, the GoTo panel's STOP SLEW and Dash's mount_stop)
// goes through IMount::StopAll, which cancels a GoTo the hand control is
// running as well as stopping the axes this app drives. StopSlew alone
// never reached a GoTo: the NexStar driver sends no stop for an axis this
// app did not start, and the hand control runs the GoTo itself.
#include "core/MountProxy.h"
#include <cstdio>
#include <memory>
#include <string>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

// The least mount that records the order of what it was told.
class RecordingMount : public IMount {
public:
    std::string calls;
    bool Connect(const std::string&, int) override { return true; }
    void Disconnect() override {}
    bool IsConnected() const override { return true; }
    bool GetRADec(double& r, double& d) override { r = 0; d = 0; return true; }
    bool GetAltAz(double& a, double& z) override { a = 0; z = 0; return true; }
    bool GoToRADec(double, double) override { calls += "G"; return true; }
    bool IsSlewing() override { return true; }
    void CancelGoTo() override { calls += "C"; }
    bool SetTrackingMode(TrackingMode) override { return true; }
    TrackingMode GetTrackingMode() override { return OFF; }
    bool SlewFixed(int, int, int) override { return true; }
    void StopSlew(int axis) override { calls += (axis == 0 ? "0" : "1"); }
    bool SyncRADec(double, double) override { return true; }
    bool IsAligned() override { return true; }
    bool PulseGuide(GuideDirection, int) override { return true; }
    bool IsPulseGuiding() override { return false; }
    bool GetVersion(int& a, int& b) override { a = b = 0; return true; }
    const std::string& ConnectionId() const override { return id; }
    std::string id;
};

// A driver with a stop of its own: the proxy must hand StopAll to it,
// not rebuild it from CancelGoTo and StopSlew.
class OwnStopMount : public RecordingMount {
public:
    void StopAll() override { calls += "S"; }
};

int main() {
    // 1. The default: both axes' stops (which never wait) first, then the
    //    GoTo is cancelled.
    {
        RecordingMount m;
        m.StopAll();
        CHECK(m.calls == "01C");
    }
    // 2. Through the proxy, with a guard that refuses every GoTo: a stop
    //    is never guarded.
    {
        MountProxy proxy;
        auto* m = static_cast<RecordingMount*>(proxy.SetBackend(std::make_unique<RecordingMount>()));
        proxy.SetGoToGuard([](double, double, std::string& why) { why = "refuse all"; return false; });
        CHECK(!proxy.GoToRADec(1.0, 10.0));
        CHECK(m->calls.empty());
        proxy.StopAll();
        CHECK(m->calls == "01C");
    }
    // 3. The proxy hands StopAll to a driver that has its own.
    {
        MountProxy proxy;
        auto* m = static_cast<OwnStopMount*>(proxy.SetBackend(std::make_unique<OwnStopMount>()));
        proxy.StopAll();
        CHECK(m->calls == "S");
    }
    // 4. No mount at all: nothing to stop, and nothing breaks.
    {
        MountProxy proxy;
        proxy.StopAll();
        CHECK(!proxy.IsConnected());
    }
    // 5. A backend swapped in after startup (a mount connected through
    //    [HW]) is the one a held proxy pointer stops.
    {
        MountProxy proxy;
        IMount* held = &proxy;   // what the panels keep
        auto* m = static_cast<RecordingMount*>(proxy.SetBackend(std::make_unique<RecordingMount>()));
        held->StopAll();
        CHECK(m->calls == "01C");
    }

    if (fails) { std::printf("mount_stop_all: %d FAILED\n", fails); return 1; }
    std::printf("mount_stop_all: all passed\n");
    return 0;
}
