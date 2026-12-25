// ============================================================
//  A lost serial link to the mount (debt S5)
//
//  The NexStar driver learned the hand control was gone only when the
//  app disconnected it. A cable pulled mid-session left the driver
//  "connected", reporting the last position as current, and taking
//  GoTos and jogs it could not deliver -- and a jog already running
//  when the link died ran on. The watchdog's emergency stop, once the
//  app came back, let moves straight back in.
//
//  This runs the REAL driver (src/core/NexStarMount.cpp, its sender,
//  poll and watchdog threads) over a fake serial port that answers like
//  a hand control and can be told to go silent, or to hang a read.
//
//  1. The link watch and the move lock on their own
//  2. A live link: the driver moves as before
//  3. The link dies: lost, stopped, locked, no stale position
//  4. Locked: GoTo, jog, variable rate and guide pulse refused; stops go
//  5. The link comes back: still locked until STOP; then it moves
//  6. The watchdog latches the same lock
//  7. The crash path does not wait for ever on a held serial lock
//  8. Phase 157.0: a garbled position reply, read on its own
//  9. Phase 157.0: garbled replies through the driver: refused, never
//     cached as a position; three in a row lock moves like silence
// 10. Debt M1: a stop does not queue behind the poll. With every reply
//     slowed, the stop is written within about one reply of the request.
// 11. Triage item 5: the watchdog is not armed until the app's first
//     heartbeat, so a slow start does not stop the mount and lock moves
// 12. Phase 199.3: the alignment read at connect; a lost reply no longer
//     reads as "not aligned" and pushes the site onto an aligned mount
// 13. Phase 199.4: the app first, then Quick Align, the owner's real order
//     (their hand control takes its time and site from the app): not
//     aligned at connect, the clock pushed once; the app runs, beating,
//     while Quick Align is done; the poll reads ALIGNED when it finishes,
//     with no watchdog, no move lock, no second push onto the new
//     alignment, and a jog accepted after
// ============================================================

#include "core/NexStarMount.h"
#include "core/MountLink.h"
#include "core/NexStarReply.h"
#include "core/AlignmentFilter.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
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

// ── The fake hand control ─────────────────────────────────────
//
// Answers 'e' (position), 't' (tracking mode), 'J' (aligned), 'z'
// (alt-az), 'P' (motion), 'r' (GoTo), 'M' (cancel), 'T' (tracking set),
// 'L' (slewing?) and 'K' (echo). Dead: takes every write, answers
// nothing, and a read times out (20 ms here, 500 ms on the real port).
// hangMs: the next read blocks that long, holding whatever lock the
// driver holds around it.
class FakePort : public NexStarTestPort {
public:
    std::atomic<bool> dead{false};
    std::atomic<int>  hangMs{0};
    // Phase 157.0: 'e' and 'z' are answered with 18 bytes ending in '#'
    // that are not a position (a non-hex digit, then a missing comma,
    // in turn). Everything else is answered as normal.
    std::atomic<bool> garble{false};
    // Debt M1: the first byte of every reply comes this long after the
    // command, as a slow hand control's would, so each transaction holds
    // the driver's serial lock that long.
    std::atomic<int>  slowMs{0};
    std::atomic<bool> m_fresh{false};
    // Phase 199.3: what 'J' answers (1 aligned, 0 not), and how many of
    // the next 'J's get no answer at all, as a lost reply would.
    std::atomic<int>  jValue{1};
    std::atomic<int>  jSilent{0};

