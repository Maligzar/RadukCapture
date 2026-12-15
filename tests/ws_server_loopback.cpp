// ============================================================
//  The real WebSocket server, over a real loopback socket
//
//  P5.6. ws_protocol and ws_fuzz test the parser; this tests that the
//  server actually USES it -- that a missing token is refused before
//  anything is dispatched, that the right one is let in, and that the
//  two defects the old server had at the socket level are gone: a
//  fragmented command dispatched as its first fragment, and a frame
//  that arrived with the handshake thrown away.
//
//  Loopback only, on a port the app does not use, so it runs on the
//  bench beside a running RadukCapture.
// ============================================================

#include "net/WebSocketServer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::net;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-60s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

static const uint16_t kPort = 18765;

static SOCKET Dial() {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons(kPort);
    if (connect(s, (sockaddr*)&a, sizeof(a)) != 0) { closesocket(s); return INVALID_SOCKET; }
    DWORD tmo = 3000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));
    return s;
}

static void SendAll(SOCKET s, const std::string& b) {
    send(s, b.data(), (int)b.size(), 0);
}

// Reads until the HTTP response's blank line, or until the peer closes.
static std::string ReadResponse(SOCKET s) {
    std::string r;
    char buf[1024];
    while (r.find("\r\n\r\n") == std::string::npos) {
        int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) break;
        r.append(buf, n);
    }
    return r;
}

static std::string Request(const std::string& target) {
    return "GET " + target + " HTTP/1.1\r\n"
           "Host: localhost\r\n"
           "Upgrade: websocket\r\n"
           "Connection: Upgrade\r\n"
           "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
           "Sec-WebSocket-Version: 13\r\n\r\n";
}

static std::string Frame(bool fin, unsigned op, const std::string& p) {
    std::string f;
    f += char((fin ? 0x80 : 0) | op);
    f += char(0x80 | p.size());                  // tests keep payloads < 126
    const char key[4] = { 0x12, 0x34, 0x56, 0x78 };
    f.append(key, 4);
    for (size_t i = 0; i < p.size(); i++) f += char(p[i] ^ key[i & 3]);
    return f;
}

