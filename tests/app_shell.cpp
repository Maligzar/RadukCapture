// ============================================================
//  RunApp's locals as the shell's members (AppShell.h, core/Slot.h)
//
//  Architecture stage 1, A1.1a and A1.1b (backlog 1.10). The move must not change
//  when anything is built or destroyed (docs/ARCHITECTURE-PLAN.md 5.1):
//    1. a slot builds on emplace, not before, and returns the object;
//    2. slots die in reverse order of declaration, unbuilt ones skipped
//       (an early return before their line);
//    3. emplace forwards its arguments and value-initializes;
//    4. the shell is built and destroyed empty, and with A1.1a's and
//       A1.1b's members (AppCore among them) built in RunApp's order, as the headless construct-and-destroy
//       test the plan asks for;
//    5. main.cpp makes the shell first and binds each member under its
//       old name, on its old line, and the shell's order matches RunApp's.
// ============================================================

// AppCore on the emulated devices, as app_headless builds it.
#define RADUK_EMULATOR 1
#include "AppShell.h"
// AppCore's pipeline, as app_headless builds it.
#include "core/CaptureThread.cpp"
#include "core/FrameAnalyzer.cpp"
#include "core/CentroidTracker.cpp"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using raduk::core::Slot;

struct NullUi final : raduk::app::IUiSink {
    void Status(const std::string&, const std::string&) override {}
    void Toast(raduk::app::ToastLevel, const std::string&) override {}
    void Line(const std::string&) override {}
};

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& why = "") {
    printf("  %s %s%s%s\n", ok ? "ok  " : "FAIL", what, why.empty() ? "" : ": ", why.c_str());
    if (!ok) ++g_fail;
}
static std::string ReadSrc(const char* rel) {
    const char* pre[] = { "", "../", "../../", "../../../", "../../../../" };
    for (const char* p : pre) {
        std::ifstream f(std::string(p) + rel, std::ios::binary);
        if (f) { std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
    }
    return "";
}

static std::vector<std::string> g_log;
struct Tracer {
    std::string name;
    explicit Tracer(std::string n) : name(std::move(n)) { g_log.push_back("+" + name); }
    ~Tracer() { g_log.push_back("-" + name); }
};
struct Three {
    Slot<Tracer> a, b, c;
};
struct Pod { int x; double y; };

static std::string Joined() {
    std::string s;
    for (const auto& e : g_log) s += e + " ";
    return s;
}

int main() {
    printf("app_shell: RunApp's locals as the shell's members\n");

    {   // 1
        g_log.clear();
        Slot<Tracer> t;
        Check(!t.built() && g_log.empty(), "1. a slot builds nothing until emplace");
        Tracer& r = t.emplace("x");
        Check(t.built() && &r == &t.get() && r.name == "x" && g_log.size() == 1, "1. emplace builds once and returns it");
    }
    {   // 2
        g_log.clear();
        {
            Three s;
            s.a.emplace("a");
            g_log.push_back("between");     // the code between two locals
            s.b.emplace("b");
            s.c.emplace("c");
        }
        Check(Joined() == "+a between +b +c -c -b -a ", "2. built in place, destroyed in reverse", Joined());
        g_log.clear();
        {
            Three s;
            s.a.emplace("a");               // an early return before b's line
        }
        Check(Joined() == "+a -a ", "2. an unbuilt slot is not destroyed", Joined());
        // A joiner held in the shell joins on its old line, through a local
        // JoinHere, before a local its thread uses dies; the backstop in its
        // own destructor then finds nothing left to join.
        struct Joiner {
            bool joined = false;
            void Join() { g_log.push_back(joined ? "join-again" : "join"); joined = true; }
            ~Joiner() { if (!joined) Join(); }
        };
        g_log.clear();
        {
            Slot<Joiner> held;
            {
                Tracer used("used");        // homeRead, say
                Joiner& j = held.emplace();
                raduk::JoinHere<Joiner> guard{j};
            }
            g_log.push_back("shell");
        }
        Check(Joined() == "+used join -used shell ", "2. JoinHere joins where the local did, before what it uses", Joined());
    }
    {   // 3
        Slot<Pod> p;
        const Pod& v = p.emplace();
        Check(v.x == 0 && v.y == 0.0, "3. a plain struct is value-initialized");
        Slot<std::string> str;
        Check(str.emplace(3, 'z') == "zzz", "3. arguments forwarded");
        Slot<std::atomic<bool>> flag;
        Check(flag.emplace(true).load(), "3. a type that cannot be copied is built in place");
    }
    {   // 4
        { auto empty = std::make_unique<raduk::AppShell>(); }
        Check(true, "4. the shell is built and destroyed with nothing in it");
        auto owner = std::make_unique<raduk::AppShell>();
        raduk::AppShell& s = *owner;
        s.workers.emplace();
        s.screenW.emplace(3840);
        s.screenH.emplace(2160);
        s.buildFresh.emplace();
        s.buildFreshEmuDir.emplace(false);
        s.slewFrameMode.emplace(raduk::core::SlewFrameMode::Full);
        s.slewHold.emplace();
        s.slog.emplace();
        s.telemetryStore.emplace();
        s.telemetryQuit.emplace(false);
        s.telemetryBackup.emplace();
        s.profiles.emplace();
        Check(s.screenW.get() == 3840 && !s.telemetryStore.get() && !s.telemetryBackup.get().joinable(),
              "4. A1.1a's members built in RunApp's order, as RunApp builds them");
        static NullUi ui;                    // RunApp's function-static sink
        s.core.emplace().SetUi(&ui);
        s.moonMap.emplace(ui);
        s.nightPlan.emplace(ui);
        s.moonRec.emplace();
        s.moonFp.emplace();
        s.moonFootprintNow.emplace();
        s.moonAnchor.emplace();
        s.moonAnchorOn.emplace(true);
        Check(!s.moonRec.get().on && !s.moonFp.get().have && !s.moonFootprintNow.get() && s.moonAnchorOn.get(),
              "4. A1.1b's members built after them, AppCore first");
        s.roiWidth.emplace(3840);  s.roiHeight.emplace(2160);  s.roiBits.emplace(8);
        s.reqW.emplace(3840);      s.reqH.emplace(2160);       s.reqBits.emplace(8);
        s.followGaveUp.emplace(false);
        s.boxCentre.emplace();
        s.followEdge.emplace();
        s.followHandoff.emplace();
        s.followMode.emplace(raduk::core::RoiFollowLink::Mode::Unknown);
        s.relock.emplace();
        s.relockGoToStart.emplace(0.0);
        s.relockGoToArrive.emplace(0.0);
        s.roiStartX.emplace(0);    s.roiStartY.emplace(0);
        s.focuserRecovery.emplace();
        s.focuserLost.emplace(false);
        s.focuserBatteryAt.emplace(-1e9);
        s.focuserBatteryLogAt.emplace(-1e9);
        s.focuserBatteryLogged.emplace(-1);
        s.focuserBatteryWatch.emplace();
        Check(!s.boxCentre.get().valid && s.relockGoToStart.get().load() == 0.0 && s.focuserBatteryLogged.get() == -1,
              "4. A1.1c's members built after them");
        s.startInRCControl.emplace(false);
        s.mountIsSimulated.emplace(false);
        s.mount.emplace(&s.core.get().mountProxy);
        s.cordWrap.emplace();
        s.homeKeeper.emplace();
        s.homeMoves.emplace();
        s.pointDrift.emplace();
        s.homeAfterSample.emplace();
        s.homeMx.emplace();
        s.homeFeed.emplace();
        s.homeHooks.emplace();
        s.homeCtl.emplace(s.homeHooks.get());
        Check(s.mount.get() == &s.core.get().mountProxy && s.homeFeed.get().seq == 0 && !s.homeAfterSample.get(),
              "4. A1.1d's members built after them");
        s.homeRun.emplace();
        s.rigCheck.emplace();
        s.rigMx.emplace();
        s.frameSizeBytes.emplace(3840 * 2160);
        s.ownLimit.emplace();
        s.usbMgr.emplace();
        Check(!s.homeRun.get().run.load() && !s.ownLimit.get().active && s.frameSizeBytes.get() == 3840 * 2160,
              "4. A1.1e's members built after them");
        s.wsServer.emplace();
        s.telemetry.emplace();
        s.pendingEvents.emplace();
        s.eventsMutex.emplace();
        s.wxModeKnown.emplace(true);
        s.wxMode.emplace(raduk::core::sky::WeatherMode::Off);
        s.leoben.emplace();
        s.skyWx.emplace();
        s.flights.emplace();
        s.wxAirLogged.emplace(false);
        s.wxCmpNext.emplace(0);
        s.valMu.emplace();
        s.valLog.emplace();
        s.valTarget.emplace();
        s.valPath.emplace();
        s.previewStreamer.emplace();
        {   // RunApp's StopHere guards, in its order: the streamer stops first
            raduk::StopHere<raduk::net::WebSocketServer> a{s.wsServer.get()};
            raduk::StopHere<raduk::net::PreviewStreamer> b{s.previewStreamer.get()};
        }
        Check(s.pendingEvents.get().empty() && s.wxModeKnown.get() && s.valPath.get().empty(),
              "4. A1.1f's members built after them, and stopped twice without harm");
        owner.reset();
        Check(true, "4. and destroyed");
    }
    {   // 5
        const std::string m = ReadSrc("src/main.cpp");
        const std::string h = ReadSrc("src/AppShell.h");
        Check(!m.empty() && !h.empty(), "5. sources found");
        const size_t run = m.find("static int RunApp(bool useEmulator) {");
        const size_t made = m.find("auto shellOwner = std::make_unique<raduk::AppShell>();", run);
        const size_t first = m.find("raduk::core::WorkerSet& workers = shell.workers.emplace();", run);
        Check(run != std::string::npos && made != std::string::npos && first != std::string::npos && made < first,
              "5. RunApp makes the shell before its first local");
        const char* order[] = { "workers", "screenW", "screenH", "buildFresh", "buildFreshEmuDir", "slewFrameMode",
                                "slewHold", "slog", "telemetryStore", "telemetryQuit", "telemetryBackup", "profiles",
                                "core", "moonMap", "nightPlan", "moonRec", "moonFp", "moonFootprintNow",
                                "moonAnchor", "moonAnchorOn",
                                "roiWidth", "roiHeight", "roiBits", "reqW", "reqH", "reqBits", "followGaveUp",
                                "boxCentre", "followEdge", "followHandoff", "followMode", "relock",
                                "relockGoToStart", "relockGoToArrive", "roiStartX", "roiStartY",
                                "focuserRecovery", "focuserLost", "focuserBatteryAt", "focuserBatteryLogAt",
                                "focuserBatteryLogged", "focuserBatteryWatch",
                                "startInRCControl", "mountIsSimulated", "mount", "cordWrap", "homeKeeper",
                                "homeMoves", "pointDrift", "homeAfterSample", "homeMx", "homeFeed", "homeHooks",
                                "homeCtl", "homeRun", "rigCheck", "rigMx", "frameSizeBytes", "ownLimit",
                                "usbMgr", "wsServer", "telemetry", "pendingEvents", "eventsMutex", "wxModeKnown",
                                "wxMode", "leoben", "skyWx", "flights", "wxAirLogged", "wxCmpNext", "valMu", "valLog",
                                "valTarget", "valPath", "previewStreamer" };
        size_t mPos = run, hPos = 0;
        bool inOrder = true;
        std::string where;
        for (const char* n : order) {
            const std::string bind = std::string(" = shell.") + n + ".emplace(";
            const std::string decl = std::string("> ") + n + ";";
            const size_t mi = m.find(bind, mPos);
            const size_t hi = h.find(n + std::string(";"), hPos);
            if (mi == std::string::npos || hi == std::string::npos) { inOrder = false; where = n; break; }
            mPos = mi + 1;
            hPos = hi + 1;
            (void)decl;
        }
        Check(inOrder, "5. each member bound on its old line, in the shell's order", where);
    }

    printf(g_fail ? "FAILED: %d\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
