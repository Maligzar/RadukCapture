#pragma once
// ============================================================
// DewHeaterLink.h -- the Smart DewHeater Controller 2x, found, polled
// and told what to do, on a thread of its own (2026-12-23).
//
// Finding it: the caller hands in the COM ports worth trying -- rig.ini
// [Rig] DewHeaterPort first, then any USB serial port with the 2x's
// USB id (15A2:A50F) from the USB scan. No other port is ever opened:
// a blind probe at 115200 is a stream of garbage to whatever else
// is on a COM port, the mount's hand control included. A port answers
// only if GET_MODEL at 0xBB says 1 (the 2x); the 4x (model 2) is
// refused, its ports are laid out differently and nobody has checked
// it.
//
// Connected: every 2 s one poll of five exchanges -- both heaters, the
// 12 V jack, the air sensor, the supply. A command from the panel goes
// out before the next poll, then a poll follows at once so the panel
// shows what the controller did, not what was asked. Three failed
// polls in a row is a lost link; the search starts again every 5 s.
//
// Connecting never writes a setting. The controller keeps running on
// its own settings when RadukCapture starts, stops or loses the cable.
// ============================================================

#include "DewHeaterAux.h"
#include "DewHeaterSim.h"
#include "CoreLog.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace raduk::core::dew {

// One serial line. Read waits at most timeoutMs and returns what came.
struct Transport {
    virtual ~Transport() = default;
    virtual bool Open(const std::string& port, std::string& why) = 0;
    virtual void Close() = 0;
    virtual bool Write(const std::vector<uint8_t>& b) = 0;
    virtual std::vector<uint8_t> Read(int timeoutMs) = 0;
    virtual void Flush() = 0;
};

#ifdef _WIN32
class SerialTransport : public Transport {
public:
    ~SerialTransport() override { Close(); }
    bool Open(const std::string& port, std::string& why) override {
        Close();
        const std::string path = "\\\\.\\" + port;
        m_h = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (m_h == INVALID_HANDLE_VALUE) {
            const DWORD e = GetLastError();
            why = (e == ERROR_ACCESS_DENIED || e == ERROR_SHARING_VIOLATION)
                ? port + " is held by another program (CPWI or an ASCOM driver?)"
                : port + " would not open (error " + std::to_string(e) + ")";
            m_h = nullptr;
            return false;
        }
        DCB dcb = {};
        dcb.DCBlength = sizeof(dcb);
        GetCommState(m_h, &dcb);
        dcb.BaudRate = kBaud; dcb.ByteSize = 8; dcb.Parity = NOPARITY; dcb.StopBits = ONESTOPBIT;
        dcb.fBinary = TRUE; dcb.fParity = FALSE;
        dcb.fOutxCtsFlow = FALSE; dcb.fOutxDsrFlow = FALSE; dcb.fDsrSensitivity = FALSE;
        dcb.fOutX = FALSE; dcb.fInX = FALSE;
        dcb.fDtrControl = DTR_CONTROL_ENABLE; dcb.fRtsControl = RTS_CONTROL_ENABLE;
        if (!SetCommState(m_h, &dcb)) { why = port + ": 115200 8N1 refused"; Close(); return false; }
        Flush();
        return true;
    }
    void Close() override { if (m_h) { CloseHandle(m_h); m_h = nullptr; } }
    bool Write(const std::vector<uint8_t>& b) override {
        if (!m_h) return false;
        COMMTIMEOUTS to = {};
        to.WriteTotalTimeoutConstant = 300;
        SetCommTimeouts(m_h, &to);
        DWORD wrote = 0;
        return WriteFile(m_h, b.data(), (DWORD)b.size(), &wrote, nullptr) && wrote == b.size();
    }
    std::vector<uint8_t> Read(int timeoutMs) override {
        std::vector<uint8_t> out;
        if (!m_h) return out;
        COMMTIMEOUTS to = {};
        to.ReadIntervalTimeout = 20;      // a reply arrives in one burst
        to.ReadTotalTimeoutConstant = (DWORD)std::max(1, timeoutMs);
        SetCommTimeouts(m_h, &to);
        uint8_t buf[64];
        DWORD got = 0;
        if (ReadFile(m_h, buf, sizeof buf, &got, nullptr) && got) out.assign(buf, buf + got);
        return out;
    }
    void Flush() override { if (m_h) PurgeComm(m_h, PURGE_RXCLEAR | PURGE_TXCLEAR); }
private:
    HANDLE m_h = nullptr;
};
#endif

