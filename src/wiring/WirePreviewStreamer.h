#pragma once
// ============================================================
// wiring/WirePreviewStreamer.h -- architecture A1.2b (backlog 1.11): the
// dashboard's preview picture handed to the WebSocket server, out of RunApp
// ============================================================
//
// docs/ARCHITECTURE-PLAN.md section 7, A1.2. RunApp calls this where the
// block stood, right after building the streamer and its StopHere, which
// stay in RunApp so the streamer still stops before the server it sends
// through. The render loop's copy of the frame (SubmitRaw) stays in the
// loop until the tick list (A1.k).
//
// The lambda captures wsServer, a reference: it refers to the server in
// the shell, not to this function's name for it, so it outlives the call.
//
// Composition root, compiled in main.cpp's translation unit: see
// wiring/WireWebSocket.h. Between the markers, RunApp's lines unchanged
// (tools/move_check.py).
// ============================================================

static void WirePreviewStreamer(raduk::AppShell& s) {
    raduk::net::WebSocketServer& wsServer = s.wsServer.get();
    raduk::net::PreviewStreamer& previewStreamer = s.previewStreamer.get();
    // move_check: moved from RunApp
    previewStreamer.Start([&wsServer](const std::vector<uint8_t>& jpeg) {
        wsServer.BroadcastPreview(jpeg);
    });
    // move_check: end
}