int main() {
    printf("\n=== WebSocket server over loopback ===\n");

    const std::string token = GenerateWsToken();
    Check(token.size() == 64, "the generator gives 64 hex characters", std::to_string(token.size()));
    Check(GenerateWsToken() != token, "  and a different one each time");

    std::mutex mu;
    std::vector<std::string> got;
    auto received = [&]() { std::lock_guard<std::mutex> lk(mu); return got; };
    auto waitFor = [&](size_t n) {
        for (int i = 0; i < 40 && received().size() < n; i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        return received();
    };

    WebSocketServer srv;
    srv.SetRequiredToken(token);
    srv.SetCommandCallback([&](const std::string& m) {
        std::lock_guard<std::mutex> lk(mu);
        got.push_back(m);
    });
    if (!srv.Start(kPort, false)) {
        printf("  could not bind port %u -- something else holds it\n", kPort);
        return 1;
    }

    printf("\n1. Who is let in\n");
    {
        SOCKET s = Dial();
        SendAll(s, Request("/") + Frame(true, 1, R"({"cmd":"mount_stop"})"));
        const std::string r = ReadResponse(s);
        Check(r.rfind("HTTP/1.1 401", 0) == 0, "no token: 401, before anything else", r.substr(0, 24));
        closesocket(s);
    }
    {
        SOCKET s = Dial();
        SendAll(s, Request("/?token=" + std::string(64, '0')));
        const std::string r = ReadResponse(s);
        Check(r.rfind("HTTP/1.1 401", 0) == 0, "a wrong token of the right length: 401");
        closesocket(s);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    Check(received().empty(), "and nothing a refused client sent was dispatched");

    printf("\n2. The right token, and what the old server lost\n");
    SOCKET s = Dial();
    {
        // The first command rides in the same write as the handshake.
        SendAll(s, Request("/?token=" + token) + Frame(true, 1, R"({"cmd":"first"})"));
        const std::string r = ReadResponse(s);
        Check(r.rfind("HTTP/1.1 101", 0) == 0, "the right token: 101 Switching Protocols");
        Check(r.find("Access-Control-Allow-Origin") == std::string::npos,
              "  with no Access-Control-Allow-Origin: *");
        auto g = waitFor(1);
        Check(g.size() == 1 && g[0] == R"({"cmd":"first"})",
              "a frame sent with the handshake is not thrown away");
    }
    {
        SendAll(s, Frame(false, 1, R"({"cmd":)"));
        SendAll(s, Frame(true,  0, R"("second"})"));
        auto g = waitFor(2);
        Check(g.size() == 2 && g[1] == R"({"cmd":"second"})",
              "a fragmented command is dispatched once, whole",
              g.size() >= 2 ? g[1] : "(nothing)");
    }
    {
        SendAll(s, Frame(true, 9, "echo me"));
        char buf[64] = {};
        int n = recv(s, buf, sizeof(buf), 0);
        Check(n == 9 && (unsigned char)buf[0] == 0x8A && buf[1] == 7 &&
              std::string(buf + 2, 7) == "echo me",
              "a ping gets its own payload back");
    }
    {
        // An unmasked frame: the connection must be dropped.
        std::string bad;
        bad += char(0x81); bad += char(5); bad += "hello";
        SendAll(s, bad);
        char buf[16];
        int n = recv(s, buf, sizeof(buf), 0);
        Check(n <= 0, "an unmasked frame drops the connection");
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        Check(received().size() == 2, "  and is not dispatched");
    }
    closesocket(s);

    printf("\n3. B3: the preview goes only to a client that asked for it\n");
    {
        auto open = [&]() {
            SOCKET c = Dial();
            SendAll(c, Request("/?token=" + token));
            ReadResponse(c);
            return c;
        };
        SOCKET a = open();
        SOCKET b = open();
        SendAll(a, Frame(true, 1, R"({"cmd":"preview","arg":"on"})"));
        for (int i = 0; i < 40 && srv.PreviewSubscriberCount() != 1; i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        Check(srv.PreviewSubscriberCount() == 1, "one client subscribed");
        Check(received().size() == 2, "  and the subscription is not dispatched as a rig command");

        std::vector<uint8_t> jpeg(300);
        for (size_t i = 0; i < jpeg.size(); i++) jpeg[i] = (uint8_t)(i * 7);
        Check(srv.BroadcastPreview(jpeg) == 1, "BroadcastPreview reaches exactly one client");

        std::string got;
        char buf[512];
        while (got.size() < 4 + jpeg.size()) {
            int n = recv(a, buf, sizeof(buf), 0);
            if (n <= 0) break;
            got.append(buf, n);
        }
        const bool header = got.size() >= 4 && (unsigned char)got[0] == 0x82 &&
                            (unsigned char)got[1] == 126 &&
                            (((unsigned char)got[2] << 8) | (unsigned char)got[3]) == 300;
        Check(header, "  as one binary frame of the right length");
        Check(got.size() == 4 + jpeg.size() &&
              std::equal(jpeg.begin(), jpeg.end(), got.begin() + 4,
                         [](uint8_t x, char y) { return x == (uint8_t)y; }),
              "  carrying the bytes unchanged");

        DWORD shortTmo = 300;
        setsockopt(b, SOL_SOCKET, SO_RCVTIMEO, (const char*)&shortTmo, sizeof(shortTmo));
        Check(recv(b, buf, sizeof(buf), 0) <= 0, "the client that did not ask gets nothing");

        SendAll(a, Frame(true, 1, R"({ "cmd" : "preview", "arg" : "off" })"));
        for (int i = 0; i < 40 && srv.PreviewSubscriberCount() != 0; i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        Check(srv.PreviewSubscriberCount() == 0, "\"off\" unsubscribes, whitespace and all");
        Check(srv.BroadcastPreview(jpeg) == 0, "  and nothing more is sent");
        closesocket(a);
        closesocket(b);
    }

    printf("\n4. A server never given a token admits nobody\n");
    srv.Stop();
    WebSocketServer bare;
    bare.Start(kPort, false);
    {
        SOCKET t = Dial();
        SendAll(t, Request("/?token="));
        Check(ReadResponse(t).rfind("HTTP/1.1 401", 0) == 0, "empty token against empty config: 401");
        closesocket(t);
    }
    bare.Stop();

    printf("\n5. WsLanOpen does not open the door to this PC's own browser\n");
    {
        WebSocketServer lan;
        lan.SetRequiredToken(token);
        lan.SetLanOpen(true);
        lan.Start(kPort, false);
        SOCKET t = Dial();
        SendAll(t, Request("/"));
        Check(ReadResponse(t).rfind("HTTP/1.1 401", 0) == 0,
              "LAN-open server, loopback client, no token: still 401");
        closesocket(t);
        SOCKET u = Dial();
        SendAll(u, Request("/?token=" + token));
        Check(ReadResponse(u).rfind("HTTP/1.1 101", 0) == 0, "  and with the token: 101");
        closesocket(u);
        lan.Stop();
    }

    // 154.0a, end to end. A tokenless client has to come from a PRIVATE
    // address, which loopback is not, so this dials the server on this
    // PC's own private IPv4: the server then sees that address as the
    // peer, exactly as it would a phone on the home network. Skipped,
    // and said so, on a machine with no private address.
    printf("\n6. 154.0a: a tokenless LAN client watches and stops, and no internet page gets in\n");
    {
        // The servers above have stopped, and Stop() cleans Winsock up;
        // the lookups below need it, and the calls are reference counted.
        WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);
        uint32_t lanIp = 0;
        char host[256] = {};
        if (gethostname(host, sizeof(host)) == 0) {
            addrinfo hints{}; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
            addrinfo* res = nullptr;
            if (getaddrinfo(host, nullptr, &hints, &res) == 0) {
                for (addrinfo* p = res; p && !lanIp; p = p->ai_next) {
                    const uint32_t ip = ntohl(((sockaddr_in*)p->ai_addr)->sin_addr.s_addr);
                    if (ws::IsPrivateLanPeer(ip)) lanIp = ip;
                }
                freeaddrinfo(res);
            }
        }
        if (!lanIp) {
            printf("  [SKIP] no private IPv4 on this machine; the pure rules are in ws_protocol\n");
        } else {
            std::mutex mu;
            std::vector<std::string> got;
            WebSocketServer lan;
            lan.SetRequiredToken(token);
            lan.SetLanOpen(true);
            lan.SetCommandCallback([&](const std::string& m) { std::lock_guard<std::mutex> lk(mu); got.push_back(m); });
            lan.Start(kPort, true);
            auto dialLan = [&]() {
                SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
                sockaddr_in a{}; a.sin_family = AF_INET;
                a.sin_addr.s_addr = htonl(lanIp); a.sin_port = htons(kPort);
                if (connect(s, (sockaddr*)&a, sizeof(a)) != 0) { closesocket(s); return INVALID_SOCKET; }
                DWORD tmo = 3000;
                setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));
                return s;
            };
            auto withOrigin = [](const std::string& origin) {
                std::string r = Request("/");
                r.insert(r.size() - 2, "Origin: " + origin + "\r\n");
                return r;
            };
            auto readFrameText = [](SOCKET s) {
                std::string b; char buf[2048];
                // An unmasked server text frame: 0x81, a length byte (< 126 here,
                // or 126 + two bytes), then the payload.
                for (int i = 0; i < 20; i++) {
                    if (b.size() >= 2) {
                        size_t len = (unsigned char)b[1] & 0x7F, hdr = 2;
                        if (len == 126 && b.size() >= 4) { len = ((unsigned char)b[2] << 8) | (unsigned char)b[3]; hdr = 4; }
                        if (len != 126 && b.size() >= hdr + len) return b.substr(hdr, len);
                    }
                    const int n = recv(s, buf, sizeof(buf), 0);
                    if (n <= 0) break;
                    b.append(buf, n);
                }
                return std::string();
            };

            SOCKET e = dialLan();
            SendAll(e, withOrigin("https://evil.example.com"));
            Check(ReadResponse(e).rfind("HTTP/1.1 403", 0) == 0, "a page from the internet, no token: 403");
            closesocket(e);

            SOCKET d = dialLan();
            SendAll(d, withOrigin("null"));
            Check(ReadResponse(d).rfind("HTTP/1.1 101", 0) == 0, "Dash as a file, no token: admitted");
            SendAll(d, Frame(true, 1, R"({"cmd":"jog","arg":"N"})"));
            const std::string refusal = readFrameText(d);
            Check(refusal.find(R"("type":"refused")") != std::string::npos &&
                  refusal.find(R"("cmd":"jog")") != std::string::npos,
                  "  a jog is answered with a refusal", refusal.substr(0, 40));
            SendAll(d, Frame(true, 1, R"({"cmd":"mount_stop"})"));
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            {
                std::lock_guard<std::mutex> lk(mu);
                bool jog = false, stop = false;
                for (auto& m : got) { jog |= m.find("jog") != std::string::npos; stop |= m.find("mount_stop") != std::string::npos; }
                Check(!jog, "  the jog never reaches the app");
                Check(stop, "  a STOP does");
                got.clear();
            }
            closesocket(d);

            SOCKET k = dialLan();
            SendAll(k, Request("/?token=" + token));
            Check(ReadResponse(k).rfind("HTTP/1.1 101", 0) == 0, "with the token: admitted");
            SendAll(k, Frame(true, 1, R"({"cmd":"jog","arg":"N"})"));
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            {
                std::lock_guard<std::mutex> lk(mu);
                Check(got.size() == 1 && got[0].find("jog") != std::string::npos,
                      "  and a jog reaches the app, as before");
            }
            closesocket(k);
            lan.Stop();
        }
        WSACleanup();
    }

    // C9 (debt backlog). Broadcast() used to send on the caller's thread,
    // with a 500 ms timeout per client, under the lock the server thread
    // reads commands with. A dashboard that stopped reading cost the render
    // loop -- and the mount heartbeat it carries -- half a second, and the
    // command callback ran with that lock held, so it could not call back
    // into the server. Now callers only queue and the server thread sends.
    printf("\n7. C9: a dashboard that stops reading never holds up the caller\n");
    {
        WebSocketServer srv7;
        std::atomic<int> countSeenInCallback{-1};
        srv7.SetRequiredToken(token);
        srv7.SetCommandCallback([&](const std::string&) {
            countSeenInCallback = srv7.ClientCount();   // the old server deadlocked here
        });
        if (!srv7.Start(kPort, false)) {
            Check(false, "the server starts again on the test port");
        } else {
            auto open = [&](int rcvBuf) {
                SOCKET c = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
                if (rcvBuf > 0)   // before connect, so the window stays small
                    setsockopt(c, SOL_SOCKET, SO_RCVBUF, (const char*)&rcvBuf, sizeof(rcvBuf));
                sockaddr_in a{};
                a.sin_family = AF_INET;
                a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
                a.sin_port = htons(kPort);
                connect(c, (sockaddr*)&a, sizeof(a));
                DWORD tmo = 3000;
                setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));
                SendAll(c, Request("/?token=" + token));
                ReadResponse(c);
                return c;
            };
            SOCKET stuck = open(4096);
            SOCKET good  = open(0);
            SendAll(stuck, Frame(true, 1, R"({"cmd":"preview","arg":"on"})"));
            for (int i = 0; i < 80 && (srv7.ClientCount() != 2 || srv7.PreviewSubscriberCount() != 1); i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            Check(srv7.ClientCount() == 2 && srv7.PreviewSubscriberCount() == 1,
                  "two dashboards, one asking for the preview");

            SendAll(good, Frame(true, 1, R"({"cmd":"hello"})"));
            for (int i = 0; i < 80 && countSeenInCallback.load() < 0; i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            Check(countSeenInCallback.load() == 2,
                  "the command callback can call back into the server",
                  std::to_string(countSeenInCallback.load()));

            // The healthy dashboard reads every frame and keeps the last
            // sequence number it saw.
            std::atomic<int> goodFrames{0}, lastSeq{-1};
            std::atomic<bool> inOrder{true};
            std::thread reader([&]() {
                std::string b;
                char buf[16384];
                for (;;) {
                    const int n = recv(good, buf, sizeof(buf), 0);
                    if (n <= 0) break;
                    b.append(buf, n);
                    for (;;) {
                        if (b.size() < 2) break;
                        size_t len = (unsigned char)b[1] & 0x7F, hdr = 2;
                        if (len == 126) {
                            if (b.size() < 4) break;
                            len = ((unsigned char)b[2] << 8) | (unsigned char)b[3]; hdr = 4;
                        } else if (len == 127) {
                            if (b.size() < 10) break;
                            len = 0;
                            for (int k = 2; k < 10; k++) len = (len << 8) | (unsigned char)b[k];
                            hdr = 10;
                        }
                        if (b.size() < hdr + len) break;
                        if ((unsigned char)b[0] == 0x81) {
                            const std::string p = b.substr(hdr, len);
                            const size_t at = p.find("\"seq\":");
                            if (at != std::string::npos) {
                                const int seq = atoi(p.c_str() + at + 6);
                                if (seq != lastSeq.load() + 1) inOrder = false;
                                lastSeq = seq;
                                goodFrames++;
                            }
                        }
                        b.erase(0, hdr + len);
                    }
                }
            });

            const int kMessages = 150;
            const std::string pad(32 * 1024, 'x');
            std::vector<uint8_t> picture(100 * 1024, 0x5A);
            double worstMs = 0;
            int picturesQueued = 0;
            for (int i = 0; i < kMessages; i++) {
                const std::string json = "{\"seq\":" + std::to_string(i) + ",\"pad\":\"" + pad + "\"}";
                const auto t0 = std::chrono::steady_clock::now();
                srv7.Broadcast(json);
                picturesQueued += srv7.BroadcastPreview(picture);
                const double ms = std::chrono::duration<double, std::milli>(
                                      std::chrono::steady_clock::now() - t0).count();
                worstMs = std::max(worstMs, ms);
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            char worst[32];
            snprintf(worst, sizeof(worst), "worst %.1f ms", worstMs);
            Check(worstMs < 100.0, "no broadcast call waits on the stuck dashboard", worst);
            Check(picturesQueued < kMessages / 2, "  which skips pictures while it is behind",
                  std::to_string(picturesQueued) + " queued");

            for (int i = 0; i < 100 && goodFrames.load() < kMessages; i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            Check(goodFrames.load() == kMessages && inOrder.load(),
                  "the healthy dashboard gets every message, in order",
                  std::to_string(goodFrames.load()) + " of " + std::to_string(kMessages));

            const int waitMs = (int)WebSocketServer::SEND_STALL_MS + 3000;
            for (int i = 0; i < waitMs / 50 && srv7.ClientCount() != 1; i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            Check(srv7.ClientCount() == 1, "the stuck dashboard is dropped, the healthy one kept");

            shutdown(good, 2);     // SD_BOTH: wakes the reader's recv
            reader.join();
            closesocket(good);
            closesocket(stuck);
            srv7.Stop();
        }
    }

    printf("\n%s\n", g_fail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return g_fail == 0 ? 0 : 1;
}
