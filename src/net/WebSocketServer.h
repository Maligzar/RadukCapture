#pragma once
// ============================================================
// WebSocketServer.h — Phase 4: APEX telemetry broadcast
// Minimal RFC 6455 WebSocket server built on Winsock2.
// No external dependencies — pure Win32.
// ============================================================

// CRITICAL: winsock2.h must come before windows.h.
// WIN32_LEAN_AND_MEAN prevents windows.h from pulling in winsock.h (v1),
// which would cause struct redefinition errors against winsock2.h.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <deque>
#include <memory>
#include <thread>
#include <mutex>
#include <atomic>
#include <functional>
#include <sstream>

#include "WsProtocol.h"

#pragma comment(lib, "ws2_32.lib")

namespace raduk::net {

// ── SHA-1 for WebSocket handshake (RFC 6455 §4.2.2) ──────────
// Minimal self-contained implementation — only used once per
// client connection to compute the Sec-WebSocket-Accept header.
namespace sha1 {
    void compute(const uint8_t* data, size_t len, uint8_t out[20]);
}

// ── Base64 encode ─────────────────────────────────────────────
std::string b64encode(const uint8_t* in, size_t len);

// ── WebSocket frame builders ──────────────────────────────────
std::vector<uint8_t> buildTextFrame(const std::string& payload);
std::vector<uint8_t> buildBinaryFrame(const std::vector<uint8_t>& payload);
std::vector<uint8_t> buildCloseFrame();
std::vector<uint8_t> buildPongFrame(const std::string& payload);

// P5.6: 32 bytes from the OS's cryptographic generator, as 64 lowercase
// hex characters. Empty if the generator fails -- and an empty token
// admits nobody, so a failure here fails closed.
std::string GenerateWsToken();

// ── Client state ──────────────────────────────────────────────
struct WsClient {
    SOCKET  sock    = INVALID_SOCKET;
    bool    closed  = false;
    std::string recvBuf;  // partial HTTP or WS data
    bool    upgraded = false;
    ULONGLONG acceptedMs = 0;     // for the handshake deadline
    ws::FrameParser parser;       // carries fragment state between reads
    bool    wantsPreview = false; // B3: asked for the JPEG preview
    uint32_t peerIpv4 = 0;        // host byte order; 0 = not IPv4 / unknown
    // 154.0a: presented the token. A client admitted without it (a
    // WsLanOpen peer) may watch and stop, nothing else
    // (ws::CommandAllowedWithoutToken).
    bool    hasToken = false;

    // C9: frames waiting to go out, oldest first. Broadcast() and
    // BroadcastPreview() only queue; the server thread does the sending
    // on a non-blocking socket, so a client that stops reading can never
    // hold up the caller -- the render loop, which carries the mount
    // heartbeat. Shared, because one broadcast frame goes to every client.
    std::deque<std::shared_ptr<const std::vector<uint8_t>>> outQ;
    size_t    outOff   = 0;        // bytes of outQ.front() already sent
    size_t    outBytes = 0;        // unsent bytes across the whole queue
    ULONGLONG lastSendProgressMs = 0;  // last time a send moved bytes
    bool      closing  = false;    // close once the queue is sent (a close frame)
};

// ── WebSocketServer ───────────────────────────────────────────

class WebSocketServer {
public:
    WebSocketServer() = default;
    ~WebSocketServer() { Stop(); }

    WebSocketServer(const WebSocketServer&) = delete;
    WebSocketServer& operator=(const WebSocketServer&) = delete;

    // Called with JSON string for each incoming command from a client,
    // on the server thread and with no lock of the server's held (C9), so
    // the callback may call back into the server (ClientCount, Broadcast).
    void SetCommandCallback(std::function<void(const std::string&)> cb) {
        m_onCommand = cb;
    }

    // Phase 57 (review S1) — hardening limits. The command set drives the
    // mount and focuser, so the attack surface matters:
    //   MAX_WS_PAYLOAD  the per-frame ceiling, which ws::kMaxFramePayload
    //                   enforces in the parser before any arithmetic with
    //                   the length (a hostile frame could integer-wrap
    //                   totalLen or terminate the app via a huge resize).
    //                   Kept here as the server's published figure and
    //                   DERIVED from the parser's, not restated.
    //   MAX_RECV_BUF    caps per-client receive-buffer growth (memory DoS
    //                   from a header that promises data that never comes).
    // Phase 99's dead-code sweep flagged this as unread, which it was,
    // and the first read of that was alarming: a documented clamp on a
    // 64-bit wire length that nothing enforced. It is not a hole. The
    // parser moved into WsProtocol.h and took the check with it --
    // ws::kMaxFramePayload, the same megabyte, clamped before the
    // arithmetic at the one place that does the arithmetic.
    //
    // What WAS wrong is this being a SECOND COPY while the comment
    // above claimed it "stays the server's own guard as well". Two
    // copies of a security-relevant bound is how one gets tightened
    // and the other does not, which is the Theme::DEEP failure in a
    // place where it would matter more. It now derives from the one
    // that is enforced, so they cannot disagree.
    static constexpr uint64_t MAX_WS_PAYLOAD = ws::kMaxFramePayload;
    static constexpr size_t   MAX_RECV_BUF   = 2  * 1024 * 1024;

