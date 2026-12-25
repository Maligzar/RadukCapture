// ============================================================
// NexStarMount.cpp — Celestron NexStar serial mount controller
// Section 3.6 of Architecture Doc
// ============================================================

#include "NexStarMount.h"
#include "Precession.h"   // phase 176.1
#include "HandControlCheck.h"   // phase 176.3
#include "SkyMath.h"
#include "CoreLog.h"
#include "RigConfig.h"
#include "TelemetryRecords.h"   // phase 196.1: mount commands
#include "NexStarReply.h"       // phase 157.0: garbled replies refused
#include <chrono>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <thread>
#include <chrono>

namespace raduk::core {

// ── Connection ─────────────────────────────────────────────────

bool NexStarMount::Connect(const std::string& comPort, int baudRate) {
    if (m_connected) {
        CoreLog("[NexStarMount] Already connected\n");
        return false;
    }

    std::string portPath = "\\\\.\\" + comPort;
    m_serial = CreateFileA(
        portPath.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0, nullptr, OPEN_EXISTING, 0, nullptr);

    if (m_serial == INVALID_HANDLE_VALUE) {
        CoreLog("[NexStarMount] Failed to open %s: %lu\n", comPort.c_str(), GetLastError());
        return false;
    }

    // Configure serial: 9600 8N1
    // Debt M1: each step is checked. A port that would not take 9600 8N1
    // or the timeouts used to carry on as if it had, and every command
    // then failed or hung with nothing in the log to say why.
    auto failSetup = [&](const char* step) {
        CoreLog("[NexStarMount] %s failed on %s: %lu - not connecting\n",
                step, comPort.c_str(), (unsigned long)GetLastError());
        CloseHandle(m_serial);
        m_serial = INVALID_HANDLE_VALUE;
        return false;
    };
    DCB dcb = {};
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(m_serial, &dcb)) return failSetup("GetCommState");
    dcb.BaudRate = baudRate;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    if (!SetCommState(m_serial, &dcb)) return failSetup("SetCommState (9600 8N1)");

    // Timeouts — tuned for NexStar HC at 9600 baud
    // At 9600 baud, one byte takes ~1ms. We allow 50ms per byte (generous)
    // and 500ms total per command. This means a dead/wrong port returns in
    // <500ms instead of blocking for ReadTotalTimeoutConstant × bytes.
    COMMTIMEOUTS timeouts = {};
    timeouts.ReadIntervalTimeout         = 50;   // max ms between consecutive bytes
    timeouts.ReadTotalTimeoutMultiplier  = 5;    // ms per byte
    timeouts.ReadTotalTimeoutConstant    = 500;  // ms base overhead per read call
    timeouts.WriteTotalTimeoutConstant   = 500;
    if (!SetCommTimeouts(m_serial, &timeouts)) return failSetup("SetCommTimeouts");

    m_comPort = comPort;
    m_connected = true;
    // Debt S5: a fresh link, and no move lock carried over from the last one.
    m_link.Reset(SteadyMs());
    m_moveLock.Clear();
    m_refusalLogged.store(false);

    // Verify connection
    int major = 0, minor = 0;
    if (GetVersion(major, minor)) {
        CoreLog("[NexStarMount] Connected on %s — HC version %d.%d\n",
               comPort.c_str(), major, minor);
    } else {
        char resp[4] = {}; int len = 0;
        if (SendCommand("K", 1, resp, 2, len) && resp[0] == 'K') {
            CoreLog("[NexStarMount] Connected on %s — echo OK (no version)\n",
                   comPort.c_str());
        } else {
            CoreLog("[NexStarMount] Connected on %s — WARNING: no response to echo\n"
                   "  Mount may be off or HC not ready. Commands will be attempted.\n",
                   comPort.c_str());
        }
    }

    ReadAlignmentAtConnect();

    StartThreads();
    return true;
}

void NexStarMount::StartThreads() {
    // Motion command sender (see the header): before anything can jog.
    for (auto& a : m_axisCmd) a = AxisCmd{};
    m_cmdRunning.store(true);
    m_cmdThread = std::thread(&NexStarMount::CommandLoop, this);

    // Start background poll thread — keeps position cache fresh
    // without ever blocking the main/UI thread on serial I/O
    m_pollRunning.store(true);
    m_pollThread = std::thread(&NexStarMount::PollLoop, this);

    // Start heartbeat watchdog thread.
    // Not armed until the app's first heartbeat (2026-12-24, triage item
    // 5 of the night of 2026-12-05/06). It used to be seeded here, at
    // connect, but the heartbeat comes from the window's frame loop, and
    // the rest of startup (profiles, layout across five monitors, the
    // first rig.ini save) took 14 s that night before the loop ran: the
    // watchdog fired 8.2 s after connect on a healthy start and stopped
    // a mount that was not moving. Since debt S5 that fire also latches
    // the move lock, so the false stop would lock moves until STOP. The
    // ASCOM path's HeartbeatWatchdog has always waited for the first
    // beat; this one now does the same. Nothing moves the mount before
    // the frame loop runs, so nothing is unwatched that could run away.
    m_lastHeartbeat.store(0);
    m_watchdogArmedLogged.store(false);
    m_watchdogFired.store(false);
    m_watchdogPaused.store(false);
    m_watchdogRunning.store(true);
    m_watchdogThread = std::thread(&NexStarMount::WatchdogLoop, this);
}

// Phase 199.3: what the hand control says about its alignment when the
// app connects, and the site and clock pushed only when it is surely not
// aligned (core/AlignmentFilter.h, DecideConnectAlignment). Before the
// threads start, so nothing else is on the serial line.
void NexStarMount::ReadAlignmentAtConnect() {
    m_hcWarning.clear();
    // Phase 62: push site and clock before anything asks the mount to
    // track. An alt-az mount derives its altitude/azimuth rates from
    // latitude and local time, so without these SetTrackingMode is
    // asking it to solve an underdetermined problem and it declines.
    // Phase 64: only when the mount has no alignment to lose. Setting
    // time or location on an aligned Celestron can invalidate its
    // model, and the app reconnects far more often than the mount is
    // re-aligned -- pushing unconditionally cost a hard-won alignment
    // across an app restart on 2026-10-08.
    // Phase 199.3: asked up to kConnectReads times; "not aligned" only
    // from two well-formed answers, and no answer is not "not aligned".
    int yes = 0, no = 0, tries = 0;
    for (; tries < kConnectReads && !ConnectAlignmentSettled(yes, no); ++tries) {
        if (tries > 0) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        bool answered = false;
        const bool aligned = QueryAligned(&answered);
        if (answered) (aligned ? yes : no)++;
    }
    const ConnectAlignment verdict = DecideConnectAlignment(yes, no);
    m_alignedCache.store(verdict == ConnectAlignment::Aligned);
    if (verdict == ConnectAlignment::Unknown) m_alignFilter.ResetUnknown();
    else m_alignFilter.Reset(verdict == ConnectAlignment::Aligned);   // phase 199.2
    if (verdict == ConnectAlignment::Unknown) {
        CoreLog("[NexStarMount] Alignment NOT READ at connect (%d tries: %d well-formed, none settled it) - "
                "site and clock left untouched; the poll reads it next\n", tries, yes + no);
        m_hcWarning = "The hand control did not say whether it is aligned when the app connected, so its "
                      "site and clock were left alone. If it is not aligned, run Quick Align on the hand control.";
    } else if (verdict == ConnectAlignment::Aligned) {
        CoreLog("[NexStarMount] Mount reports ALIGNED - leaving its site and "
               "clock untouched\n");
        CheckHandControl();   // phase 176.3: read them and compare
        // 2026-11-28 (the owner): the PC's clock is always the better one;
        // the hand control's was keyed in by hand. So it is set on every
        // connect, aligned or not. The SITE is still left alone on an
        // aligned mount (phase 64). Whether a time push upsets an aligned
        // NexStar's model is checked, not assumed: alignment is read back.
        if (GetPrivateProfileIntA("Rig", "PushClockToAlignedMount", 1,
                                  RigConfig::PublicIniPath().c_str()) != 0) {
            const bool ok = PushClock();
            bool answered = false;
            const bool still = QueryAligned(&answered);
            if (answered) { m_alignedCache.store(still); m_alignFilter.Reset(still); }
            CoreLog("[NexStarMount] Clock set from the PC on an aligned mount: %s; alignment %s\n",
                    ok ? "accepted" : "REFUSED",
                    !answered ? "not read back" : still ? "kept" : "LOST - re-align");
            if (answered && !still)
                m_hcWarning = "Setting the hand control's clock cost its alignment. Re-align, then "
                              "set PushClockToAlignedMount=0 in rig.ini if this happens again.";
            if (ok && (!answered || still)) CheckHandControl();   // the warning now reflects the site only
        }
    } else {
        CoreLog("[NexStarMount] Mount reports NOT aligned (%d answers) - pushing site and "
               "clock\n", no);
        PushSiteAndTime();
    }
}

