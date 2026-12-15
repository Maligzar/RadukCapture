#pragma once
// ============================================================
//  SntpStandIn.h -- a time server on the loopback, for tests
//
//  2026-12-15, phase 141.1b. The clock check (SntpClient.h) had never
//  received a reply: the container that wrote it cannot send UDP, and
//  the app had never been run with it. This answers SNTP requests on
//  127.0.0.1, on a port Windows picks, with a clock that is UTC plus a
//  chosen offset, so the real socket code -- getaddrinfo, sendto, recv
//  with its timeout, the originate echo -- runs end to end on CI.
//
//  Used by tests/sntp_offset.cpp (section 8) and, in the emulator build
//  only, by the mutual-event scenario (RADUK_EMU_SNTP). It is never a
//  substitute for a real server: a reply from it proves the code, not
//  the PC's clock. Clear-night item for a reply from StarMachine's
//  network to a real one.
//
//  Its clock is the PC clock plus offsetSec, so a client measuring
//  against it finds offsetSec back as Sample::offsetSec ("UTC minus the
//  PC clock", with this standing in for UTC).
// ============================================================

#include "Sntp.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <atomic>
#include <cstring>
#include <thread>

#pragma comment(lib, "ws2_32.lib")

namespace raduk::net {

class SntpStandIn {
public:
    struct Options {
        double offsetSec = 0.0;   // what a client should measure: server minus PC
        int    stratum   = 2;
        bool   badEcho   = false; // echo a wrong originate time (a stale or forged reply)
    };

    ~SntpStandIn() { Stop(); }

    // Binds 127.0.0.1 on a free port and starts answering. Returns the
    // port, or 0 if it could not.
    int Start(const Options& o) {
        Stop();
        m_opt = o;
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 0;
        m_wsa = true;
        m_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (m_sock == INVALID_SOCKET) { Stop(); return 0; }
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = 0;
        inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
        if (bind(m_sock, (sockaddr*)&a, sizeof(a)) != 0) { Stop(); return 0; }
        int len = sizeof(a);
        if (getsockname(m_sock, (sockaddr*)&a, &len) != 0) { Stop(); return 0; }
        m_port = ntohs(a.sin_port);
        DWORD tmo = 200;   // so Stop is never kept waiting long
        setsockopt(m_sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tmo, sizeof(tmo));
        m_run.store(true);
        m_thread = std::thread([this]() { Serve(); });
        return m_port;
    }

    void Stop() {
        m_run.store(false);
        if (m_thread.joinable()) m_thread.join();
        if (m_sock != INVALID_SOCKET) { closesocket(m_sock); m_sock = INVALID_SOCKET; }
        if (m_wsa) { WSACleanup(); m_wsa = false; }
        m_port = 0;
    }

    int Port() const { return m_port; }
    int Answered() const { return m_answered.load(); }

private:
    static double PcNow() {
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        ULARGE_INTEGER u;
        u.LowPart = ft.dwLowDateTime;
        u.HighPart = ft.dwHighDateTime;
        return (double)u.QuadPart / 1e7 - 11644473600.0;
    }

    void Serve() {
        while (m_run.load()) {
            uint8_t q[128];
            sockaddr_storage from{};
            int flen = sizeof(from);
            const int n = recvfrom(m_sock, (char*)q, sizeof(q), 0, (sockaddr*)&from, &flen);
            if (n < 48) continue;                 // timeout, error or not a request
            if ((q[0] & 7) != 3) continue;        // only client requests
            const double t2 = PcNow() + m_opt.offsetSec;
            uint8_t r[48] = {};
            r[0] = (uint8_t)((0 << 6) | (4 << 3) | 4);   // LI 0, v4, server
            r[1] = (uint8_t)m_opt.stratum;
            r[2] = q[2];
            r[3] = (uint8_t)0xEC;                        // precision about 2^-20 s
            memcpy(&r[12], "LOCL", 4);
            memcpy(&r[24], &q[40], 8);                   // originate = the request's transmit time
            if (m_opt.badEcho) r[31] ^= 0x5A;
            sntp::PutTimestamp(&r[16], t2 - 1.0);         // reference: a second ago
            sntp::PutTimestamp(&r[32], t2);
            sntp::PutTimestamp(&r[40], PcNow() + m_opt.offsetSec);
            sendto(m_sock, (const char*)r, 48, 0, (sockaddr*)&from, flen);
            m_answered.fetch_add(1);
        }
    }

    Options m_opt;
    SOCKET  m_sock = INVALID_SOCKET;
    bool    m_wsa = false;
    int     m_port = 0;
    std::atomic<bool> m_run{false};
    std::atomic<int>  m_answered{0};
    std::thread m_thread;
};

}  // namespace raduk::net