// The stand-in on the other end of an imaginary cable.
class SimTransport : public Transport {
public:
    explicit SimTransport(std::shared_ptr<Sim> sim) : m_sim(std::move(sim)) {}
    bool Open(const std::string&, std::string& why) override {
        if (m_sim->unplugged) { why = "the stand-in is unplugged"; return false; }
        m_open = true; return true;
    }
    void Close() override { m_open = false; m_pending.clear(); }
    bool Write(const std::vector<uint8_t>& b) override {
        if (!m_open) return false;
        const auto r = m_sim->Exchange(b, Now());
        m_pending.insert(m_pending.end(), r.begin(), r.end());
        return true;
    }
    std::vector<uint8_t> Read(int timeoutMs) override {
        if (m_pending.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(std::min(timeoutMs, 50)));
            return {};
        }
        std::vector<uint8_t> out(m_pending.begin(), m_pending.end());
        m_pending.clear();
        return out;
    }
    void Flush() override { m_pending.clear(); }
    static double Now() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }
private:
    std::shared_ptr<Sim> m_sim;
    std::deque<uint8_t> m_pending;
    bool m_open = false;
};

class Link {
public:
    using PortSource = std::function<std::vector<std::string>()>;

    // The factory makes a fresh transport for each port tried.
    Link(std::function<std::unique_ptr<Transport>()> factory, PortSource ports, bool emulator)
        : m_factory(std::move(factory)), m_ports(std::move(ports)) { m_snap.emulator = emulator; }
    ~Link() { Stop(); }

    void Start() {
        if (m_thread.joinable()) return;
        m_quit = false;
        m_thread = std::thread([this] { Run(); });
    }
    void Stop() {
        { std::lock_guard<std::mutex> g(m_mx); m_quit = true; }
        m_cv.notify_all();
        if (m_thread.joinable()) m_thread.join();
    }

    Snapshot Get() const { std::lock_guard<std::mutex> g(m_mx); return m_snap; }

    // From the panel. Refused (false) while there is no controller.
    bool Send(const Command& c) {
        std::lock_guard<std::mutex> g(m_mx);
        if (!m_snap.Connected()) return false;
        m_cmds.push_back(c);
        m_cv.notify_all();
        return true;
    }

    // Tests: one exchange, outside the thread (the thread must not run).
    bool ExchangeForTest(Transport& t, uint8_t dst, Cmd c, const std::vector<uint8_t>& data,
                         std::vector<uint8_t>& reply) {
        return Exchange(t, dst, c, data, reply);
    }