bool NexStarMount::ConnectForTest(NexStarTestPort* port, int pollTicks, int watchdogMs,
                                  bool alignmentHandshake) {
    if (m_connected || !port) return false;
    m_testPort   = port;
    m_pollTicks  = pollTicks > 0 ? pollTicks : 1;
    m_watchdogMs = watchdogMs > 0 ? watchdogMs : WATCHDOG_TIMEOUT_MS;
    m_comPort    = "TEST";
    m_connected  = true;
    m_link.Reset(SteadyMs());
    m_moveLock.Clear();
    m_refusalLogged.store(false);
    if (alignmentHandshake) ReadAlignmentAtConnect();
    StartThreads();
    return true;
}

// ── Stops first at the serial lock (debt M1) ──────────────────

namespace { thread_local int t_stopDepth = 0; }   // this thread is sending a stop

NexStarMount::StopPriority::StopPriority(NexStarMount& m) : m_m(m), m_outer(t_stopDepth == 0) {
    if (m_outer) m_m.m_stopsWaiting.fetch_add(1);
    ++t_stopDepth;
}
NexStarMount::StopPriority::~StopPriority() {
    --t_stopDepth;
    if (m_outer) m_m.m_stopsWaiting.fetch_sub(1);
}

// Everything but a stop calls this before it asks for m_serialMutex.
void NexStarMount::YieldToStops() {
    if (t_stopDepth > 0 || m_stopsWaiting.load() == 0) return;
    const long long until = SteadyMs() + kYieldMaxMs;
    while (m_stopsWaiting.load() > 0 && SteadyMs() < until)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

// ── The serial seam (debt S5) ──────────────────────────────────

bool NexStarMount::PortWrite(const void* data, DWORD len, DWORD* written) {
    if (m_testPort) return m_testPort->Write(data, len, written);
    return WriteFile(m_serial, data, len, written, nullptr) != FALSE;
}
bool NexStarMount::PortRead(void* data, DWORD len, DWORD* got) {
    if (m_testPort) return m_testPort->Read(data, len, got);
    return ReadFile(m_serial, data, len, got, nullptr) != FALSE;
}
void NexStarMount::PortPurge() {
    if (m_testPort) { m_testPort->PurgeRx(); return; }
    PurgeComm(m_serial, PURGE_RXCLEAR);
}

void NexStarMount::Disconnect() {
    if (!m_connected) return;

    // Leave the mount stopped -- but STILL TRACKING. This used to be an
    // emergency stop, whose rate-0 stops switch tracking off on both axes:
    // every close of the app (and there were many on 2026-11-07) left the
    // scope standing still while the sky moved, and the planet was gone
    // when it reopened. An axis this app is moving is stopped through the
    // sender, which turns tracking back on; the emergency stop is only for
    // a stop that cannot be confirmed.
    {
        bool anyMoving = false;
        {
            std::lock_guard<std::mutex> lk(m_cmdMutex);
            for (const auto& a : m_axisCmd)
                if (a.moving || a.want != a.sent) anyMoving = true;
        }
        if (anyMoving && m_cmdRunning.load()) {
            const char s0[8] = { 'P', 2, 16, 36, 0, 0, 0, 0 };
            const char s1[8] = { 'P', 2, 17, 36, 0, 0, 0, 0 };
            const uint64_t q0 = QueueMotion(0, s0, true);
            const uint64_t q1 = QueueMotion(1, s1, true);
            const bool ok = WaitMotionSent(0, q0, 1500) && WaitMotionSent(1, q1, 1500);
            CoreLog("[NexStarMount] Disconnect: motion stopped %s\n",
                    ok ? "(tracking kept)" : "NOT confirmed - emergency stop");
            if (!ok) EmergencyStop();
        } else {
            CoreLog("[NexStarMount] Disconnect: nothing moving, tracking left as it is\n");
        }
    }

    // Stop watchdog first (it uses serial via EmergencyStop)
    m_watchdogRunning.store(false);
    if (m_watchdogThread.joinable()) m_watchdogThread.join();

    // Stop poll thread
    m_pollRunning.store(false);
    if (m_pollThread.joinable()) m_pollThread.join();

    // Stop the motion sender. EmergencyStop above dropped anything
    // still queued, so nothing can start a motor after it.
    m_cmdRunning.store(false);
    m_cmdCv.notify_all();
    m_sentCv.notify_all();
    if (m_cmdThread.joinable()) m_cmdThread.join();

    // Close the handle under the serial mutex — a UI/correction thread
    // already inside SendCommand could otherwise race ReadFile against
    // CloseHandle (review T18).
    m_connected = false;
    {
        std::lock_guard<std::mutex> lk(m_serialMutex);
        if (m_serial != INVALID_HANDLE_VALUE) CloseHandle(m_serial);
        m_serial = INVALID_HANDLE_VALUE;
        m_testPort = nullptr;
    }
    CoreLog("[NexStarMount] Disconnected from %s\n", m_comPort.c_str());
}

// ── Low-level serial I/O ───────────────────────────────────────

// Phase 196.1: every command that is not a routine poll, and every poll
// that failed or took over a second, into the telemetry database
// (core/TelemetryRecords.h ShouldRecordMountCmd). A no-op unless the app
// installed the store. Queues only: nothing here waits on a disk.
bool NexStarMount::SendCommand(const char* cmd, int cmdLen,
                                char* response, int maxResponseLen, int& bytesRead) {
    const auto t0 = std::chrono::steady_clock::now();
    const long long utc0 = telemetry::UtcMsNow();
    bytesRead = 0;
    const bool ok = SendCommandLocked(cmd, cmdLen, response, maxResponseLen, bytesRead);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (telemetry::ShouldRecordMountCmd(cmd, cmdLen, ok, ms))
        telemetry::Emit(telemetry::MountCmdRow(cmd, cmdLen, response, bytesRead, ok, ms, utc0,
                                               telemetry::SessionId()));
    return ok;
}

bool NexStarMount::SendCommandLocked(const char* cmd, int cmdLen,
                                     char* response, int maxResponseLen, int& bytesRead) {
    YieldToStops();   // debt M1
    std::lock_guard<std::mutex> lock(m_serialMutex);
    if (!m_connected) return false;

    // Consume acks from earlier fire-and-forget commands (waits for any
    // still in flight), THEN flush — a stray '#' arriving after the purge
    // would otherwise be parsed as this command's reply.
    DrainPendingAcks();
    PortPurge();

    DWORD written = 0;
    if (!PortWrite(cmd, cmdLen, &written) || (int)written != cmdLen) {
        return false;
    }

    // Read until '#' terminator
    bytesRead = 0;
    while (bytesRead < maxResponseLen) {
        DWORD got = 0;
        char c;
        if (!PortRead(&c, 1, &got) || got == 0) {
            return false;  // Timeout
        }
        response[bytesRead++] = c;
        if (c == '#') break;
    }

    const bool ok = (bytesRead > 0 && response[bytesRead - 1] == '#');
    if (ok) NoteGoodReply();   // debt S5: the hand control answered
    return ok;
}

// Fire-and-forget: write command, don't wait for '#' response.
// Used for slew commands where we don't need the acknowledgement
// and blocking the main thread for 500ms is unacceptable.
// The HC still sends a '#' ack later; m_pendingAcks counts them so the
// next synchronous command can drain them BEFORE parsing its own reply —
// an ack arriving after a PurgeComm otherwise corrupts that parse
// (intermittent poll failures / wrong IsSlewing, review T18).
bool NexStarMount::SendCommandNoWait(const char* cmd, int cmdLen) {
    const long long utc0 = telemetry::UtcMsNow();
    const bool ok = SendCommandNoWaitLocked(cmd, cmdLen);
    if (telemetry::ShouldRecordMountCmd(cmd, cmdLen, ok, 0.0))   // phase 196.1: no reply awaited
        telemetry::Emit(telemetry::MountCmdRow(cmd, cmdLen, nullptr, 0, ok, 0.0, utc0, telemetry::SessionId()));
    return ok;
}

bool NexStarMount::SendCommandNoWaitLocked(const char* cmd, int cmdLen) {
    YieldToStops();   // debt M1
    std::lock_guard<std::mutex> lock(m_serialMutex);
    if (!m_connected) {
        CoreLog("[NexStarMount] SendCommandNoWait: not connected\n");
        return false;
    }
    // No PurgeComm here. It used to clear the receive buffer before
    // every jog, which threw away the '#' acks of earlier fire-and-forget
    // commands while m_pendingAcks went on counting them, so the next
    // synchronous command sat in DrainPendingAcks for a full 500 ms read
    // timeout waiting for an ack that had been deleted -- holding the
    // serial lock, and with it the UI thread's next jog, the whole time.
    // Junk without a '#' is bounded by the drain and purged by
    // SendCommand after it.
    DWORD written = 0;
    BOOL ok = PortWrite(cmd, cmdLen, &written);
    if (!ok || (int)written != cmdLen) {
        CoreLog("[NexStarMount] WriteFile failed: ok=%d written=%lu expected=%d err=%lu\n",
               (int)ok, written, cmdLen, GetLastError());
        return false;
    }
    m_pendingAcks.fetch_add(1);
    return true;
}

// Drain outstanding '#' acks from fire-and-forget commands.
// Called with m_serialMutex HELD, before writing a synchronous command.
// Buffered acks read back instantly; an ack still in flight is waited for
// (bounded by the port's read timeout), so it can't land mid-reply and
// corrupt the next parse.
void NexStarMount::DrainPendingAcks() {
    int pending = m_pendingAcks.exchange(0);
    if (pending <= 0) return;
    int acksSeen = 0;
    int maxBytes = pending * 8 + 8; // hard bound against junk streams
    while (acksSeen < pending && maxBytes-- > 0) {
        char c = 0;
        DWORD got = 0;
        if (!PortRead(&c, 1, &got) || got == 0) break;
        if (c == '#') acksSeen++;
    }
}

// ── Position readout ───────────────────────────────────────────

// Phase 176.1: the app works in J2000 (the catalogue, and the planets
// after SkyObject.h's PrecessDateToJ2000); the hand control works in the
// equinox of date, about 0.37 degrees away in 2026. Converted here, the one
// place the app talks to the hand control in RA/Dec, so everything else
// stays in J2000 and the emulator (which models the sky in J2000) is
// unaffected. rig.ini MountEquinoxOfDate=0 sends J2000 as before.
static bool MountUsesDate() {
    static const bool on = GetPrivateProfileIntA("Rig", "MountEquinoxOfDate", 1,
                               raduk::core::RigConfig::PublicIniPath().c_str()) != 0;
    return on;
}
static void J2000ToMount(double& raH, double& decDeg) {
    if (!MountUsesDate()) return;
    double r, d;
    raduk::core::PrecessJ2000ToDate(raH * 15.0, decDeg, raduk::core::CurrentJulianDate(), r, d);
    raH = r / 15.0; decDeg = d;
}
static void MountToJ2000(double& raH, double& decDeg) {
    if (!MountUsesDate()) return;
    double r, d;
    raduk::core::PrecessDateToJ2000(raH * 15.0, decDeg, raduk::core::CurrentJulianDate(), r, d);
    raH = r / 15.0; decDeg = d;
}

bool NexStarMount::GetRADec(double& raHours, double& decDegrees) {
    // Returns cached value from poll thread — instant, never blocks UI
    // Debt S5: a position from before the link was lost is not where the
    // mount is now, and was reported as if it were.
    if (m_link.Lost()) return false;
    std::lock_guard<std::mutex> lk(m_cacheMutex);
    if (!m_cacheValid) return false;
    raHours    = m_cachedRA;
    decDegrees = m_cachedDec;
    MountToJ2000(raHours, decDegrees);   // phase 176.1
    return true;
}
bool NexStarMount::GetAltAz(double& altDegrees, double& azDegrees) {
    char resp[20] = {};
    int len = 0;
    if (!SendCommand("z", 1, resp, 18, len)) return false;
    // Phase 157.0: a garbled reply is refused, never read as a position.
    double azFrac = 0.0, altFrac = 0.0;
    if (!ParseNexStarPositionPair(resp, len, azFrac, altFrac)) {
        CoreLog("[NexStarMount] Alt-az read: garbled reply (%d bytes), refused\n", len);
        return false;
    }
    azDegrees  = azFrac  * 360.0;
    altDegrees = altFrac * 360.0;
    if (altDegrees > 180.0) altDegrees -= 360.0;
    return true;
}

// Phase 199.0: the motor controllers' position counts, for HOME.
//
// AUX passthrough MC_GET_POSITION (0x01) to the azimuth (16) and altitude
// (17) controllers: P 1 <dev> 1 0 0 0 3, answered with three bytes, the
// 24-bit count big-endian, then '#'. A full turn is 2^24 counts. These are
// the motors' own counts: an ALIGN or a sync changes what the hand control
// CALLS a position, never the count, so a home kept in counts survives
// both. Read-only; nothing here moves the mount.
// UNVERIFIED(item 85): MC_GET_POSITION answers on this hand control, and a full turn is 2^24 counts
bool NexStarMount::GetAxisPositions(double& azDeg, double& altDeg) {
    unsigned char r[3] = {};
    const char qAz[8]  = { 'P', 1, 16, 1, 0, 0, 0, 3 };
    if (!SendCommandFixed(qAz, 8, r, 3)) return false;
    const double az = ((r[0] << 16) | (r[1] << 8) | r[2]) / 16777216.0 * 360.0;
    const char qAlt[8] = { 'P', 1, 17, 1, 0, 0, 0, 3 };
    if (!SendCommandFixed(qAlt, 8, r, 3)) return false;
    double alt = ((r[0] << 16) | (r[1] << 8) | r[2]) / 16777216.0 * 360.0;
    if (alt > 180.0) alt -= 360.0;
    azDeg = az;
    altDeg = alt;
    return true;
}

// ── GoTo ───────────────────────────────────────────────────────

bool NexStarMount::GoToRADec(double raHours, double decDegrees) {
    if (!MoveAllowed("GoTo")) return false;   // debt S5
    J2000ToMount(raHours, decDegrees);   // phase 176.1
    // 'r' + RA(8hex) + ',' + DEC(8hex)
    char cmd[19];
    cmd[0] = 'r';

    double raFrac = raHours / 24.0;
    double decFrac = decDegrees / 360.0;
    if (decFrac < 0) decFrac += 1.0;

    EncodePosition(raFrac, cmd + 1);
    cmd[9] = ',';
    EncodePosition(decFrac, cmd + 10);

    char resp[4] = {};
    int len = 0;
    const bool ok = SendCommand(cmd, 18, resp, 2, len);
    if (ok) {
        // Slewing from now on, until a query made AFTER this says not:
        // the next one is held off 500 ms so the mount has begun.
        const long long now = SteadyMs();
        m_slewingCache.store(true);
        m_lastSlewQueryMs.store(now);
        m_slewInterestUntilMs.store(now + 5000);
    }
    return ok;
}

long long NexStarMount::SteadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Cached; see the header. Asking keeps the 500 ms refresh going.
bool NexStarMount::IsSlewing() {
    m_slewInterestUntilMs.store(SteadyMs() + 5000);
    return m_slewingCache.load();
}

bool NexStarMount::QuerySlewing(bool& slewing) {
    char resp[4] = {};
    int len = 0;
    if (!SendCommand("L", 1, resp, 2, len)) return false;
    slewing = (resp[0] == '1');
    return true;
}

void NexStarMount::CancelGoTo() {
    char resp[4] = {};
    int len = 0;
    StopPriority first(*this);   // debt M1: a GoTo cancel is a stop
    SendCommand("M", 1, resp, 2, len);
}

// ── Tracking ───────────────────────────────────────────────────

int NexStarMount::ReadTrackingModeRaw() {
    char resp[4] = {};
    int  len = 0;
    if (!SendCommand("t", 1, resp, 2, len) || len < 1) return -1;
    return (int)(unsigned char)resp[0];
}

bool NexStarMount::SetTrackingMode(TrackingMode mode) {
    char cmd[2] = {'T', static_cast<char>(mode)};
    char resp[4] = {};
    int len = 0;
    if (!SendCommand(cmd, 2, resp, 2, len)) {
        CoreLog("[NexStarMount] Tracking %s: no response to command\n",
               TrackingModeName(mode));
        return false;
    }
    // The motion sender re-asserts THIS mode after a stop. The readback
    // below has failed all night on this hand control (2026-11-07), and
    // without this the cache stayed ALT-AZ after a 'T 0': a stop while
    // the guider drives the axes would have handed tracking back to the
    // hand control behind its back. The readback still corrects it.
    {
        std::lock_guard<std::mutex> lk(m_cacheMutex);
        m_cachedTracking = mode;
        m_trackingValid  = true;
    }

    // Phase 64: the '#' acknowledgement means the command was RECEIVED,
    // not that the mount is driving. An unaligned mount ACKs a 'T'
    // happily and then sits still -- which is exactly how the UI came
    // to report "tracking ALT-AZ" on a mount that never moved. Read the
    // mode back and report what the mount is actually doing.
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    int actual = ReadTrackingModeRaw();
    if (actual < 0) {
        // 2026-11-21: on the 8SE's hand control every `T 1` readback
        // failed all night while the mount tracked (PLANET LOCK calibrated
        // on it and held Saturn for two hours); `T 0` read back every time.
        // Returning false here was reported as "tracking=REFUSED", and the
        // T key then toggled a cache it could not trust and turned tracking
        // OFF. An ACK with no readback is "sent, confirming": the mode is
        // unknown until the position poll, whose own 't' read worked all
        // night, reads it (core/TrackingConfirm.h). A mount that then reads
        // OFF is reported as not running, as before.
        {
            std::lock_guard<std::mutex> lk(m_cacheMutex);
            m_trackingValid = false;
            m_trackConfirm.Sent((int)mode, SteadyMs());
        }
        CoreLog("[NexStarMount] Tracking %s: ACKed, readback failed - confirming from the position poll\n",
               TrackingModeName(mode));
        return true;
    }

    {
        std::lock_guard<std::mutex> lk(m_cacheMutex);
        m_cachedTracking = static_cast<TrackingMode>(actual);
        m_trackConfirm.Clear();
    }

    bool ok = (actual == (int)mode);
    CoreLog("[NexStarMount] Tracking %s requested, mount reports %s : %s\n",
           TrackingModeName(mode),
           TrackingModeName(static_cast<TrackingMode>(actual)),
           ok ? "confirmed" : "NOT RUNNING (mount likely unaligned)");
    return ok;
}

NexStarMount::TrackingMode NexStarMount::GetTrackingMode() {
    std::lock_guard<std::mutex> lk(m_cacheMutex);
    return m_cachedTracking;
}

// ── Slewing ────────────────────────────────────────────────────

bool NexStarMount::SlewFixed(int axis, int direction, int rate) {
    char cmd[8];
    cmd[0] = 'P';
    cmd[1] = 2;
    cmd[2] = (axis == 0) ? 16 : 17;
    cmd[3] = (direction == 0) ? 36 : 37;
    cmd[4] = static_cast<char>(rate);
    cmd[5] = 0; cmd[6] = 0; cmd[7] = 0;

    CoreLog("[NexStarMount] SlewFixed axis=%d dir=%d rate=%d\n", axis, direction, rate);
    // Queued for the sender, which waits for the '#'. Never blocks here.
    if (!m_connected || !m_cmdRunning.load()) return false;
    if (rate != 0 && !MoveAllowed("jog")) return false;   // debt S5: stops always go
    QueueMotion(axis == 0 ? 0 : 1, cmd, rate == 0);
    return true;
}

// ── The motion sender ──────────────────────────────────────────

uint64_t NexStarMount::QueueMotion(int axis, const char cmd[8], bool isStop) {
    std::lock_guard<std::mutex> lk(m_cmdMutex);
    AxisCmd& a = m_axisCmd[axis];
    // A stop for an axis this app is not moving, with nothing queued, is
    // not sent at all: on this mount ANY rate-0 stop switches that axis's
    // tracking off (2026-11-07), so a "just in case" stop is not harmless.
    if (isStop && !a.moving && a.want == a.sent) return a.sent;
    memcpy(a.cmd, cmd, 8);
    a.isStop = isStop;
    a.failures = 0;
    const uint64_t seq = ++a.want;
    m_cmdCv.notify_all();
    return seq;
}

bool NexStarMount::WaitMotionSent(int axis, uint64_t seq, int timeoutMs) {
    std::unique_lock<std::mutex> lk(m_cmdMutex);
    return m_sentCv.wait_for(lk, std::chrono::milliseconds(timeoutMs), [&] {
        // Superseded counts as done: a later command for this axis has
        // been acknowledged, so this one no longer describes the mount.
        return m_axisCmd[axis].sent >= seq || !m_cmdRunning.load();
    }) && m_axisCmd[axis].sent >= seq;
}

void NexStarMount::CommandLoop() {
    CoreLog("[NexStarMount] Motion sender started\n");
    while (m_cmdRunning.load()) {
        int axis = -1; char cmd[8]; uint64_t seq = 0; bool isStop = false;
        {
            std::unique_lock<std::mutex> lk(m_cmdMutex);
            m_cmdCv.wait_for(lk, std::chrono::milliseconds(100), [&] {
                return !m_cmdRunning.load() ||
                       m_axisCmd[0].want != m_axisCmd[0].sent ||
                       m_axisCmd[1].want != m_axisCmd[1].sent;
            });
            if (!m_cmdRunning.load()) break;
            // Stops first: if both axes have work, the one stopping goes
            // ahead of the one starting.
            for (int pass = 0; pass < 2 && axis < 0; ++pass)
                for (int i = 0; i < 2; ++i) {
                    const AxisCmd& a = m_axisCmd[i];
                    if (a.want != a.sent && (pass == 1 || a.isStop)) { axis = i; break; }
                }
            if (axis < 0) continue;
            memcpy(cmd, m_axisCmd[axis].cmd, 8);
            seq = m_axisCmd[axis].want;
            isStop = m_axisCmd[axis].isStop;
            // Debt S5: checked again here, at the write. A move queued
            // before the lock latched must not go out after it.
            if (!isStop && m_moveLock.Locked()) {
                m_axisCmd[axis].sent = seq;
                m_sentCv.notify_all();
                CoreLog("[MOUNT-IO] axis %d move dropped: %s\n", axis, m_moveLock.Why().c_str());
                continue;
            }
        }

        char resp[4] = {}; int len = 0;
        const long long t0 = SteadyMs();
        bool ok = false;
        if (isStop) {
            StopPriority first(*this);   // debt M1: ahead of the poll
            ok = SendCommand(cmd, 8, resp, 2, len);
        } else {
            ok = SendCommand(cmd, 8, resp, 2, len);   // waits for '#'
        }
        // Every motion command and how long the hand control took to
        // acknowledge it: the record that was missing on 2026-11-07.
        CoreLog("[MOUNT-IO] axis %d %s (P %d %d %d %d) %s in %lld ms\n",
                axis, isStop ? "stop" : "move",
                (int)(unsigned char)cmd[1], (int)(unsigned char)cmd[3],
                (int)(unsigned char)cmd[4], (int)(unsigned char)cmd[5],
                ok ? "acked" : "NO ACK", SteadyMs() - t0);

        bool emergency = false;
        bool reassertTracking = false;
        {
            std::lock_guard<std::mutex> lk(m_cmdMutex);
            AxisCmd& a = m_axisCmd[axis];
            if (ok) {
                if (isStop) reassertTracking = true;   // every stop, see below
                a.moving = !isStop;
                if (a.sent < seq) a.sent = seq;
                a.failures = 0;
                m_sentCv.notify_all();
            } else if (a.want == seq) {
                // A move that may have reached the motor although its ack
                // did not come back: assume it did, so a later stop is sent.
                if (!isStop) a.moving = true;
                // Left queued, so it is retried. A start that will not go
                // is given up after three tries; a stop never is, and three
                // failures escalate.
                if (++a.failures >= 3) {
                    if (a.isStop) emergency = true;
                    CoreLog("[NexStarMount] Axis %d %s not acknowledged after 3 tries%s\n",
                           axis, a.isStop ? "STOP" : "move",
                           a.isStop ? " - EMERGENCY STOP" : " - dropped");
                    a.sent = a.want;
                    m_sentCv.notify_all();
                }
            }
        }
        // 2026-11-07, measured at the rig: a 'P' rate-0 stop goes to the
        // motor board and zeroes the axis, tracking included, and the hand
        // control took 10 s or more to resume it (camera drift went from
        // 0.9"/s to 13.5"/s after one 250 ms jog). So calibration measured
        // with tracking off, and centring -- a pulse every half second --
        // never let it resume, which is how the planet ran away. After a
        // stop that ends a move, tracking is switched straight back on in
        // the mode the mount was in.
        if (reassertTracking && !emergency) {
            TrackingMode mode = OFF; bool known = false;
            {
                std::lock_guard<std::mutex> lk(m_cacheMutex);
                mode = m_cachedTracking; known = m_trackingValid;
            }
            if (known && mode != OFF) {
                const char t[2] = { 'T', (char)mode };
                char r[4] = {}; int rl = 0;
                const long long t1 = SteadyMs();
                // Debt M1: part of the stop, so it goes ahead of the poll
                // too; the sender's next stop waits behind it otherwise.
                StopPriority first(*this);
                const bool tok = SendCommand(t, 2, r, 2, rl);
                CoreLog("[MOUNT-IO] tracking %s re-asserted after axis %d stop: %s in %lld ms\n",
                        TrackingModeName(mode), axis, tok ? "acked" : "NO ACK",
                        SteadyMs() - t1);
            } else {
                CoreLog("[MOUNT-IO] axis %d stopped; tracking mode %s, not re-asserted\n",
                        axis, known ? "OFF" : "unknown");
            }
        }
        if (emergency) EmergencyStop();
        else if (!ok) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    CoreLog("[NexStarMount] Motion sender stopped\n");
}

// ── Variable rate ──────────────────────────────────────────────
//
// P 3 <16|17> <6|7> <hi> <lo> 0 0, against SlewFixed's
// P 2 <16|17> <36|37> <rate> 0 0 0. Same shape, different command
// byte, and the rate becomes two bytes of quarter-arcseconds per
// second instead of one preset index.
//
// Direction uses 6 and 7 where the fixed form uses 36 and 37, which
// is the protocol's own inconsistency rather than a typo here.
bool NexStarMount::SlewVariable(int axis, int direction, double arcsecPerSec) {
    const nexstar::VariableRate r = nexstar::EncodeVariableRate(arcsecPerSec);

    char cmd[8];
    cmd[0] = 'P';
    cmd[1] = 3;
    cmd[2] = (axis == 0) ? 16 : 17;
    cmd[3] = (direction == 0) ? 6 : 7;
    cmd[4] = static_cast<char>(r.hi);
    cmd[5] = static_cast<char>(r.lo);
    cmd[6] = 0; cmd[7] = 0;

    CoreLog("[NexStarMount] SlewVariable axis=%d dir=%d %.2f\"/s "
           "(sent %.2f, bytes %u/%u)\n",
           axis, direction, arcsecPerSec, r.actualArcsecPerSec,
           (unsigned)r.hi, (unsigned)r.lo);
    // Queued for the sender, like SlewFixed. A zero rate is a stop.
    if (!m_connected || !m_cmdRunning.load()) return false;
    if (!(r.hi == 0 && r.lo == 0) && !MoveAllowed("variable-rate move")) return false;   // debt S5
    QueueMotion(axis == 0 ? 0 : 1, cmd, r.hi == 0 && r.lo == 0);
    return true;
}

void NexStarMount::StopSlew(int axis) {
    CoreLog("[NexStarMount] StopSlew axis=%d\n", axis);
    SlewFixed(axis, 0, 0);
}

// Phase 175.1, 2026-11-24 at the scope: guiding gave up, the hand-back
// queued both stops and sent "tracking ALT-AZ" at once. That readback
// fails on this hand control, which marks the mode unknown; the sender
// then sent the queued stops, and a rate-0 stop zeroes the axis's tracking
// and is only followed by "tracking on" when the mode is known. So the
// panel said TRACKING while an axis was not, and the mount's Dec walked
// 6.4' in a few minutes. Now the stops go first and are waited for, so the
// caller's tracking command is the last thing the mount hears.
bool NexStarMount::StopAxesAndWait(int timeoutMs) {
    if (!m_connected || !m_cmdRunning.load()) return false;
    const char s0[8] = { 'P', 2, 16, 36, 0, 0, 0, 0 };
    const char s1[8] = { 'P', 2, 17, 36, 0, 0, 0, 0 };
    const uint64_t q0 = QueueMotion(0, s0, true);
    const uint64_t q1 = QueueMotion(1, s1, true);
    const bool ok = WaitMotionSent(0, q0, timeoutMs) && WaitMotionSent(1, q1, timeoutMs);
    CoreLog("[NexStarMount] both axes stopped before the hand-back: %s\n",
            ok ? "confirmed" : "NOT confirmed within the wait");
    return ok;
}

// ── Sync ───────────────────────────────────────────────────────

bool NexStarMount::SyncRADec(double raHours, double decDegrees) {
    J2000ToMount(raHours, decDegrees);   // phase 176.1
    char cmd[19];
    cmd[0] = 's';

    double raFrac = raHours / 24.0;
    double decFrac = decDegrees / 360.0;
    if (decFrac < 0) decFrac += 1.0;

    EncodePosition(raFrac, cmd + 1);
    cmd[9] = ',';
    EncodePosition(decFrac, cmd + 10);

    char resp[4] = {};
    int len = 0;
    return SendCommand(cmd, 18, resp, 2, len);
}

// ── Info ───────────────────────────────────────────────────────

bool NexStarMount::GetVersion(int& major, int& minor) {
    char resp[4] = {};
    int len = 0;
    if (!SendCommand("V", 1, resp, 3, len)) return false;
    if (len < 3) return false;
    major = (unsigned char)resp[0];
    minor = (unsigned char)resp[1];
    return true;
}

// -- Phase 62: tell the mount where and when it is --------------------
// Without these an alt-az mount has no way to turn sidereal motion into
// altitude/azimuth rates, so it declines to track no matter how often
// SetTrackingMode is sent. The site lived in RigConfig and was never
// pushed; the clock was never pushed at all.

bool NexStarMount::SendCommandFixed(const char* cmd, int cmdLen,
                                    unsigned char* response, int expectBytes) {
    YieldToStops();   // debt M1
    std::lock_guard<std::mutex> lock(m_serialMutex);
    if (!m_connected) return false;

    DrainPendingAcks();
    PortPurge();

    DWORD written = 0;
    if (!PortWrite(cmd, cmdLen, &written) ||
        (int)written != cmdLen)
        return false;

    // Exactly expectBytes of payload, then the '#'. Reading "until #"
    // would stop early whenever a payload byte happens to be 0x23.
    for (int i = 0; i < expectBytes; i++) {
        DWORD got = 0;
        char  c   = 0;
        if (!PortRead(&c, 1, &got) || got == 0) return false;
        response[i] = (unsigned char)c;
    }
    DWORD got = 0;
    char  term = 0;
    if (!PortRead(&term, 1, &got) || got == 0) return false;
    if (term != '#') return false;
    NoteGoodReply();   // debt S5
    return true;
}

bool NexStarMount::GetClockUtc(long long& utcOut) {
    unsigned char r[8] = {};
    if (!SendCommandFixed("h", 1, r, 8)) {
        CoreLog("[NexStarMount] Clock read: no reply\n");
        return false;
    }
    if (!DecodeNexStarClock(r, utcOut)) {
        CoreLog("[NexStarMount] Clock read: implausible reply, ignoring\n");
        return false;
    }
    return true;
}

// Phase 176.3. On an aligned mount the app leaves the hand control's
// clock and site alone (phase 64), so this is the only look anything
// takes at them. Logged always; a warning only when one is far enough out
// to bend GoTos as the sky turns. Nothing is written to the mount.
void NexStarMount::CheckHandControl() {
    const auto& cfg = RigConfig::Get();
    HandControlCheck c;
    c.appUtc = (long long)time(nullptr);
    c.haveClock = GetClockUtc(c.mountUtc);
    c.haveSite = GetSiteLocation(c.mountLat, c.mountLon);
    c.appSiteSet = cfg.SiteIsSet();
    c.appLat = cfg.siteLatDeg; c.appLon = cfg.siteLonDeg;
    c.Evaluate();
    CoreLog("%s", c.LogLine().c_str());
    m_hcWarning = c.Warning();
    if (!m_hcWarning.empty())
        CoreLog("[NexStarMount] WARNING: %s\n", m_hcWarning.c_str());
}

bool NexStarMount::GetSiteLocation(double& latDeg, double& lonDeg) {
    unsigned char r[8] = {};
    if (!SendCommandFixed("w", 1, r, 8)) {
        CoreLog("[NexStarMount] Site read: no reply\n");
        return false;
    }

    auto dms = [](unsigned char d, unsigned char m, unsigned char sec, bool neg) {
        double v = (double)d + (double)m / 60.0 + (double)sec / 3600.0;
        return neg ? -v : v;
    };
    double la = dms(r[0], r[1], r[2], r[3] != 0);   // r[3]: 0 = north
    double lo = dms(r[4], r[5], r[6], r[7] != 0);   // r[7]: 0 = east

    // Reject nonsense rather than adopting it. Minutes and seconds above
    // 59 mean the reply was misframed, not that the mount is somewhere
    // unusual.
    if (r[1] > 59 || r[2] > 59 || r[5] > 59 || r[6] > 59 ||
        la < -90.0 || la > 90.0 || lo < -180.0 || lo > 180.0) {
        CoreLog("[NexStarMount] Site read: implausible reply, ignoring\n");
        return false;
    }
    // A mount that has never been given a site reports 0,0. That is a
    // real place, but as a mount default it means "unset" -- adopting it
    // is the very mistake this work exists to prevent.
    if (la == 0.0 && lo == 0.0) {
        CoreLog("[NexStarMount] Site read: mount reports 0,0 (never set)\n");
        return false;
    }

    latDeg = la;
    lonDeg = lo;
    CoreLog("[NexStarMount] Site read from mount: %.1f%c %.1f%c\n",
           la < 0 ? -la : la, la < 0 ? 'S' : 'N',
           lo < 0 ? -lo : lo, lo < 0 ? 'W' : 'E');
    return true;
}

bool NexStarMount::SetSiteLocation(double latDeg, double lonDeg) {
    // NexStar 'W': 8 bytes, deg/min/sec per axis plus a hemisphere flag.
    // Sign is carried by the flag, not the magnitude, so send absolutes.
    auto split = [](double deg, int& d, int& m, int& s) {
        double a = (deg < 0.0) ? -deg : deg;
        d = (int)a;
        double remMin = (a - d) * 60.0;
        m = (int)remMin;
        s = (int)((remMin - m) * 60.0 + 0.5);
        if (s >= 60) { s -= 60; m++; }      // carry from rounding
        if (m >= 60) { m -= 60; d++; }
    };

    int latD, latM, latS, lonD, lonM, lonS;
    split(latDeg, latD, latM, latS);
    split(lonDeg, lonD, lonM, lonS);

    char cmd[9];
    cmd[0] = 'W';
    cmd[1] = (char)latD;
    cmd[2] = (char)latM;
    cmd[3] = (char)latS;
    cmd[4] = (char)(latDeg < 0.0 ? 1 : 0);   // 0 = north, 1 = south
    cmd[5] = (char)lonD;
    cmd[6] = (char)lonM;
    cmd[7] = (char)lonS;
    cmd[8] = (char)(lonDeg < 0.0 ? 1 : 0);   // 0 = east, 1 = west

    char resp[4] = {}; int len = 0;
    bool ok = SendCommand(cmd, 9, resp, 2, len);
    CoreLog("[NexStarMount] Site -> %d%c%02d'%02d\" %s, %d%c%02d'%02d\" %s : %s\n",
           latD, 0xB0, latM, latS, (latDeg < 0.0 ? "S" : "N"),
           lonD, 0xB0, lonM, lonS, (lonDeg < 0.0 ? "W" : "E"),
           ok ? "accepted" : "REFUSED");
    return ok;
}

bool NexStarMount::SetDateTime(int hour, int minute, int second,
                               int month, int day, int year,
                               int utcOffsetHours, bool dst) {
    // NexStar 'H': 8 bytes. The UTC offset is a signed byte sent as
    // two's complement, and the year is the last two digits.
    char cmd[9];
    cmd[0] = 'H';
    cmd[1] = (char)hour;
    cmd[2] = (char)minute;
    cmd[3] = (char)second;
    cmd[4] = (char)month;
    cmd[5] = (char)day;
    cmd[6] = (char)(year % 100);
    cmd[7] = (char)(signed char)utcOffsetHours;
    cmd[8] = (char)(dst ? 1 : 0);

    char resp[4] = {}; int len = 0;
    bool ok = SendCommand(cmd, 9, resp, 2, len);
    CoreLog("[NexStarMount] Clock -> %04d-%02d-%02d %02d:%02d:%02d UTC%+d dst=%d : %s\n",
           year, month, day, hour, minute, second,
           utcOffsetHours, dst ? 1 : 0, ok ? "accepted" : "REFUSED");
    return ok;
}

// The PC's local time and zone to the hand control ('H'). Shared by the
// unaligned push and the aligned connect.
bool NexStarMount::PushClock() {
    time_t now = time(nullptr);
    struct tm lt {};
    localtime_s(&lt, &now);
    _tzset();
    long tzSec = 0;
    _get_timezone(&tzSec);
    const int  utcOffset = (int)(-tzSec / 3600);
    const bool dst       = (lt.tm_isdst > 0);   // the mount adds the DST hour itself
    return SetDateTime(lt.tm_hour, lt.tm_min, lt.tm_sec,
                       lt.tm_mon + 1, lt.tm_mday, lt.tm_year + 1900, utcOffset, dst);
}

bool NexStarMount::PushSiteAndTime() {
    const auto& cfg = RigConfig::Get();

    // Local wall clock plus the offset the OS reports, so a DST change
    // or a trip to another timezone needs no edit. _get_timezone gives
    // seconds WEST of UTC, hence the negation.
    time_t now = time(nullptr);
    struct tm lt {};
    localtime_s(&lt, &now);

    // Explicit, though localtime_s above already initialises it:
    // _get_timezone otherwise returns the CRT default, not the OS zone.
    _tzset();
    long tzSec = 0;
    _get_timezone(&tzSec);
    int  utcOffset = (int)(-tzSec / 3600);
    bool dst       = (lt.tm_isdst > 0);
    // NOTE: the 'H' command carries the STANDARD timezone offset and a
    // separate DST flag -- the mount adds the hour itself. Adding it here
    // as well double-counted it and put the mount an hour ahead in summer.
    // Harmless at this site (Arizona keeps standard time year round),
    // which is exactly why it would have gone unnoticed.

    // Phase 66: never push a site we do not have. 0,0 is a real place
    // in the Gulf of Guinea, so sending it is not a harmless default --
    // it actively breaks the alt/az rates, the sky map and the ADC
    // model, and looks like a configured site while doing so. Leaving
    // the mount's own site alone is strictly better than overwriting it
    // with a plausible-looking lie. The clock is independent of the
    // site and still worth setting.
    // Phase 66: the relationship is bidirectional now. Until this, the
    // app could only write, so a mount that already knew where it was --
    // entered by hand on the keypad, or from a SkySync GPS -- had that
    // knowledge ignored and then overwritten.
    bool okSite = true;
    double mLat = 0.0, mLon = 0.0;
    bool mountHasSite = GetSiteLocation(mLat, mLon);

    if (!cfg.SiteIsSet() && mountHasSite) {
        // The mount is the only one who knows. Take it.
        raduk::core::RigConfig::Get().AdoptSite(mLat, mLon, raduk::core::RigConfig::UNKNOWN_ELEV, "mount");
    } else if (cfg.SiteIsSet() && mountHasSite) {
        // Both know. Agreement is reassurance; disagreement is a real
        // finding, and better surfaced before a session than after.
        double km = cfg.DistanceKmTo(mLat, mLon);
        if (km > 25.0) {
            CoreLog("[NexStarMount] WARNING: mount site differs from rig.ini "
                   "by %.0f km - one of them is wrong\n", km);
        } else {
            CoreLog("[NexStarMount] Mount site agrees with rig.ini (%.1f km)\n", km);
        }
        okSite = SetSiteLocation(cfg.siteLatDeg, cfg.siteLonDeg);
    } else if (cfg.SiteIsSet()) {
        okSite = SetSiteLocation(cfg.siteLatDeg, cfg.siteLonDeg);
    } else {
        CoreLog("[NexStarMount] No site known to either the app or the mount "
               "- alt/az tracking cannot be computed\n");
    }
    bool okTime = SetDateTime(lt.tm_hour, lt.tm_min, lt.tm_sec,
                              lt.tm_mon + 1, lt.tm_mday, lt.tm_year + 1900,
                              utcOffset, dst);
    if (!okSite || !okTime)
        CoreLog("[NexStarMount] Site/clock push incomplete -- alt-az tracking "
               "may be refused\n");
    return okSite && okTime;
}

// False for "no reply" as well as for "not aligned"; `answered` says
// which. Only an answer may change the cached state -- a busy hand
// control timing out once must not read as a lost alignment (it did,
// 2026-11-07, refusing a recall seconds after a GoTo had worked).
bool NexStarMount::QueryAligned(bool* answered) {
    char resp[4] = {};
    int len = 0;
    bool aligned = false;
    // Phase 199.2: only the protocol's own two bytes count; a reply out
    // of step on the link is no answer, not "not aligned".
    const bool ok = SendCommand("J", 1, resp, 2, len) && ParseAlignedReply(resp, len, aligned);
    if (answered) *answered = ok;
    if (ok) { m_lastAlignAnswer.store(aligned); m_alignAnswers.fetch_add(1); }   // phase 199.4
    return ok && aligned;
}

// ── Encoding/Decoding ──────────────────────────────────────────

void NexStarMount::EncodePosition(double fraction, char* out) {
    // Convert fraction (0.0–1.0) to 32-bit hex
    uint32_t val = static_cast<uint32_t>(fraction * 4294967296.0);
    sprintf(out, "%08X", val);
}

// ── Guide pulses (Phase 5 fallback path) ──────────────────────
// The NexStar 'P' passthrough has no portable timed-pulse form: the AUX
// guide command (msgId 0x26) only exists on newer MC firmware, and the
// previous implementation here sent MC_MOVE_POS/NEG with msgLen=1, which
// never forwarded the duration bytes at all (pulses were no-ops at best).
// Pulses are therefore software-timed: start a fixed-rate slew at the
// slowest rate, hold for durationMs, then stop. BLOCKS the calling thread
// for the duration — only the centroid-tracker correction thread calls this.

bool NexStarMount::PulseGuide(GuideDirection dir, int durationMs) {
    if (!m_connected) return false;

    // Rate 1 ≈ 0.5x sidereal (~7.5 arcsec/s) on NexStar hand controllers.
    // CentroidTracker's MS_PER_ARCSEC pulse sizing assumes roughly this rate.
    // 2026-11-07: rate 3, not 1. A fixed-rate pulse REPLACES the axis's
    // tracking for its duration rather than adding to it, and at rate 1
    // (~12"/s measured) the pulse and the alt-az tracking rate (up to
    // ~15"/s) were the same size: East and West responses were not
    // mirror images and centring drove the planet away. Fast, short pulses
    // make tracking a small correction to the response.
    // Rate 1 measured ~3.8"/s against ~16"/s of azimuth tracking (2026-11-07):
    // a pulse REPLACES tracking, so at rate 1 East and West both moved the
    // planet the same way. Rate 3, with pulses long enough to start the
    // motor (120 ms did not; 400 ms is the next try).
    constexpr int GUIDE_RATE = 1;   // centring uses CentroidTracker::RatePulse now
    constexpr int MAX_PULSE_MS = 1000; // hard safety cap

    if (durationMs < 10) return true;          // below mechanical resolution
    if (durationMs > MAX_PULSE_MS) durationMs = MAX_PULSE_MS;

    int axis      = (dir == GuideDirection::East || dir == GuideDirection::West) ? 0 : 1;
    int direction = (dir == GuideDirection::East || dir == GuideDirection::North) ? 0 : 1;

    if (!m_cmdRunning.load()) return false;
    if (!MoveAllowed("guide pulse")) return false;   // debt S5
    const char start[8] = { 'P', 2, (char)(axis == 0 ? 16 : 17),
                            (char)(direction == 0 ? 36 : 37),
                            (char)GUIDE_RATE, 0, 0, 0 };
    const char stop[8]  = { 'P', 2, (char)(axis == 0 ? 16 : 17), 36, 0, 0, 0, 0 };

    // The pulse is timed from the START'S ACKNOWLEDGEMENT, not from when
    // it was written: until the '#' comes back the motor has not begun.
    const uint64_t s1 = QueueMotion(axis, start, false);
    if (!WaitMotionSent(axis, s1, 1500)) {
        // Not acknowledged: make sure it is not left running anyway.
        const uint64_t s0 = QueueMotion(axis, stop, true);
        WaitMotionSent(axis, s0, 2000);
        CoreLog("[NexStarMount] PulseGuide: start not acknowledged\n");
        return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(durationMs));

    // The stop MUST reach the mount -- a started-but-unstopped pulse is a
    // runaway, and on 2026-11-07 exactly that drove the mount off at the
    // guide rate. The sender resends an unacknowledged stop and emergency-
    // stops after three failures; this waits for it to be confirmed.
    const uint64_t s2 = QueueMotion(axis, stop, true);
    if (WaitMotionSent(axis, s2, 2500)) return true;
    CoreLog("[NexStarMount] PulseGuide: stop not confirmed — EMERGENCY STOP\n");
    EmergencyStop();
    return false;
}

// ── Background poll thread ─────────────────────────────────────
// Runs every 2 seconds. Reads RA/DEC and tracking mode from HC,
// stores in cache. Main thread reads from cache — never blocks.

void NexStarMount::PollLoop() {
    CoreLog("[NexStarMount] Poll thread started\n");
    int consecutiveFailures = 0;

    while (m_pollRunning.load()) {
        // Sleep 4 seconds between polls (interruptible in 100ms chunks)
        // Longer interval reduces serial bus contention with PulseGuide commands
        // from the centroid tracker. Position cache is still fresh enough for UI.
        //
        // While someone is following a GoTo (IsSlewing asked within the
        // last 5 s), the slewing state is refreshed every 500 ms in the
        // gaps, so the UI never makes that round-trip itself.
        for (int i = 0; i < m_pollTicks && m_pollRunning.load(); i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            const long long now = SteadyMs();
            if (now < m_slewInterestUntilMs.load() &&
                now - m_lastSlewQueryMs.load() >= 500) {
                m_lastSlewQueryMs.store(now);
                bool sl = false;
                if (QuerySlewing(sl)) m_slewingCache.store(sl);
            }
        }

        if (!m_pollRunning.load()) break;

        // Phase 219.2: a link lost for good (a USB adapter off the bus and
        // back) answers only on a freshly opened port.
        if (m_reopen.Due(m_link.Lost(), SteadyMs())) ReopenPort();

        // Read RA/DEC
        char resp[20] = {};
        int len = 0;
        bool ok = false;
        {
            YieldToStops();   // debt M1
            std::lock_guard<std::mutex> lk(m_serialMutex);
            if (!m_connected) break;
            DrainPendingAcks();
            PortPurge();
            DWORD written = 0;
            char cmd = 'e';
            if (PortWrite(&cmd, 1, &written) && written == 1) {
                // Read response with timeout already set on port
                while (len < 18) {
                    DWORD got = 0;
                    char c;
                    if (!PortRead(&c, 1, &got) || got == 0) break;
                    resp[len++] = c;
                    if (c == '#') { ok = true; break; }
                }
            }
        }

        // Debt S5: the poll's position read is what judges the link.
        // Phase 157.0: a garbled reply counts as a miss, like no reply at
        // all, and is never cached as a position. The next poll is the
        // retry; three misses in a row lock moves (MountLink.h).
        double raFrac = 0.0, decFrac = 0.0;
        const bool parsed = ok && ParseNexStarPositionPair(resp, len, raFrac, decFrac);
        if (ok && !parsed)
            CoreLog("[NexStarMount] Position read: garbled reply (%d bytes), refused\n", len);
        if (parsed) NoteGoodReply();
        else NoteLinkEdge(m_link.PollFailed(SteadyMs()));

        if (parsed) {
            double ra  = raFrac * 24.0;
            double dec = decFrac * 360.0;
            if (dec > 180.0) dec -= 360.0;

            // Read tracking mode.
            //
            // Phase 69: this defaulted its local to OFF, so a failed read
            // was stored and displayed as "tracking off" -- identical to
            // the mount genuinely not driving. That ambiguity is the last
            // instance of the pattern that cost the 2026-10-08 session:
            // reporting a value when what happened was a failure to
            // obtain one. Track whether the read actually succeeded and
            // leave the previous mode in place when it did not, rather
            // than inventing OFF.
            char tresp[4] = {}; int tlen = 0;
            TrackingMode mode = OFF;
            bool modeRead = false;
            {
                YieldToStops();   // debt M1
                std::lock_guard<std::mutex> lk(m_serialMutex);
                if (m_connected) {
                    char tcmd = 't';
                    DWORD tw = 0;
                    if (PortWrite(&tcmd, 1, &tw) && tw == 1) {
                        // The mode byte AND its '#': a '#' left in the
                        // buffer would be counted by a later drain as a
                        // jog's ack, and the real ack then misparsed.
                        DWORD got = 0;
                        if (PortRead(tresp, 2, &got) && got >= 1) {
                            mode     = static_cast<TrackingMode>((unsigned char)tresp[0]);
                            modeRead = true;
                        }
                    }
                }
            }

            std::lock_guard<std::mutex> lk(m_cacheMutex);
            m_cachedRA       = ra;
            m_cachedDec      = dec;
            // A tracking command that was ACKed but not read back, settled
            // by this read (core/TrackingConfirm.h).
            switch (m_trackConfirm.OnPoll(modeRead, (int)mode, SteadyMs())) {
                case raduk::core::ConfirmResult::Confirmed:
                    CoreLog("[NexStarMount] Tracking %s confirmed by the position poll\n",
                            TrackingModeName(mode));
                    break;
                case raduk::core::ConfirmResult::NotRunning:
                    CoreLog("[NexStarMount] Tracking %s requested, mount reports %s : "
                            "NOT RUNNING (mount likely unaligned)\n",
                            TrackingModeName(static_cast<TrackingMode>(m_trackConfirm.Mode())),
                            TrackingModeName(mode));
                    break;
                case raduk::core::ConfirmResult::Unconfirmed:
                    CoreLog("[NexStarMount] Tracking %s: ACKed, still unconfirmed after 5 s "
                            "(no readable mode reply) - reporting UNKNOWN\n",
                            TrackingModeName(static_cast<TrackingMode>(m_trackConfirm.Mode())));
                    break;
                default: break;
            }
            if (modeRead) {
                m_cachedTracking      = mode;
                m_trackingValid       = true;
                m_trackingReadFails   = 0;
            } else if (++m_trackingReadFails >= TRACKING_READ_FAIL_LIMIT) {
                // Sustained failure is real information: the link is up
                // enough to return a position but the mode query keeps
                // failing. Mark it unknown rather than asserting a state.
                m_trackingValid = false;
                if (m_trackingReadFails == TRACKING_READ_FAIL_LIMIT)
                    CoreLog("[NexStarMount] Tracking mode unreadable after %d "
                           "attempts - reporting UNKNOWN, not OFF\n",
                           TRACKING_READ_FAIL_LIMIT);
            }
            m_cacheValid     = true;
            consecutiveFailures = 0;
        }
        if (parsed) {
            // Alignment rarely changes; one 'J' a cycle keeps the cached
            // answer honest without the UI ever asking. Outside the
            // cache lock above, so the two mutexes are never nested.
            bool answered = false;
            const bool aligned = QueryAligned(&answered);
            // Phase 199.2: a loss is believed after a few answers in a
            // row, so one misread no longer unaligns the app; each change
            // is logged.
            switch (m_alignFilter.Update(answered, aligned)) {
                case AlignmentFilter::Change::Gained:
                    CoreLog("[NexStarMount] Alignment: the hand control now reports ALIGNED\n");
                    break;
                case AlignmentFilter::Change::Lost:
                    CoreLog("[NexStarMount] Alignment: the hand control reports NOT aligned (%d answers in a row)\n",
                            AlignmentFilter::kLossVotes);
                    break;
                default: break;
            }
            m_alignedCache.store(m_alignFilter.Aligned());
        } else {
            consecutiveFailures++;
            // Phase 157.0: only after a good position read. A 'J' answered
            // between garbled ones counted as a good reply and reset the
            // link watch every cycle, so garbage never locked moves.
            if (consecutiveFailures == 1 && !ok)
                CoreLog("[NexStarMount] Poll: no response from HC (mount off or busy)\n");
            else if (consecutiveFailures % 15 == 0)
                CoreLog("[NexStarMount] Poll: still no response (%d failures)\n",
                       consecutiveFailures);
        }
    }
    CoreLog("[NexStarMount] Poll thread stopped\n");
}

// ── SAFETY: Emergency stop ─────────────────────────────────────
// Sends stop commands on both axes + cancel GoTo.
// Thread-safe — can be called from watchdog, crash handler, or UI.
// Uses raw serial writes without blocking on response.

void NexStarMount::EmergencyStop() {
    if (!m_connected || !PortOpen()) return;

    CoreLog("[NexStarMount] *** EMERGENCY STOP ***\n");

    // Nothing still queued may start a motor after this. try_lock, not
    // lock: this also runs from the crash handler, which may have
    // interrupted a thread holding the queue's lock.
    if (m_cmdMutex.try_lock()) {
        for (auto& a : m_axisCmd) a.sent = a.want;
        m_cmdMutex.unlock();
        m_sentCv.notify_all();
    }

    // Debt S5: all three under ONE hold of the lock. They used to take it
    // three times, and a command from another thread could land between
    // the stops.
    {
        StopPriority first(*this);   // debt M1
        std::lock_guard<std::mutex> lk(m_serialMutex);
        WriteStopsLocked();
    }
    CoreLog("[NexStarMount] Emergency stop sent on both axes\n");
}

// Debt S5: from the crash handler and atexit. The thread that crashed, or
// one the exit is tearing down, may hold the serial lock and never let it
// go; waiting on it there is a hang with the mount still moving. So the
// lock is tried for up to a second, and the stops are written without it
// if it never comes free.
void NexStarMount::EmergencyStopFromCrash() {
    if (!m_connected || !PortOpen()) return;
    if (m_cmdMutex.try_lock()) {
        for (auto& a : m_axisCmd) a.sent = a.want;
        m_cmdMutex.unlock();
    }
    bool held = false;
    for (int i = 0; i < 100 && !held; ++i) {
        held = m_serialMutex.try_lock();
        if (!held) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    WriteStopsLocked();
    if (held) m_serialMutex.unlock();
    CoreLog("[NexStarMount] Emergency stop (crash path) sent on both axes%s\n",
            held ? "" : " WITHOUT the serial lock");
}

// The stops themselves: rate 0 on both axes, then cancel GoTo. With
// m_serialMutex held, or abandoned by the crash path. Fire-and-forget:
// their acks are drained by the next command.
void NexStarMount::WriteStopsLocked() {
    const char s0[8] = { 'P', 2, 16, 36, 0, 0, 0, 0 };   // axis 0 (RA/Az)
    const char s1[8] = { 'P', 2, 17, 36, 0, 0, 0, 0 };   // axis 1 (Dec/Alt)
    const char m[1]  = { 'M' };                          // cancel GoTo
    DWORD w = 0;
    PortWrite(s0, 8, &w); m_pendingAcks.fetch_add(1);
    PortWrite(s1, 8, &w); m_pendingAcks.fetch_add(1);
    PortWrite(m, 1, &w);  m_pendingAcks.fetch_add(1);
}

// ── SAFETY: the link and the move lock (debt S5) ───────────────

void NexStarMount::NoteGoodReply() {
    if (m_link.Good(SteadyMs()) == MountLinkWatch::Edge::Restored)
        CoreLog("[NexStarMount] Link to the hand control restored%s\n",
                m_moveLock.Locked() ? "; moves stay locked until STOP is pressed" : "");
}

void NexStarMount::NoteLinkEdge(MountLinkWatch::Edge e) {
    if (e != MountLinkWatch::Edge::Lost) return;
    const std::string why = m_link.Why();
    CoreLog("[NexStarMount] *** LINK LOST: %s ***\n", why.c_str());
    if (m_moveLock.Latch("the mount stopped answering (" + why + ")")) {
        m_refusalLogged.store(false);
        CoreLog("[NexStarMount] Moves locked: no GoTo, jog or guide pulse until the mount "
                "answers and STOP is pressed\n");
    }
    // A move this app started may still be running, and nothing can stop
    // it later if the link stays down: stop it now, while there is any
    // chance the hand control hears. Only then: a stop on this mount also
    // switches tracking off (2026-11-07), which a still mount does not need.
    bool anyMoving = false;
    {
        std::lock_guard<std::mutex> lk(m_cmdMutex);
        for (auto& a : m_axisCmd) {
            if (a.moving) anyMoving = true;
            if (!a.isStop && a.want != a.sent) a.sent = a.want;   // never sent now
        }
    }
    m_sentCv.notify_all();
    if (anyMoving || m_slewingCache.load()) EmergencyStop();
}

bool NexStarMount::MoveAllowed(const char* what) {
    if (!m_moveLock.Locked()) return true;
    if (!m_refusalLogged.exchange(true))
        CoreLog("[NexStarMount] %s refused: moves are locked (%s)\n",
                what, m_moveLock.Why().c_str());
    return false;
}

bool NexStarMount::ClearMoveLock() {
    if (!m_moveLock.Locked()) return true;
    if (!m_connected || m_link.Lost() || m_watchdogFired.load()) {
        CoreLog("[NexStarMount] Move lock kept: %s\n",
                m_link.Lost() ? "the mount still does not answer" : "the watchdog has not reset");
        return false;
    }
    m_moveLock.Clear();
    m_refusalLogged.store(false);
    CoreLog("[NexStarMount] Move lock lifted by STOP; the mount answers again\n");
    return true;
}

// Phase 219.2: the port closed and opened again while the link is lost
// (MountLink.h MountReopenSchedule). Only the handle changes: the move lock
// stays latched, so nothing moves until a person presses STOP once the
// mount answers. The next poll's position read judges the link as before.
void NexStarMount::ReopenPort() {
    const int n = m_reopen.Tries();
    bool ok = false;
    DWORD err = 0;
    {
        YieldToStops();   // debt M1
        std::lock_guard<std::mutex> lk(m_serialMutex);
        if (!m_connected) return;
        m_pendingAcks.store(0);   // whatever was owed went with the old port
        if (m_testPort) {
            ok = m_testPort->Reopen();
        } else {
            if (m_serial != INVALID_HANDLE_VALUE) CloseHandle(m_serial);
            const std::string portPath = "\\\\.\\" + m_comPort;
            m_serial = CreateFileA(portPath.c_str(), GENERIC_READ | GENERIC_WRITE,
                                   0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (m_serial == INVALID_HANDLE_VALUE) {
                err = GetLastError();
            } else {
                // The same 9600 8N1 and timeouts Connect sets.
                DCB dcb = {};
                dcb.DCBlength = sizeof(dcb);
                COMMTIMEOUTS to = {};
                to.ReadIntervalTimeout        = 50;
                to.ReadTotalTimeoutMultiplier = 5;
                to.ReadTotalTimeoutConstant   = 500;
                to.WriteTotalTimeoutConstant  = 500;
                bool set = GetCommState(m_serial, &dcb) != FALSE;
                if (set) {
                    dcb.BaudRate = 9600; dcb.ByteSize = 8;
                    dcb.Parity = NOPARITY; dcb.StopBits = ONESTOPBIT;
                    set = SetCommState(m_serial, &dcb) != FALSE && SetCommTimeouts(m_serial, &to) != FALSE;
                }
                if (!set) {
                    err = GetLastError();
                    CloseHandle(m_serial);
                    m_serial = INVALID_HANDLE_VALUE;
                }
                ok = set;
            }
        }
    }
    if (ok) {
        m_reopens.fetch_add(1);
        CoreLog("[NexStarMount] Link lost: reopened %s (try %d); the next position read says whether "
                "the mount answers. Moves stay locked until STOP\n", m_comPort.c_str(), n);
    } else {
        CoreLog("[NexStarMount] Link lost: %s would not open (try %d, error %lu); trying again later\n",
                m_comPort.c_str(), n, (unsigned long)err);
    }
}

// ── SAFETY: Watchdog thread ────────────────────────────────────
// Checks heartbeat every 500ms.
// If heartbeat goes stale (> WATCHDOG_TIMEOUT_MS), fires emergency stop.

void NexStarMount::WatchdogLoop() {
    CoreLog("[NexStarMount] Watchdog started (timeout=%dms)\n",
           m_watchdogMs);

    while (m_watchdogRunning.load()) {
        // Check every 500ms — fine enough resolution for a 3s timeout
        for (int i = 0; i < 5 && m_watchdogRunning.load(); i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));

        if (!m_watchdogRunning.load()) break;
        if (!m_connected) continue;
        // Debt S5: the link's age is judged here too, so a poll thread that
        // is itself stuck cannot hide a dead link. Also while paused: a
        // pause is about the app's heartbeat, not the hand control.
        NoteLinkEdge(m_link.Tick(SteadyMs()));
        if (m_watchdogPaused.load()) continue;

        auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        auto last = m_lastHeartbeat.load();
        auto elapsedMs = (now - last) / 1'000'000LL; // nanoseconds → ms

        if (last == 0) continue; // not armed: the app has not beaten yet
        if (!m_watchdogArmedLogged.exchange(true))
            CoreLog("[NexStarMount] Watchdog armed by the app's first heartbeat\n");

        if (elapsedMs > m_watchdogMs) {
            if (!m_watchdogFired.load()) {
                CoreLog("[NexStarMount] *** WATCHDOG FIRED — heartbeat lost for %lldms ***\n",
                       elapsedMs);
                CoreLog("[NexStarMount] App may have frozen or crashed — stopping mount\n");
                m_watchdogFired.store(true);
                // Debt S5: latched. The fired flag resets when the heartbeat
                // comes back, and moves used to come straight back with it.
                char why[96];
                snprintf(why, sizeof(why), "the app stopped responding for %.1f s and the "
                         "watchdog stopped the mount", (double)elapsedMs / 1000.0);
                if (m_moveLock.Latch(why)) m_refusalLogged.store(false);
                EmergencyStop();
            }
            // Keep checking — if app recovers and calls Heartbeat(),
            // the watchdog resets on next cycle
        } else {
            // Heartbeat OK — reset fired flag if it was set
            if (m_watchdogFired.load()) {
                CoreLog("[NexStarMount] Watchdog: heartbeat restored — watchdog reset\n");
                m_watchdogFired.store(false);
            }
        }
    }

    CoreLog("[NexStarMount] Watchdog stopped\n");
}

} // namespace raduk::core

