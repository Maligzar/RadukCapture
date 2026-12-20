#pragma once
// ============================================================
//  OllamaTransport.h -- phase 214.0: one non-streaming request to the
//  local model, cancellable from another thread
//
//  The object panel's facts (core/FactWorker.h) ask the same Ollama server
//  the AI assistant uses (core/AIAssistant.h: localhost:11434, /api/chat,
//  llama3.2:3b on StarMachine's CPU). Unlike the assistant it wants one
//  short answer, not a stream, and it must stop the moment a recording
//  starts: Cancel() closes the request handle, which makes a blocked
//  WinHttpReceiveResponse / WinHttpReadData return at once, and Ollama
//  stops generating when its client goes away.
//
//  The handle is guarded by a mutex so it is closed exactly once: by
//  Cancel() if it gets there first, else by Post() when it is done.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <mutex>
#include <string>

#pragma comment(lib, "winhttp.lib")

namespace raduk::core::objectfacts {

class OllamaTransport {
public:
    explicit OllamaTransport(std::wstring host = L"localhost", INTERNET_PORT port = 11434)
        : m_host(std::move(host)), m_port(port) {}

    bool Post(const std::string& body, std::string& reply, std::string& why,
              const std::atomic<bool>& cancel) {
        reply.clear();
        why.clear();
        if (cancel.load()) { why = "cancelled"; return false; }
        HINTERNET hs = WinHttpOpen(L"RadukCapture/2 facts", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hs) { why = "WinHttpOpen failed"; return false; }
        // Resolve, connect, send: 3 s each (it is this PC). Receive: 90 s --
        // a 3B model on the CPU, cold, takes a while for its first token.
        WinHttpSetTimeouts(hs, 3000, 3000, 3000, 90000);
        HINTERNET hc = WinHttpConnect(hs, m_host.c_str(), m_port, 0);
        HINTERNET hr = hc ? WinHttpOpenRequest(hc, L"POST", L"/api/chat", nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES, 0)
                          : nullptr;
        if (!hr) {
            why = "cannot reach Ollama on localhost:11434";
            if (hc) WinHttpCloseHandle(hc);
            WinHttpCloseHandle(hs);
            return false;
        }
        {
            std::lock_guard<std::mutex> lk(m_mu);
            m_req = hr;
        }
        // A cancel that arrived between the check above and now found no
        // handle to close; it is honoured by not sending at all.

        bool ok = false;
        DWORD code = 0;
        const wchar_t* hdr = L"Content-Type: application/json\r\n";
        if (!cancel.load() && WinHttpSendRequest(hr, hdr, (DWORD)-1L, (LPVOID)body.data(), (DWORD)body.size(),
                               (DWORD)body.size(), 0) &&
            !cancel.load() && WinHttpReceiveResponse(hr, nullptr) && !cancel.load()) {
            DWORD sz = sizeof(code);
            WinHttpQueryHeaders(hr, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
            ok = true;
            for (;;) {
                if (cancel.load()) break;   // Cancel() may have closed hr
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(hr, &avail) || avail == 0) break;
                // One sentence and Ollama's timing fields: a few KB.
                if (reply.size() + avail > 64 * 1024) { ok = false; why = "reply too large"; break; }
                std::string chunk(avail, '\0');
                DWORD got = 0;
                if (!WinHttpReadData(hr, chunk.data(), avail, &got) || got == 0) break;
                reply.append(chunk.data(), got);
            }
        } else if (why.empty()) {
            why = "no answer from Ollama (error " + std::to_string(GetLastError()) + ")";
        }
        {
            std::lock_guard<std::mutex> lk(m_mu);
            if (m_req == hr) { WinHttpCloseHandle(hr); m_req = nullptr; }   // else Cancel closed it
        }
        WinHttpCloseHandle(hc);
        WinHttpCloseHandle(hs);
        if (cancel.load()) { why = "cancelled"; return false; }
        if (ok && code != 200) {
            why = "Ollama answered HTTP " + std::to_string(code) + " (is the model pulled?)";
            return false;
        }
        return ok;
    }

    void Cancel() {
        std::lock_guard<std::mutex> lk(m_mu);
        if (m_req) { WinHttpCloseHandle(m_req); m_req = nullptr; }
    }

private:
    std::wstring m_host;
    INTERNET_PORT m_port;
    std::mutex m_mu;
    HINTERNET m_req = nullptr;
};

} // namespace raduk::core::objectfacts