    // P5.6 -- more limits, for the same reason:
    //   MAX_CLIENTS        select() on Windows watches at most 64 sockets,
    //                      and nobody runs more than a few dashboards.
    //   HANDSHAKE_DEADLINE a connection that never finishes its upgrade
    //                      would otherwise hold a slot forever.
    static constexpr size_t    MAX_CLIENTS           = 16;
    static constexpr ULONGLONG HANDSHAKE_DEADLINE_MS = 10000;

    // P5.6: the shared secret every client must present as ?token= in
    // its upgrade request. Set it BEFORE Start(); the server thread reads
    // it without a lock. Empty refuses everyone -- that is deliberate.
    //
    // Loopback binding alone was never enough. Browsers do not apply the
    // same-origin policy to WebSockets, so any web page the observer has
    // open could connect to ws://localhost:8765 and slew the mount
    // (cross-site WebSocket hijacking). The token is what a hostile page
    // cannot know.
    void SetRequiredToken(const std::string& token) { m_token = token; }

    // WsLanOpen in rig.ini: a client on a PRIVATE home-network address
    // may connect without the token (ws::PeerExemptFromToken says
    // exactly who). Loopback and public addresses still need it. Set
    // BEFORE Start(), like the token.
    //
    // 154.0a: such a client is a watcher. It gets the telemetry and the
    // preview and may send only the commands that stop something; a
    // browser page from an internet origin is not admitted at all.
    void SetLanOpen(bool open) { m_lanOpen = open; }

    // Binds 127.0.0.1 by default. Set bindAny=true only on a trusted LAN
    // (remote APEX dashboard); the token is required either way.
    bool Start(uint16_t port = 8765, bool bindAny = false);

    void Stop();

    // Broadcast a JSON string to all connected, upgraded clients
    void Broadcast(const std::string& json);

    // B3: one JPEG, as a binary message, to the clients that asked for
    // the preview (ws::ParsePreviewRequest). A client whose socket is
    // not ready to take more is SKIPPED for this picture rather than
    // waited on -- a browser that has stopped reading costs it pictures,
    // never the caller time. Returns how many clients it went to.
    int BroadcastPreview(const std::vector<uint8_t>& jpeg);

    int ClientCount() const;
    int PreviewSubscriberCount() const;

    // C9 (debt backlog). Before this, Broadcast() sent on the caller's
    // thread under m_clientMutex with a 500 ms send timeout, so one slow
    // dashboard could stall the render loop by half a second per frame,
    // and the server thread -- STOP included -- waited behind it. Now the
    // caller only queues, and only the server thread ever writes a
    // client socket, so frames cannot interleave either.
    //   MAX_SEND_QUEUE        a client this far behind is dropped; it is
    //                         not reading, and the queue must not grow
    //                         without bound.
    //   SEND_STALL_MS         a client whose queue has not moved a byte in
    //                         this long is dropped too, however small the
    //                         queue is.
    //   PREVIEW_BACKLOG_BYTES a preview client with more than this still
    //                         waiting skips the next picture rather than
    //                         queueing it behind the last one.
    static constexpr size_t    MAX_SEND_QUEUE        = 4 * 1024 * 1024;
    static constexpr ULONGLONG SEND_STALL_MS         = 3000;
    static constexpr size_t    PREVIEW_BACKLOG_BYTES = 64 * 1024;

    bool IsRunning() const { return m_running.load(); }

private:
    void Run();

    // ── HTTP upgrade handshake (RFC 6455 §4.2) ────────────────
    void HandleHandshake(WsClient& c, std::vector<std::string>& commands);

    // ── WebSocket frame parser (client→server, masked per RFC 6455) ──
    void HandleWsData(WsClient& c, std::vector<std::string>& commands);

    void PurgeClosedClients();

    // C9: queue one frame for a client (false, and the client is dropped,
    // if that would put it more than MAX_SEND_QUEUE behind); send what a
    // client's socket will take now without waiting; nudge the server
    // thread out of select() after a caller queued something. The first
    // two need m_clientMutex held; Wake() is called with it held too, so
    // Stop() cannot close the wake socket underneath it.
    bool Enqueue(WsClient& c, std::shared_ptr<const std::vector<uint8_t>> frame);
    void FlushClient(WsClient& c, ULONGLONG now);
    void Wake();
    bool OpenWakeSockets();
    void CloseWakeSockets();

    SOCKET                              m_listenSock = INVALID_SOCKET;
    uint16_t                            m_port       = 8765;
    std::thread                         m_thread;
    std::atomic<bool>                   m_running{false};
    mutable std::mutex                  m_clientMutex;
    std::vector<WsClient>               m_clients;
    std::function<void(const std::string&)> m_onCommand;
    std::string                         m_token;
    bool                                m_lanOpen = false;
    // C9: a loopback UDP pair. A caller that queues a frame sends one byte
    // to m_wakeRecv so select() returns at once instead of at its 1 s
    // timeout. Without it (it failed to open) the thread polls every
    // 20 ms instead.
    SOCKET                              m_wakeRecv = INVALID_SOCKET;
    SOCKET                              m_wakeSend = INVALID_SOCKET;
    std::atomic<bool>                   m_wakePending{false};
};

} // namespace raduk::net