    bool Write(const void* data, DWORD len, DWORD* written) override {
        std::lock_guard<std::mutex> lk(m_mutex);
        const std::string cmd((const char*)data, (size_t)len);
        m_writes.push_back(cmd);
        m_fresh = true;
        m_writeMs.push_back(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
        *written = len;
        if (!dead.load()) Answer(cmd);
        return true;
    }
    bool Read(void* data, DWORD len, DWORD* got) override {
        const int hang = hangMs.exchange(0);
        if (hang > 0) std::this_thread::sleep_for(std::chrono::milliseconds(hang));
        DWORD n = 0;
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            while (n < len && !m_rx.empty()) { ((char*)data)[n++] = m_rx.front(); m_rx.pop_front(); }
        }
        if (n == 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));   // the timeout
        else if (m_fresh.exchange(false)) {
            if (const int sl = slowMs.load()) std::this_thread::sleep_for(std::chrono::milliseconds(sl));
        }
        *got = n;
        return true;
    }
    void PurgeRx() override { std::lock_guard<std::mutex> lk(m_mutex); m_rx.clear(); }

    std::vector<std::string> Writes() const { std::lock_guard<std::mutex> lk(m_mutex); return m_writes; }
    size_t Count() const { std::lock_guard<std::mutex> lk(m_mutex); return m_writes.size(); }
    // When the first write at or after index from matching f was made; -1 if none.
    long long FirstMs(size_t from, const std::function<bool(const std::string&)>& f) const {
        std::lock_guard<std::mutex> lk(m_mutex);
        for (size_t i = from; i < m_writes.size(); ++i) if (f(m_writes[i])) return m_writeMs[i];
        return -1;
    }

private:
    void Say(const char* s, size_t n) { for (size_t i = 0; i < n; ++i) m_rx.push_back(s[i]); }
    void Answer(const std::string& c) {
        if (garble.load() && (c[0] == 'e' || c[0] == 'z')) {
            if ((m_garbled++ & 1) == 0) Say("4000ZZ00,1000000G#", 18);
            else                        Say("40000000;10000000#", 18);
            return;
        }
        switch (c[0]) {
            case 'e': Say("40000000,10000000#", 18); break;   // RA 6 h, Dec 22.5 deg
            case 'z': Say("10000000,08000000#", 18); break;
            case 't': { const char r[2] = { 1, '#' }; Say(r, 2); break; }   // alt-az tracking
            case 'J': {
                if (jSilent.load() > 0) { jSilent--; break; }
                const char r[2] = { (char)jValue.load(), '#' }; Say(r, 2); break;
            }
            case 'L': Say("0#", 2); break;
            case 'K': Say("K#", 2); break;
            default:  Say("#", 1); break;   // P, r, M, T and the rest: a bare ack
        }
    }
    mutable std::mutex m_mutex;
    int m_garbled = 0;
    std::deque<char> m_rx;
    std::vector<std::string> m_writes;
    std::vector<long long> m_writeMs;
};

static bool IsMove(const std::string& w) {   // a 'P' with a non-zero rate
    if (w.size() != 8 || w[0] != 'P') return false;
    if (w[1] == 2) return w[4] != 0;
    if (w[1] == 3) return w[4] != 0 || w[5] != 0;
    return false;
}
static bool IsStop(const std::string& w, int axisByte) {
    return w.size() == 8 && w[0] == 'P' && w[1] == 2 && (unsigned char)w[2] == axisByte && w[4] == 0;
}
static int CountFrom(const std::vector<std::string>& w, size_t from, const std::function<bool(const std::string&)>& f) {
    int n = 0;
    for (size_t i = from; i < w.size(); ++i) if (f(w[i])) n++;
    return n;
}

