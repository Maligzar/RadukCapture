// ============================================================
//  The mount's port reopened while its link is lost (phase 219.2)
//
//  Roadmap Track 0 row 4: "the mount gets no automatic reconnect". Debt S5
//  (tests/mount_link.cpp) locks moves when the hand control stops
//  answering, and sees the link come back only if the same serial handle
//  answers again. A USB serial adapter that drops off the bus and comes
//  back is a new device: the old handle never answers, and the link stayed
//  lost until the app was told to disconnect and connect.
//
//  This runs the REAL driver (src/core/NexStarMount.cpp) over a fake port
//  whose handle can go stale: once stale it answers nothing until the
//  driver reopens it, and a reopen fails while the adapter is "unplugged".
//
//  1. The schedule on its own: when the first try comes, how far apart the
//     rest are, and that it starts again once the link is back
//  2. A healthy link is never reopened
//  3. The adapter drops off the bus: lost, locked; reopens fail while it
//     is away, and no move is written
//  4. It comes back: a reopen finds it, the link is restored, moves stay
//     locked until STOP, then the mount moves
//  5. As before 219.2 (reopens put off): the same stale port stays lost
// ============================================================
#include "core/NexStarMount.h"
#include "core/MountLink.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static long long NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
static bool WaitFor(const std::function<bool()>& f, int ms) {
    const long long end = NowMs() + ms;
    while (NowMs() < end) {
        if (f()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return f();
}

// A hand control behind a USB adapter. stale: the handle the driver holds
// is dead (answers nothing) until Reopen; unplugged: Reopen fails.
class AdapterPort : public NexStarTestPort {
public:
    std::atomic<bool> stale{false}, unplugged{false};
    std::atomic<int>  reopenCalls{0};

    bool Write(const void* data, DWORD len, DWORD* written) override {
        std::lock_guard<std::mutex> lk(m_mutex);
        const std::string cmd((const char*)data, (size_t)len);
        m_writes.push_back(cmd);
        *written = len;
        if (!stale.load()) Answer(cmd);
        return true;
    }
    bool Read(void* data, DWORD len, DWORD* got) override {
        DWORD n = 0;
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            while (n < len && !m_rx.empty()) { ((char*)data)[n++] = m_rx.front(); m_rx.pop_front(); }
        }
        if (n == 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));   // the timeout
        *got = n;
        return true;
    }
    void PurgeRx() override { std::lock_guard<std::mutex> lk(m_mutex); m_rx.clear(); }
    bool Reopen() override {
        ++reopenCalls;
        if (unplugged.load()) return false;
        std::lock_guard<std::mutex> lk(m_mutex);
        m_rx.clear();
        stale = false;   // a fresh handle on the adapter that came back
        return true;
    }
    std::vector<std::string> Writes() const { std::lock_guard<std::mutex> lk(m_mutex); return m_writes; }
    size_t Count() const { std::lock_guard<std::mutex> lk(m_mutex); return m_writes.size(); }

private:
    void Say(const char* s, size_t n) { for (size_t i = 0; i < n; ++i) m_rx.push_back(s[i]); }
    void Answer(const std::string& c) {
        switch (c[0]) {
            case 'e': Say("40000000,10000000#", 18); break;
            case 'z': Say("10000000,08000000#", 18); break;
            case 't': { const char r[2] = { 1, '#' }; Say(r, 2); break; }
            case 'J': { const char r[2] = { 1, '#' }; Say(r, 2); break; }
            case 'L': Say("0#", 2); break;
            case 'K': Say("K#", 2); break;
            default:  Say("#", 1); break;
        }
    }
    mutable std::mutex m_mutex;
    std::deque<char> m_rx;
    std::vector<std::string> m_writes;
};

static bool IsMove(const std::string& w) {   // a 'P' with a non-zero rate, or a GoTo
    if (!w.empty() && w[0] == 'r') return true;
    if (w.size() != 8 || w[0] != 'P') return false;
    if (w[1] == 2) return w[4] != 0;
    if (w[1] == 3) return w[4] != 0 || w[5] != 0;
    return false;
}
static int CountFrom(const std::vector<std::string>& w, size_t from, const std::function<bool(const std::string&)>& f) {
    int n = 0;
    for (size_t i = from; i < w.size(); ++i) if (f(w[i])) n++;
    return n;
}

