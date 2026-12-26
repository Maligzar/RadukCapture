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
// RunApp declares before AppCore. The rest follow in RunApp's order;
// lambdas, references and function statics stay in RunApp, since a
// lambda's type has no name and a reference or static has no lifetime
// for the shell to keep.
//
// This header sits at the top of src/ beside main.cpp: it is the
// composition root, which may include every layer (tools/layer_check.py
// does not check it).
// ============================================================

#include <atomic>
#include <memory>
#include <thread>

#include "core/BuildFreshness.h"
#include "core/SessionLog.h"
#include "core/SlewFrame.h"
#include "core/Slot.h"
#include "core/TelemetryStore.h"
#include "core/WorkerSet.h"
#include "profiles/ProfileManager.h"

namespace raduk {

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
};

}  // namespace raduk