    static constexpr int kPollMs = 2000;
    static constexpr int kSearchMs = 5000;
    static constexpr int kExchangeMs = 500;
    static constexpr int kFaultsToLose = 3;

private:
    bool Exchange(Transport& t, uint8_t dst, Cmd c, const std::vector<uint8_t>& data,
                  std::vector<uint8_t>& reply) {
        if (!t.Write(Request(dst, c, data))) return false;
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(kExchangeMs);
        for (;;) {
            Frame f;
            while (m_deframer.Next(f)) {
                // A reply swaps our addresses: an echo of the request, or
                // traffic for another device, never matches.
                if (f.src == dst && f.dst == kSource && f.cmd == (uint8_t)c) {
                    reply = std::move(f.data);
                    return true;
                }
            }
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                until - std::chrono::steady_clock::now()).count();
            if (left <= 0) return false;
            m_deframer.Feed(t.Read((int)left));
        }
    }

    // GET_VERSION and GET_MODEL at 0xBB; nothing is written that changes anything.
    bool Identify(Transport& t, std::string& fw, std::string& why, bool& refused) {
        std::vector<uint8_t> r;
        refused = false;
        if (!Exchange(t, kIdentity, Cmd::GetVersion, {}, r)) { why = "no AUX answer"; return false; }
        fw = DecodeVersion(r);
        if (!Exchange(t, kIdentity, Cmd::GetModel, {}, r) || r.empty()) { why = "no model answer"; return false; }
        if (r[0] != 1) {
            refused = true;
            why = r[0] == 2 ? "a Smart DewHeater & Power Controller 4x: not supported yet"
                            : "an AUX device that is not a Smart DewHeater 2x (model " + std::to_string(r[0]) + ")";
            return false;
        }
        return true;
    }

    bool Poll(Transport& t, Snapshot& s) {
        std::vector<uint8_t> r;
        int ok = 0;
        for (int i = 0; i < kHeaters; ++i)
            if (Exchange(t, kPorts, Cmd::GetDhPortInfo, { (uint8_t)i }, r)) { s.heater[i] = DecodeHeater(r); ++ok; }
        if (Exchange(t, kPorts, Cmd::GetPortInfo, { kPowerPortIndex }, r)) { s.out12 = DecodePowerPort(r); ++ok; }
        if (Exchange(t, kPorts, Cmd::GetEnvironment, {}, r)) { s.env = DecodeEnvironment(r); ++ok; }
        if (Exchange(t, kPorts, Cmd::GetInputPower, {}, r)) { s.input = DecodeInputPower(r); ++ok; }
        return ok >= 3;   // a slow answer or two is not a lost controller
    }

    void Publish(const Snapshot& s) { std::lock_guard<std::mutex> g(m_mx); m_snap = s; }
    bool WaitFor(int ms) {   // true = quit
        std::unique_lock<std::mutex> lk(m_mx);
        m_cv.wait_for(lk, std::chrono::milliseconds(ms), [this] { return m_quit || !m_cmds.empty(); });
        return m_quit;
    }

    void Run() {
        Snapshot s = Get();
        std::unique_ptr<Transport> t;
        std::string lastWhy;
        while (!m_quit) {
            // ── search ──
            s.link = s.link == Snapshot::Link::Connected ? Snapshot::Link::Lost : s.link;
            const std::vector<std::string> ports = m_ports ? m_ports() : std::vector<std::string>{};
            bool found = false;
            std::string why = ports.empty()
                ? "no USB serial port with the 2x's id (15A2:A50F); plug in its USB-C cable, or set DewHeaterPort in rig.ini"
                : std::string();
            for (const std::string& p : ports) {
                t = m_factory();
                std::string w;
                if (!t->Open(p, w)) { why = w; continue; }
                m_deframer.Clear();
                std::string fw; bool refused = false;
                if (Identify(*t, fw, w, refused)) {
                    s = Snapshot{}; s.emulator = Get().emulator;
                    s.link = Snapshot::Link::Connected; s.port = p; s.firmware = fw;
                    found = true;
                    CoreLog("[DEW] connected: Smart DewHeater 2x on %s, firmware %s%s\n",
                            p.c_str(), fw.c_str(), s.emulator ? " (emulator stand-in)" : "");
                    break;
                }
                why = p + ": " + w;
                if (refused) s.link = Snapshot::Link::Refused;
                t->Close();
            }
            if (!found) {
                if (s.link != Snapshot::Link::Refused && s.link != Snapshot::Link::Lost) s.link = Snapshot::Link::Searching;
                s.why = why;
                if (why != lastWhy) { CoreLog("[DEW] not connected: %s\n", why.c_str()); lastWhy = why; }
                Publish(s);
                if (WaitFor(kSearchMs)) break;
                { std::lock_guard<std::mutex> g(m_mx); m_cmds.clear(); }
                continue;
            }
            lastWhy.clear();

            // ── connected ──
            int faults = 0;
            if (Poll(*t, s)) ++s.polls;
            Publish(s);
            while (!m_quit) {
                bool sent = false;
                for (;;) {
                    Command c;
                    {
                        std::lock_guard<std::mutex> g(m_mx);
                        if (m_cmds.empty()) break;
                        c = m_cmds.front(); m_cmds.pop_front();
                    }
                    std::vector<uint8_t> r;
                    bool ok = true;
                    for (const auto& fr : Frames(c)) {
                        Frame f; Deframer d; d.Feed(fr); d.Next(f);
                        ok = Exchange(*t, f.dst, (Cmd)f.cmd, f.data, r) && ok;
                    }
                    CoreLog("[DEW] %s: %s\n", Describe(c).c_str(), ok ? "done" : "no acknowledgement");
                    sent = true;
                }
                if (Poll(*t, s)) { faults = 0; ++s.polls; }
                else if (++faults >= kFaultsToLose) {
                    s.link = Snapshot::Link::Lost;
                    s.why = s.port + " stopped answering";
                    CoreLog("[DEW] lost: %s\n", s.why.c_str());
                    Publish(s);
                    t->Close();
                    break;
                }
                Publish(s);
                (void)sent;
                if (WaitFor(kPollMs)) break;
            }
            if (m_quit) break;
            if (WaitFor(kSearchMs)) break;
        }
        if (t) t->Close();
    }

    std::function<std::unique_ptr<Transport>()> m_factory;
    PortSource m_ports;
    mutable std::mutex m_mx;
    std::condition_variable m_cv;
    std::deque<Command> m_cmds;
    Snapshot m_snap;
    Deframer m_deframer;
    std::thread m_thread;
    std::atomic<bool> m_quit{false};
};

} // namespace raduk::core::dew
