#pragma once
// ============================================================
// AppShell.h -- architecture stage 1, A1.1 (backlog 1.10): RunApp's
// locals as members, in the same order
// ============================================================
//
// docs/ARCHITECTURE-PLAN.md 5.1. RunApp cannot be split into functions
// as it stands: its lambdas capture locals by reference. With the locals
// held here, a block can move to `WireX(AppShell& s)` later with its body
// unchanged but for `s.`.
//
// Each member is a core::Slot (core/Slot.h): RunApp builds it on the line
// the local stood on and binds a reference under the old name, so the
// order of construction is exactly today's. RunApp makes the shell
// before anything else and it dies last, and members die in reverse
// order of declaration, so the order of destruction is today's too.
// KEEP THE MEMBERS IN RUNAPP'S ORDER: destruction order is behaviour
// (the exit path stops the preview streamer before the WebSocket server
// it sends through, for one).
//
// The move is staged. A1.1a (this file's first version) holds the locals
// RunApp declares before AppCore; A1.1b, AppCore to the Moon anchor;
// A1.1c, the camera's format to the focuser's battery watch; A1.1d, the
// mount's state to HOME's controller; A1.1e, HOME's drive thread to the
// USB traffic manager; A1.1f, the WebSocket server to the preview
// streamer. The rest follow in RunApp's order;
// lambdas, references and function statics stay in RunApp, since a
// lambda's type has no name and a reference or static has no lifetime
// for the shell to keep.
//
// This header sits at the top of src/ beside main.cpp: it is the
// composition root, which may include every layer (tools/layer_check.py
// does not check it).
// ============================================================

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// First: it brings winsock2.h, which must come before windows.h.
#include "net/WebSocketServer.h"

#include "app/AppCore.h"
#include "app/HomeController.h"
#include "app/RigCheckController.h"
#include "app/MoonAnchor.h"
#include "app/MoonMapController.h"
#include "app/NightPlanController.h"

#include "core/BuildFreshness.h"
#include "core/CordWrap.h"
#include "core/EafLink.h"
#include "core/FocuserTrust.h"
#include "core/IMount.h"
#include "core/MountHome.h"
#include "core/PointingDrift.h"
#include "core/RelockPolicy.h"
#include "core/RoiFollower.h"
#include "core/SiteWeather.h"
#include "core/SkyWeatherClient.h"
#include "core/SessionLog.h"
#include "core/SlewFrame.h"
#include "core/Slot.h"
#include "core/TelemetryStore.h"
#include "core/USBTrafficManager.h"
#include "core/ValidationLog.h"
#include "net/APEXTelemetry.h"
#include "net/FlightClient.h"
#include "net/LeobenClient.h"
#include "net/PreviewStreamer.h"
#include "core/WorkerSet.h"
#include "profiles/ProfileManager.h"
#include "sky/LunarFootprint.h"

namespace raduk {

// RunApp's local types, named here so the shell can hold them (A1.1b).

// A recording made for a section of the Moon is filed under the section:
// by a run, or by a person who went to one with the map's GOTO.
struct MoonRec {
    bool        on = false;       // the next recording is a section's
    std::string prefix, dir;
    std::string armed;            // GOTO went here; RECORD files it
    std::string manual;           // the section a hand recording is of
    bool        donePending = false, doneNormal = false;
    std::string donePath;
};

// Phase 162h: where on the Moon the recording in hand was pointed, worked
// out as it starts (the observation record carries it), and handed to the
// map when the writer says it is done. The completion arrives on the
// writer's thread, hence the lock.
struct MoonFp {
    std::mutex  mx;
    bool        have = false;
    sky::LunarFootprint fp;
    bool        donePending = false, doneNormal = false;
    std::string donePath;
};

// 2026-12-12: where the target sits inside a box waiting to be applied
// (frame pixels). Was an unnamed struct in RunApp.
struct BoxCentre { bool valid = false; float x = 0.f, y = 0.f; };

// The mount poll thread's latest readings: motor counts and the hand
// control's alt/az.
struct HomeFeed {
    std::mutex mx;
    unsigned seq = 0;
    bool eOk = false, zOk = false;
    double eAz = 0, eAlt = 0, zAlt = 0, zAz = 0;
};

// HOME's drive thread. Its destructor joins as a backstop; RunApp joins it
// earlier, where the local stood, through JoinHere.
struct HomeRunner {
    std::mutex thMx;
    std::thread th;
    std::atomic<bool> run{false};
    void Join() { run = false; if (th.joinable()) th.join(); }
    ~HomeRunner() { Join(); }
};

// A joiner's state can live in the shell while its join stays on its old
// line: this local's destructor joins where the old local's did, before
// the locals its thread uses die. A second Join (the backstop) is a no-op.
template <class T>
struct JoinHere {
    T& t;
    explicit JoinHere(T& joiner) : t(joiner) {}
    JoinHere(const JoinHere&) = delete;
    JoinHere& operator=(const JoinHere&) = delete;
    ~JoinHere() { t.Join(); }
};

// The same for an object whose thread ends with Stop() (the WebSocket
// server, the preview streamer, the weather and flight clients). Their
// Stop() may be called twice; the second, from their destructor, does
// nothing.
template <class T>
struct StopHere {
    T& t;
    explicit StopHere(T& stoppable) : t(stoppable) {}
    StopHere(const StopHere&) = delete;
    StopHere& operator=(const StopHere&) = delete;
    ~StopHere() { t.Stop(); }
};

// 2026-11-24: the owner's limit while a recording runs to the derotation
// window instead (core/RecordingCap.h); put back after. Was an unnamed
// struct in RunApp.
struct OwnLimit { bool active = false; bool byFrames = true; uint32_t frames = 0; double sec = 0.0; };

struct AppShell {
    template <class T> using Slot = core::Slot<T>;

