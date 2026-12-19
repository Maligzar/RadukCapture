#pragma once
// ============================================================
// FlightClient.h -- phase 204.0: polls the flight feed on its own thread
//
// One source, straight from the capture PC (the owner, 2026-12-19:
// "never from Elminster"): adsb.fi on the internet, or a local ADS-B
// receiver at FlightReceiverUrl. Every 5 s while it answers, every 15 s
// while it does not. adsb.fi allows 1 request a second, so 5 s is a
// fifth of what it permits; one reply for a 40 km circle is a few KB.
//
// Down is an ordinary state, never an error box: the indicator turns red
// and the log says why, once per change. Nothing waits on this thread.
//
// The internet request goes through the caller's fetch, which in the app
// is SatDesk::HttpGet: the one place the offline rule is kept (phase
// 151), so Offline=1 asks nothing and a missing network is noticed once.
// The receiver is on the home network and is asked here directly.
//
// Parsing and the indicator are FlightFeed.h's, tested there.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "FlightFeed.h"

#pragma comment(lib, "winhttp.lib")

namespace raduk::net {

class FlightClient {
public:
    // The internet fetch: GET https://host/path into body.
    enum class NetResult { Ok, Offline, Failed };
    using InternetGet = std::function<NetResult(const std::string& host, const std::string& path, std::string& body)>;
    using LogFn = std::function<void(const std::string&)>;

    struct Options {
        FlightSource source = FlightSource::Internet;
        std::string  receiverUrl;          // FlightReceiverUrl
        bool         siteSet = false;
        double       latDeg = 0, lonDeg = 0;
        double       radiusKm = 40.0;      // FlightRadiusKm
    };

    ~FlightClient() { Stop(); }

    void Start(const Options& o, InternetGet get, LogFn log) {
        Stop();
        m_opt = o;
        m_get = std::move(get);
        m_log = std::move(log);
        {
            std::lock_guard<std::mutex> lk(m_mu);
            m_status = FlightStatus{};
            m_status.source = o.source;
        }
        if (o.source == FlightSource::Off) {
            if (m_log) m_log("[FLIGHTS] off (FlightSource=off in rig.ini)");
            return;
        }
        m_stop = false;
        m_thread = std::thread([this] { Run(); });
    }

    void Stop() {
        {
            std::lock_guard<std::mutex> lk(m_waitMu);
            m_stop = true;
        }
        m_cv.notify_all();
        if (m_thread.joinable()) m_thread.join();
    }

    FlightStatus Get() const {
        std::lock_guard<std::mutex> lk(m_mu);
        return m_status;
    }

    static double NowUnix() {
        using namespace std::chrono;
        return duration<double>(system_clock::now().time_since_epoch()).count();
    }

private:
    static constexpr int kPollOkSec   = 5;
    static constexpr int kPollFailSec = 15;

    void Run() {
        FlightLight lastLight = FlightLight::Off;
        FlightFail  lastFail  = FlightFail::None;
        bool first = true;
        for (;;) {
            FlightFail fail = FlightFail::None;
            int http = 0;
            std::string body;
            const double asked = NowUnix();
            if (m_opt.source == FlightSource::Internet) {
                if (!m_opt.siteSet) fail = FlightFail::NoSite;
                else {
                    const NetResult nr = m_get ? m_get(kAdsbFiHost,
                                                       AdsbFiPath(m_opt.latDeg, m_opt.lonDeg, m_opt.radiusKm), body)
                                               : NetResult::Failed;
                    if (nr == NetResult::Offline) fail = FlightFail::Offline;
                    else if (nr == NetResult::Failed) fail = FlightFail::Unreachable;
                }
            } else {
                HttpUrl u;
                if (!ParseHttpUrl(m_opt.receiverUrl, u)) fail = FlightFail::BadUrl;
                else if (!m_opt.siteSet) fail = FlightFail::NoSite;
                else if (!HttpGetPlain(u, http, body)) fail = FlightFail::Unreachable;
                else if (http != 200) fail = FlightFail::Refused;
            }

            const double got = NowUnix();
            FlightReply reply;
            if (fail == FlightFail::None) {
                reply = ParseAdsbV2(body, got);
                if (!reply.ok) fail = FlightFail::BadReply;
                else KeepWithin(reply.aircraft, m_opt.latDeg, m_opt.lonDeg, m_opt.radiusKm);
            }

            FlightIndicator ind;
            {
                std::lock_guard<std::mutex> lk(m_mu);
                m_status.lastAttemptUnix = asked;
                m_status.lastFail = fail;
                m_status.lastHttp = http;
                if (fail == FlightFail::None) {
                    m_status.everOk = true;
                    m_status.aircraft = std::move(reply.aircraft);
                    m_status.receivedUnix = got;
                }
                ind = MakeFlightIndicator(m_status, got);
            }
            // The log gets the changes, not every poll: a night without a
            // network would otherwise write the same line 2000 times.
            if (m_log && (first || ind.light != lastLight || (fail != lastFail && fail != FlightFail::None))) {
                m_log("[FLIGHTS] " + ind.detail);
                if (first && m_opt.source == FlightSource::Internet && fail == FlightFail::None)
                    m_log("[FLIGHTS] Aircraft positions courtesy of adsb.fi (https://adsb.fi), personal use");
            }
            lastLight = ind.light;
            lastFail = fail;
            first = false;

            std::unique_lock<std::mutex> lk(m_waitMu);
            const int wait = fail == FlightFail::None ? kPollOkSec : kPollFailSec;
            if (m_cv.wait_for(lk, std::chrono::seconds(wait), [this] { return m_stop.load(); }))
                return;
        }
    }

    // A plain-HTTP GET on the home network, for the receiver. Short
    // timeouts: it is a LAN box that answers in milliseconds or not at all.
    static bool HttpGetPlain(const HttpUrl& u, int& http, std::string& body) {
        http = 0; body.clear();
        HINTERNET hs = WinHttpOpen(L"RadukCapture", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hs) return false;
        WinHttpSetTimeouts(hs, 3000, 3000, 3000, 5000);
        const std::wstring host(u.host.begin(), u.host.end()), path(u.path.begin(), u.path.end());
        HINTERNET hc = WinHttpConnect(hs, host.c_str(), (INTERNET_PORT)u.port, 0);
        HINTERNET hr = hc ? WinHttpOpenRequest(hc, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES, 0)
                          : nullptr;
        bool ok = false;
        if (hr && WinHttpSendRequest(hr, L"Accept: application/json\r\n", (DWORD)-1L,
                                     WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hr, nullptr)) {
            DWORD code = 0, sz = sizeof(code);
            WinHttpQueryHeaders(hr, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
            http = (int)code;
            ok = true;
            for (;;) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(hr, &avail) || avail == 0) break;
                // A receiver hearing 300 km of sky sends a few hundred KB.
                if (body.size() + avail > 4u * 1024u * 1024u) { body.clear(); ok = false; break; }
                std::string chunk(avail, '\0');
                DWORD n = 0;
                if (!WinHttpReadData(hr, chunk.data(), avail, &n) || n == 0) break;
                body.append(chunk.data(), n);
            }
        }
        if (hr) WinHttpCloseHandle(hr);
        if (hc) WinHttpCloseHandle(hc);
        WinHttpCloseHandle(hs);
        return ok;
    }

    Options                 m_opt;
    InternetGet             m_get;
    LogFn                   m_log;
    std::thread             m_thread;
    std::atomic<bool>       m_stop{false};
    std::mutex              m_waitMu;
    std::condition_variable m_cv;
    mutable std::mutex      m_mu;
    FlightStatus            m_status;
};

} // namespace raduk::net