int main() {
    printf("\n=== The mount's port reopened while its link is lost (phase 219.2) ===\n");

    printf("\n1. The schedule on its own\n");
    {
        MountReopenSchedule s;
        Check(!s.Due(false, 0) && !s.Due(false, 100000), "a link that is up is never reopened");
        Check(!s.Due(true, 1000), "the loss starts the clock; no try at once");
        Check(!s.Due(true, 1000 + 7999), "nothing before 8 s");
        Check(s.Due(true, 1000 + 8000) && s.Tries() == 1, "the first try 8 s after the loss");
        long long t = 9000;
        std::vector<long long> gaps;
        for (int i = 0; i < 6; ++i) {
            long long u = t + 1;
            while (!s.Due(true, u)) u += 1;
            gaps.push_back(u - t); t = u;
        }
        std::string g;
        for (auto x : gaps) g += std::to_string(x / 1000) + " ";
        Check(gaps[0] == 16000 && gaps[1] == 32000 && gaps[2] == 60000 && gaps[5] == 60000,
              "then 16, 32, and a minute apart for as long as it lasts", g + "s");
        Check(!s.Due(false, t + 1) && s.Tries() == 0, "the link back resets it");
        Check(!s.Due(true, t + 2) && s.Due(true, t + 2 + 8000), "a new loss waits 8 s again");
    }

    AdapterPort port;
    NexStarMount mount;
    std::atomic<bool> beating{true};
    std::thread heart([&] { while (beating) { mount.Heartbeat(); std::this_thread::sleep_for(std::chrono::milliseconds(100)); } });

    printf("\n2. A healthy link is never reopened\n");
    {
        mount.SetReopenTiming(300, 1200);
        Check(mount.ConnectForTest(&port, 2, 8000), "the driver runs over the fake adapter");
        double ra = 0, dec = 0;
        Check(WaitFor([&] { return mount.GetRADec(ra, dec); }, 3000), "the poll reads the position");
        std::this_thread::sleep_for(std::chrono::milliseconds(2500));
        Check(port.reopenCalls.load() == 0 && mount.PortReopens() == 0, "no reopen in 2.5 s of good polls",
              std::to_string(port.reopenCalls.load()));
    }

    printf("\n3. The adapter drops off the bus\n");
    size_t fromLoss = 0;
    {
        port.unplugged = true;
        port.stale = true;
        fromLoss = port.Count();
        Check(WaitFor([&] { return mount.LinkLost(); }, 5000), "the link is lost");
        // The lock is latched just after the link is marked lost (NoteLinkEdge).
        const bool locked = WaitFor([&] { return !mount.MoveLockReason().empty(); }, 1000);
        Check(locked, "and moves lock", mount.MoveLockReason());
        const bool tried = WaitFor([&] { return port.reopenCalls.load() >= 2; }, 6000);
        Check(tried, "reopens are tried while it is away", std::to_string(port.reopenCalls.load()));
        Check(mount.LinkLost() && mount.PortReopens() == 0, "none opens it, and the link stays lost");
        Check(!mount.SlewFixed(0, 0, 5), "a jog is refused meanwhile");
    }

    printf("\n4. It comes back\n");
    {
        port.unplugged = false;   // plugged in again; the driver's handle is still stale
        const bool found = WaitFor([&] { return mount.PortReopens() >= 1; }, 5000);
        Check(found, "a reopen finds the adapter", std::to_string(mount.PortReopens()));
        Check(WaitFor([&] { return !mount.LinkLost(); }, 3000), "and the next position read restores the link");
        double ra = 0, dec = 0;
        Check(WaitFor([&] { return mount.GetRADec(ra, dec); }, 2000), "the position is reported again");
        Check(CountFrom(port.Writes(), fromLoss, IsMove) == 0, "no move or GoTo was written from loss to here");
        Check(!mount.MoveLockReason().empty() && !mount.SlewFixed(0, 0, 5),
              "moves stay locked: a reopen is not a person saying go");
        const int calls = port.reopenCalls.load();
        std::this_thread::sleep_for(std::chrono::milliseconds(2000));
        Check(port.reopenCalls.load() == calls, "with the link back, no more reopens");
        Check(mount.ClearMoveLock() && mount.MoveLockReason().empty(), "STOP lifts the lock");
        const size_t from = port.Count();
        Check(mount.SlewFixed(0, 0, 5), "a jog is accepted again");
        Check(WaitFor([&] { return CountFrom(port.Writes(), from, IsMove) >= 1; }, 2000), "and written");
        mount.StopSlew(0);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }

    printf("\n5. As before 219.2: reopens put off, the stale port stays lost\n");
    {
        mount.SetReopenTiming(3600000, 3600000);
        port.stale = true;
        Check(WaitFor([&] { return mount.LinkLost(); }, 5000), "lost again");
        const int calls = port.reopenCalls.load();
        std::this_thread::sleep_for(std::chrono::milliseconds(3000));
        Check(mount.LinkLost() && port.reopenCalls.load() == calls,
              "with no reopen the dead handle never answers: still lost 3 s later");
    }

    mount.Disconnect();
    beating = false;
    heart.join();
    printf("\n%s (%d failed)\n", g_fail ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED", g_fail);
    return g_fail ? 1 : 0;
}