int main() {
    printf("\n=== A lost serial link to the mount (debt S5) ===\n");

    // ── 1 ────────────────────────────────────────────────────
    printf("\n1. The link watch and the move lock on their own\n");
    {
        MountLinkWatch w;
        w.Reset(1000);
        using E = MountLinkWatch::Edge;
        Check(w.PollFailed(2000) == E::None && w.PollFailed(3000) == E::None, "two missed position reads are noise");
        Check(w.Good(3500) == E::None && w.Failures() == 0, "any good reply resets the count");
        w.PollFailed(4000); w.PollFailed(5000);
        Check(w.PollFailed(6000) == E::Lost && w.Lost(), "three in a row is a lost link", w.Why());
        Check(w.PollFailed(7000) == E::None, "said once, not on every miss after");
        Check(w.Good(8000) == E::Restored && !w.Lost(), "the first good reply after is said once as restored");
        Check(w.Good(9000) == E::None, "and not again");

        MountLinkWatch s;
        s.Reset(1000);
        Check(s.Tick(1000 + MountLinkWatch::kSilentMs) == E::None, "silent for exactly the limit is not lost yet");
        Check(s.Tick(1001 + MountLinkWatch::kSilentMs) == E::Lost, "silent past it is lost, with no poll failures at all", s.Why());
        MountLinkWatch z;
        Check(z.Tick(999999) == E::None, "a watch never reset (never connected) is never lost");

        MoveLock m;
        Check(!m.Locked() && m.Why().empty(), "unlocked to begin with");
        Check(m.Latch("the cause") && m.Locked(), "the first latch locks");
        Check(!m.Latch("a consequence") && m.Why() == "the cause", "a second latch keeps the first reason", m.Why());
        Check(m.Clear() && !m.Locked() && m.Why().empty(), "cleared");
        Check(!m.Clear(), "clearing an open lock says it was not locked");
    }

    FakePort port;
    NexStarMount mount;
    std::atomic<bool> beating{true};
    std::thread heart([&] { while (beating) { mount.Heartbeat(); std::this_thread::sleep_for(std::chrono::milliseconds(100)); } });

    // ── 2 ────────────────────────────────────────────────────
    printf("\n2. A live link: the driver moves as before\n");
    {
        Check(mount.ConnectForTest(&port, 2, 8000), "the driver runs over the fake port");
        double ra = 0, dec = 0;
        const bool got = WaitFor([&] { return mount.GetRADec(ra, dec); }, 3000);
        Check(got && ra > 5.9 && ra < 6.1, "the poll reports the hand control's position", std::to_string(ra) + " h");
        Check(mount.MoveLockReason().empty() && !mount.LinkLost(), "no lock, link up");
        size_t from = port.Count();
        Check(mount.SlewFixed(0, 0, 5), "a jog is accepted");
        Check(WaitFor([&] { return CountFrom(port.Writes(), from, IsMove) >= 1; }, 2000), "and written to the port");
        mount.StopSlew(0);
        Check(WaitFor([&] { return CountFrom(port.Writes(), from, [](const std::string& w) { return IsStop(w, 16); }) >= 1; }, 2000),
              "its stop is written");
        Check(mount.GoToRADec(6.0, 20.0), "a GoTo is accepted");
    }

    // ── 3 ────────────────────────────────────────────────────
    printf("\n3. The link dies: lost, stopped, locked, no stale position\n");
    size_t deathAt = 0;
    {
        Check(mount.SlewFixed(1, 1, 7), "a jog is running on axis 1 when the cable goes");
        WaitFor([&] { return CountFrom(port.Writes(), 0, IsMove) >= 2; }, 2000);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));   // its ack back
        deathAt = port.Count();
        const long long t0 = NowMs();
        port.dead = true;
        const bool locked = WaitFor([&] { return !mount.MoveLockReason().empty(); }, 5000);
        const long long took = NowMs() - t0;
        Check(locked, "moves lock within a few polls", std::to_string(took) + " ms: " + mount.MoveLockReason());
        Check(mount.LinkLost(), "the driver says the link is lost");
        Check(mount.MoveLockReason().find("stopped answering") != std::string::npos, "the reason says the mount stopped answering");
        double ra = 0, dec = 0;
        Check(!mount.GetRADec(ra, dec), "the cached position is no longer reported as current");
        Check(mount.IsConnected(), "still connected: the app decides about reconnecting, the driver does not");

        // The emergency stop for the running jog: both stops and the
        // cancel, back to back. They used to take the serial lock three
        // times, and a poll could land between them.
        WaitFor([&] { return CountFrom(port.Writes(), deathAt, [](const std::string& w) { return w == "M"; }) >= 1; }, 2000);
        const auto w = port.Writes();
        bool together = false;
        for (size_t i = deathAt; i + 2 < w.size(); ++i)
            if (IsStop(w[i], 16) && IsStop(w[i + 1], 17) && w[i + 2] == "M") together = true;
        Check(together, "the running jog was emergency-stopped: both axes and cancel, nothing between");
    }

    // ── 4 ────────────────────────────────────────────────────
    printf("\n4. Locked: every move refused, stops still go\n");
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        const size_t from = port.Count();
        Check(!mount.GoToRADec(7.0, 10.0), "GoTo refused");
        Check(!mount.SlewFixed(0, 0, 5), "fixed-rate jog refused");
        Check(!mount.SlewVariable(0, 1, 120.0), "variable-rate move refused");
        Check(!mount.PulseGuide(GuideDirection::East, 200), "guide pulse refused");
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
        const auto w = port.Writes();
        Check(CountFrom(w, from, IsMove) == 0, "no move reached the port");
        Check(CountFrom(w, from, [](const std::string& s) { return !s.empty() && s[0] == 'r'; }) == 0, "no GoTo reached the port");
        const size_t before = port.Count();
        mount.StopAll();
        Check(WaitFor([&] { return CountFrom(port.Writes(), before, [](const std::string& s) { return s == "M"; }) >= 1; }, 2000),
              "a stop is never refused (cancel GoTo written)");
        Check(!mount.ClearMoveLock() && !mount.MoveLockReason().empty(), "STOP cannot lift it while the mount is silent");
    }

    // ── 5 ────────────────────────────────────────────────────
    printf("\n5. The link comes back: locked until STOP, then it moves\n");
    {
        port.dead = false;
        Check(WaitFor([&] { return !mount.LinkLost(); }, 5000), "the next good poll says the link is back");
        double ra = 0, dec = 0;
        Check(WaitFor([&] { return mount.GetRADec(ra, dec); }, 2000), "the position is reported again");
        Check(!mount.MoveLockReason().empty(), "but moves stay locked: the link coming back is not a person saying go");
        Check(!mount.SlewFixed(0, 0, 5), "a jog is still refused");
        Check(mount.ClearMoveLock() && mount.MoveLockReason().empty(), "STOP lifts it now");
        const size_t from = port.Count();
        Check(mount.SlewFixed(0, 0, 5), "a jog is accepted again");
        Check(WaitFor([&] { return CountFrom(port.Writes(), from, IsMove) >= 1; }, 2000), "and written");
        mount.StopSlew(0);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }

    // ── 6 ────────────────────────────────────────────────────
    printf("\n6. The watchdog latches the same lock\n");
    {
        FakePort p2;
        NexStarMount m2;
        Check(m2.ConnectForTest(&p2, 2, 300), "a second driver with a 300 ms watchdog");
        m2.Heartbeat();
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        Check(m2.MoveLockReason().empty(), "heartbeat fresh: no lock");
        // No heartbeat: the app has "frozen".
        Check(WaitFor([&] { return m2.WatchdogFired(); }, 3000), "the watchdog fires when the heartbeat stops");
        Check(m2.MoveLockReason().find("watchdog") != std::string::npos, "and moves lock, saying why", m2.MoveLockReason());
        Check(!m2.ClearMoveLock(), "STOP cannot lift it while the app is still frozen");
        std::atomic<bool> b2{true};
        std::thread h2([&] { while (b2) { m2.Heartbeat(); std::this_thread::sleep_for(std::chrono::milliseconds(50)); } });
        Check(WaitFor([&] { return !m2.WatchdogFired(); }, 3000), "the heartbeat comes back and the watchdog resets");
        Check(!m2.MoveLockReason().empty() && !m2.SlewFixed(0, 0, 5),
              "moves stay locked: they used to come straight back with the heartbeat");
        Check(m2.ClearMoveLock() && m2.SlewFixed(0, 0, 5), "STOP lifts it, and a jog is accepted");
        m2.StopSlew(0);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        m2.Disconnect();
        b2 = false; h2.join();
    }

    // ── 7 ────────────────────────────────────────────────────
    printf("\n7. The crash path does not wait for ever on a held serial lock\n");
    {
        // A read that hangs for 4 s while holding the serial lock: a
        // command from another thread, stuck inside the port.
        port.hangMs = 4000;
        std::thread stuck([&] { double a = 0, z = 0; mount.GetAltAz(a, z); });
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        const size_t from = port.Count();
        const long long t0 = NowMs();
        mount.EmergencyStopFromCrash();
        const long long took = NowMs() - t0;
        Check(took < 2000, "the crash-path stop returns without the lock", std::to_string(took) + " ms");
        const auto w = port.Writes();
        bool together = false;
        for (size_t i = from; i + 2 < w.size(); ++i)
            if (IsStop(w[i], 16) && IsStop(w[i + 1], 17) && w[i + 2] == "M") together = true;
        Check(together, "and the stops were written anyway");
        stuck.join();
    }

    mount.Disconnect();
    beating = false; heart.join();

    // ── 8 ────────────────────────────────────────────────────
    printf("\n8. Phase 157.0: a garbled position reply, read on its own\n");
    {
        double a = -1, b = -1;
        Check(ParseNexStarPositionPair("40000000,10000000#", 18, a, b) && a == 0.25 && b == 0.0625,
              "a good reply: 6 h and 22.5 deg as fractions of a turn");
        Check(ParseNexStarPositionPair("4000abcd,FFFFFFFF#", 18, a, b), "lower-case hex is hex");
        a = 7; b = 7;
        Check(!ParseNexStarPositionPair("4000ZZ00,10000000#", 18, a, b) && a == 7 && b == 7,
              "a non-hex digit is refused, outputs untouched (sscanf read this as 0x4000)");
        Check(!ParseNexStarPositionPair("ZZZZZZZZ,ZZZZZZZZ#", 18, a, b), "all junk is refused (it used to read as RA 0, Dec 0)");
        Check(!ParseNexStarPositionPair("40000000;10000000#", 18, a, b), "a missing comma is refused");
        Check(!ParseNexStarPositionPair("40000000,10000000X", 18, a, b), "no '#' is refused");
        Check(!ParseNexStarPositionPair("4000000,10000000#", 17, a, b), "one digit short is refused");
        Check(!ParseNexStarPositionPair("40000000,100000000#", 19, a, b), "one digit long is refused");
        Check(!ParseNexStarPositionPair(nullptr, 18, a, b), "no reply is refused");
    }

    // ── 9 ────────────────────────────────────────────────────
    printf("\n9. Phase 157.0: garbled replies through the driver\n");
    {
        FakePort p3;
        NexStarMount m3;
        std::atomic<bool> b3{true};
        std::thread h3([&] { while (b3) { m3.Heartbeat(); std::this_thread::sleep_for(std::chrono::milliseconds(100)); } });
        Check(m3.ConnectForTest(&p3, 2, 8000), "a third driver over its own fake port");
        double ra = 0, dec = 0;
        const bool first = WaitFor([&] { return m3.GetRADec(ra, dec); }, 3000);
        Check(first && ra > 5.9 && ra < 6.1, "the good position first", std::to_string(ra) + " h");

        p3.garble = true;
        double alt = 0, az = 0;
        Check(!m3.GetAltAz(alt, az), "a garbled alt-az reply is refused, not read as a position");
        // Two polls' worth of garbage: noise, not a lost link, and the
        // cached position is still the last good one, never the garbage.
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
        bool sane = !m3.GetRADec(ra, dec) || (ra > 5.9 && ra < 6.1 && dec > 22.0 && dec < 23.0);
        Check(sane, "no garbled reply became the position", std::to_string(ra) + " h, " + std::to_string(dec) + " deg");
        const bool locked = WaitFor([&] { return !m3.MoveLockReason().empty(); }, 5000);
        Check(locked && m3.LinkLost(), "garbage in a row is treated as silence: link lost, moves locked", m3.MoveLockReason());
        sane = !m3.GetRADec(ra, dec);
        Check(sane, "and no position is reported while it lasts");
        const size_t from = p3.Count();
        Check(!m3.GoToRADec(7.0, 10.0) && !m3.SlewFixed(0, 0, 5), "GoTo and jog refused: no move starts from a bad read");
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        Check(CountFrom(p3.Writes(), from, IsMove) == 0, "no move reached the port");

        p3.garble = false;
        Check(WaitFor([&] { return !m3.LinkLost(); }, 5000), "good replies again: the link is back");
        Check(WaitFor([&] { return m3.GetRADec(ra, dec); }, 2000) && ra > 5.9 && ra < 6.1, "the real position is reported again");
        Check(!m3.MoveLockReason().empty(), "moves stay locked until a person presses STOP, as for silence");
        Check(m3.ClearMoveLock() && m3.MoveLockReason().empty(), "STOP lifts it");
        m3.Disconnect();
        b3 = false; h3.join();
    }

    // ── 10 ───────────────────────────────────────────────────
    printf("\n10. Debt M1: a stop does not wait behind the poll\n");
    {
        FakePort p4;
        NexStarMount m4;
        std::atomic<bool> b4{true};
        std::thread h4([&] { while (b4) { m4.Heartbeat(); std::this_thread::sleep_for(std::chrono::milliseconds(100)); } });
        Check(m4.ConnectForTest(&p4, 1, 8000), "a fourth driver, polling as fast as it can");
        double ra = 0, dec = 0;
        WaitFor([&] { return m4.GetRADec(ra, dec); }, 3000);
        p4.slowMs = 150;                    // each reply takes 150 ms
        long long worst = 0, total = 0;
        int n = 0, lost = 0;
        auto isStop0 = [](const std::string& w) { return IsStop(w, 16); };
        for (int i = 0; i < 15; ++i) {
            // A jog that has reached the mount, then a stop at a varied
            // point in the poll's cycle.
            size_t from = p4.Count();
            m4.SlewFixed(0, 0, 5);
            if (!WaitFor([&] { return CountFrom(p4.Writes(), from, IsMove) >= 1; }, 3000)) { lost++; continue; }
            std::this_thread::sleep_for(std::chrono::milliseconds(170 + 23 * (i % 7)));
            from = p4.Count();
            const long long t0 = NowMs();
            m4.StopSlew(0);
            if (!WaitFor([&] { return p4.FirstMs(from, isStop0) >= 0; }, 3000)) { lost++; continue; }
            const long long dt = p4.FirstMs(from, isStop0) - t0;
            worst = std::max(worst, dt); total += dt; n++;
            std::this_thread::sleep_for(std::chrono::milliseconds(400));   // its ack and tracking re-assert
        }
        p4.slowMs = 0;
        char d[96];
        std::snprintf(d, sizeof d, "worst %lld ms, mean %lld ms over %d", worst, n ? total / n : 0, n);
        Check(lost == 0, "every stop was written");
        // One reply already on the wire (150 ms) is the most a stop should
        // wait, so the mean is about half that. Before the fix the stop
        // lost the lock to the poll's next command again: mean about
        // 350 ms, worst over 400, on the same bench.
        Check(n > 0 && total / n < 200, "a stop waits for at most the reply already on the wire", d);
        Check(worst < 450, "and none waits more than about three replies", d);
        b4 = false; h4.join();
        m4.Disconnect();
    }

    // ── 11 ───────────────────────────────────────────────────
    printf("\n11. Triage item 5: the watchdog waits for the app's first heartbeat\n");
    {
        // The night of 2026-12-05/06: the window's loop first beat 14 s
        // after the mount connected, and the watchdog fired at 8.2 s on a
        // healthy start. Here the watchdog is 300 ms and the "startup"
        // lasts four times that with no heartbeat at all.
        FakePort p5;
        NexStarMount m5;
        Check(m5.ConnectForTest(&p5, 2, 300), "a fifth driver with a 300 ms watchdog, nothing beating");
        Check(!m5.WatchdogArmed(), "not armed at connect");
        std::this_thread::sleep_for(std::chrono::milliseconds(1200));
        Check(!m5.WatchdogFired(), "a start four times the timeout does not fire it");
        Check(m5.MoveLockReason().empty(), "and moves are not locked", m5.MoveLockReason());
        const size_t from = p5.Count();
        m5.Heartbeat();   // the window's first frame
        Check(m5.WatchdogArmed(), "the first heartbeat arms it");
        Check(m5.SlewFixed(0, 0, 5), "a jog is accepted at the first frame");
        Check(WaitFor([&] { return CountFrom(p5.Writes(), from, IsMove) >= 1; }, 2000), "and written");
        // Then the app "freezes": the watchdog still does its job.
        Check(WaitFor([&] { return m5.WatchdogFired(); }, 3000), "armed, it fires once the heartbeat stops");
        Check(m5.MoveLockReason().find("watchdog") != std::string::npos, "and locks moves, as before", m5.MoveLockReason());
        Check(CountFrom(p5.Writes(), from, [](const std::string& w) { return IsStop(w, 16); }) >= 1, "and stops the mount");
        m5.Disconnect();
        // A reconnect starts unarmed again, whatever beat before it.
        m5.Heartbeat();
        Check(m5.ConnectForTest(&p5, 2, 300) && !m5.WatchdogArmed(), "a reconnect starts unarmed again");
        std::this_thread::sleep_for(std::chrono::milliseconds(800));
        Check(!m5.WatchdogFired() && m5.MoveLockReason().empty(), "and a slow reconnect does not fire it");
        m5.Disconnect();
    }

    // ── 12 ───────────────────────────────────────────────────
    printf("\n12. Phase 199.3: the alignment read at connect\n");
    {
        using CA = ConnectAlignment;
        Check(DecideConnectAlignment(1, 0) == CA::Aligned, "one well-formed 'aligned' is believed");
        Check(DecideConnectAlignment(1, 3) == CA::Aligned, "'aligned' wins over 'not aligned' (a gain is believed at once)");
        Check(DecideConnectAlignment(0, 1) == CA::Unknown, "one 'not aligned' alone is not enough");
        Check(DecideConnectAlignment(0, 2) == CA::NotAligned, "two 'not aligned' and no 'aligned' is not aligned");
        Check(DecideConnectAlignment(0, 0) == CA::Unknown, "no answer is unknown, not 'not aligned'");
        Check(ConnectAlignmentSettled(1, 0) && ConnectAlignmentSettled(0, 2) && !ConnectAlignmentSettled(0, 1),
              "asking stops once it is settled either way");

        auto isSite  = [](const std::string& w) { return !w.empty() && w[0] == 'W'; };
        auto isClock = [](const std::string& w) { return !w.empty() && w[0] == 'H'; };
        auto isJ     = [](const std::string& w) { return w == "J"; };
        struct Case { const char* what; int value; int silent; bool aligned; bool site; };
        const Case cases[] = {
            {"aligned, answered at once: aligned, site untouched",               1, 0, true,  false},
            {"aligned, first reply lost: aligned, site untouched (it was pushed)", 1, 1, true,  false},
            {"aligned, three replies lost: still read on the fourth try",          1, 3, true,  false},
            {"no answer at all: unknown, nothing written to the hand control",     1, 4, false, false},
            {"not aligned, answered twice: site and clock pushed, as before",      0, 0, false, true},
            {"one 'not aligned' then silence: unknown, site untouched",            0, 0, false, false},
        };
        for (int i = 0; i < 6; ++i) {
            const Case& c = cases[i];
            FakePort p6;
            p6.jValue = c.value;
            p6.jSilent = c.silent;
            if (i == 5) p6.jSilent = 0;
            NexStarMount m6;
            std::atomic<bool> b6{true};
            std::thread h6([&] { while (b6) { m6.Heartbeat(); std::this_thread::sleep_for(std::chrono::milliseconds(50)); } });
            if (i == 5) {
                // One well-formed "not aligned", then three lost replies.
                // Driven by hand: the fake answers 'J' before the driver
                // reads, so the silence is armed after the first answer.
                std::thread arm([&] {
                    WaitFor([&] { return CountFrom(p6.Writes(), 0, isJ) >= 1; }, 2000);
                    p6.jSilent = 3;
                });
                // Poll slowly, so only the connect's own reads are counted.
                m6.ConnectForTest(&p6, 50, 8000, true);
                arm.join();
            } else {
                m6.ConnectForTest(&p6, 50, 8000, true);
            }
            const auto w = p6.Writes();
            const bool site = CountFrom(w, 0, isSite) > 0;
            const bool clock = CountFrom(w, 0, isClock) > 0;
            char d[96];
            std::snprintf(d, sizeof d, "J x%d, W x%d, H x%d", CountFrom(w, 0, isJ), CountFrom(w, 0, isSite), CountFrom(w, 0, isClock));
            // "Pushed" is seen by the clock ('H'): the site ('W') goes only
            // when rig.ini or the mount knows one, which this bench does
            // not. When nothing may be pushed, neither goes.
            Check(m6.IsAligned() == c.aligned && (c.site ? clock : !site), c.what, d);
            if (!c.aligned && !c.site) {
                Check(!clock, "  and the clock is left alone too", d);
                Check(!m6.HandControlWarning().empty(), "  and the app says why", m6.HandControlWarning());
            }
            b6 = false; h6.join();
            m6.Disconnect();
        }

        // Unknown at connect, then the poll answers: the app learns it.
        FakePort p7;
        p7.jSilent = 4;
        NexStarMount m7;
        std::atomic<bool> b7{true};
        std::thread h7([&] { while (b7) { m7.Heartbeat(); std::this_thread::sleep_for(std::chrono::milliseconds(50)); } });
        m7.ConnectForTest(&p7, 2, 8000, true);
        Check(!m7.IsAligned(), "unknown at connect reads as not aligned to the app");
        Check(WaitFor([&] { return m7.IsAligned(); }, 3000), "the poll's first answer then reads it as aligned");
        Check(CountFrom(p7.Writes(), 0, isSite) == 0, "and the site was never pushed");
        b7 = false; h7.join();
        m7.Disconnect();
    }

    // ── 13 ───────────────────────────────────────────────────
    printf("\n13. Phase 199.4: the app first, then Quick Align\n");
    {
        auto isSite  = [](const std::string& w) { return !w.empty() && w[0] == 'W'; };
        auto isClock = [](const std::string& w) { return !w.empty() && w[0] == 'H'; };
        FakePort p8;
        p8.jValue = 0;   // the hand control waiting for Quick Align
        NexStarMount m8;
        std::atomic<bool> b8{true};
        // The app running: its window beats every 50 ms, as the loop does,
        // through the whole of Quick Align. A 400 ms watchdog, armed.
        std::thread h8([&] { while (b8) { m8.Heartbeat(); std::this_thread::sleep_for(std::chrono::milliseconds(50)); } });
        Check(m8.ConnectForTest(&p8, 2, 400, true), "the app starts first, the hand control not aligned");
        Check(!m8.IsAligned(), "not aligned at connect");
        const int clocks = CountFrom(p8.Writes(), 0, isClock), sites = CountFrom(p8.Writes(), 0, isSite);
        Check(clocks >= 1, "the clock is pushed at connect: the hand control takes it from the app",
              "H x" + std::to_string(clocks));
        // Quick Align on the hand control: some seconds of "not aligned"
        // answers while it is walked through, the app beating throughout.
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        Check(m8.WatchdogArmed() && !m8.WatchdogFired(), "armed and quiet while Quick Align is done");
        Check(m8.MoveLockReason().empty(), "no move lock while it waits", m8.MoveLockReason());
        Check(!m8.IsAligned(), "still not aligned while the hand control is in Quick Align");
        const size_t doneAt = p8.Count();
        p8.jValue = 1;   // Quick Align finishes
        Check(WaitFor([&] { return m8.IsAligned(); }, 3000), "the poll reads ALIGNED once Quick Align finishes");
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        Check(CountFrom(p8.Writes(), doneAt, isClock) == 0 && CountFrom(p8.Writes(), doneAt, isSite) == 0,
              "nothing pushed onto the new alignment");
        Check(CountFrom(p8.Writes(), 0, isSite) == sites, "the site was not pushed again either");
        Check(!m8.WatchdogFired() && m8.MoveLockReason().empty(), "no watchdog, no lock, at any point", m8.MoveLockReason());
        const size_t from = p8.Count();
        Check(m8.SlewFixed(0, 0, 5), "a jog is accepted at once");
        Check(WaitFor([&] { return CountFrom(p8.Writes(), from, IsMove) >= 1; }, 2000), "and written");
        m8.StopSlew(0);
        b8 = false; h8.join();
        m8.Disconnect();
    }

    printf("\n%s (%d failure%s)\n", g_fail ? "FAILED" : "all passed", g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}