    // ── A1.1a: from the top of RunApp to the profiles, in order ──
    Slot<core::WorkerSet>              workers;          // first, so it dies last (debt C4)
    Slot<int>                          screenW;
    Slot<int>                          screenH;
    Slot<core::freshness::Result>      buildFresh;
    Slot<bool>                         buildFreshEmuDir;
    Slot<core::SlewFrameMode>          slewFrameMode;
    Slot<core::SlewFrameHold>          slewHold;
    Slot<core::SessionLog>             slog;
    Slot<std::unique_ptr<core::telemetry::Store>> telemetryStore;
    Slot<std::atomic<bool>>            telemetryQuit;
    Slot<std::thread>                  telemetryBackup;
    Slot<profiles::ProfileManager>     profiles;

    // ── A1.1b: AppCore to the Moon anchor, in order ──
    // (RunApp's `static MainUiSink mainUi` sits between core and moonMap;
    // a function static outlives the shell, as it outlived the locals.)
    Slot<app::AppCore>                 core;
    Slot<app::MoonMapController>       moonMap;
    Slot<app::NightPlanController>     nightPlan;
    Slot<MoonRec>                      moonRec;
    Slot<MoonFp>                       moonFp;
    Slot<std::function<sky::LunarFootprint(double, double, int, int, int)>> moonFootprintNow;
    Slot<app::MoonAnchor>              moonAnchor;
    Slot<bool>                         moonAnchorOn;

    // ── A1.1c: the camera's format, the ROI follow and the focuser's
    // state, in order (the references to AppCore's devices stay in RunApp) ──
    Slot<int>                          roiWidth;
    Slot<int>                          roiHeight;
    Slot<int>                          roiBits;
    Slot<int>                          reqW;
    Slot<int>                          reqH;
    Slot<int>                          reqBits;
    Slot<bool>                         followGaveUp;
    Slot<BoxCentre>                    boxCentre;
    Slot<core::RoiEdgeWatch>           followEdge;
    Slot<core::FollowHandoff>          followHandoff;
    Slot<core::RoiFollowLink::Mode>    followMode;
    Slot<core::RelockState>            relock;
    Slot<std::atomic<double>>          relockGoToStart;
    Slot<std::atomic<double>>          relockGoToArrive;
    Slot<int>                          roiStartX;
    Slot<int>                          roiStartY;
    Slot<core::FocuserRecovery>        focuserRecovery;
    Slot<bool>                         focuserLost;
    Slot<double>                       focuserBatteryAt;
    Slot<double>                       focuserBatteryLogAt;
    Slot<int>                          focuserBatteryLogged;
    Slot<core::EafBatteryWatch>        focuserBatteryWatch;

    // ── A1.1d: the mount's state and HOME's controller, in order ──
    // Stops before RunApp's HomeRunner: its destructor joins a thread that
    // calls lambdas still local to RunApp, so it must die before them, and
    // moves only once they do. A joiner never comes here ahead of what its
    // thread uses.
    Slot<bool>                         startInRCControl;
    Slot<bool>                         mountIsSimulated;
    Slot<core::IMount*>                mount;
    Slot<core::CordWrapTracker>        cordWrap;
    Slot<core::HomeKeeper>             homeKeeper;
    Slot<core::MoveLog>                homeMoves;
    Slot<core::PointingDrift>          pointDrift;
    Slot<std::function<void(double)>>  homeAfterSample;
    Slot<std::mutex>                   homeMx;
    Slot<HomeFeed>                     homeFeed;
    Slot<app::HomeHooks>               homeHooks;
    Slot<app::HomeController>          homeCtl;

    // ── A1.1e: HOME's drive thread to the USB traffic manager, in order ──
    // homeRun's join stays in RunApp (JoinHere). emuSunGuardOff, emulator
    // builds only, stays a local.
    Slot<HomeRunner>                   homeRun;
    Slot<app::RigCheckController>      rigCheck;
    Slot<std::mutex>                   rigMx;
    Slot<int>                          frameSizeBytes;
    Slot<OwnLimit>                     ownLimit;
    Slot<core::USBTrafficManager>      usbMgr;

    // ── A1.1f: the WebSocket server to the preview streamer, in order ──
    // Each threaded one is stopped in RunApp on its old line (StopHere),
    // the preview streamer before the server it sends through.
    Slot<net::WebSocketServer>         wsServer;
    Slot<net::APEXTelemetry>           telemetry;
    Slot<std::vector<net::SessionEvent>> pendingEvents;
    Slot<std::mutex>                   eventsMutex;
    Slot<bool>                         wxModeKnown;
    Slot<core::sky::WeatherMode>       wxMode;
    Slot<net::LeobenClient>            leoben;
    Slot<core::sky::SkyWeatherClient>  skyWx;
    Slot<net::FlightClient>            flights;
    Slot<bool>                         wxAirLogged;
    Slot<int64_t>                      wxCmpNext;
    Slot<std::mutex>                   valMu;
    Slot<core::validation::Recorder>   valLog;
    Slot<std::string>                  valTarget;
    Slot<std::string>                  valPath;
    Slot<net::PreviewStreamer>         previewStreamer;
};

}  // namespace raduk
