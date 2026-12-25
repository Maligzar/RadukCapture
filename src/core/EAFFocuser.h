#pragma once
// ============================================================
// EAFFocuser.h — ZWO EAF SDK Wrapper for RadukCapture
// In RADUK_EMULATOR builds this file only provides the stub types.
// EAFEmulator.h provides the EAFFocuser class instead.
// ============================================================

#ifdef RADUK_EMULATOR
#  include "EAF_focuser_stub.h"
// EAFEmulator.h defines raduk::core::EAFFocuser — do not redefine here.
#else
#  include "EAF_focuser.h"
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#include "IFocuser.h"
#include "FocusDirection.h"
#include "EafLink.h"   // phase 222

namespace raduk::core {

class EAFFocuser : public IFocuser {
public:
    EAFFocuser() = default;
    ~EAFFocuser() { Close(); JoinBleWorker(); }

    EAFFocuser(const EAFFocuser&) = delete;
    EAFFocuser& operator=(const EAFFocuser&) = delete;

    static int GetCount() { return EAFGetNum(); }

    bool Open(int index) override;
    void Close() override;
    bool IsOpen() const override { return m_isOpen; }

    bool MoveTo(int position) override;
    bool MoveToDirect(int position) override;
    bool MoveToFar(int position) override;
    unsigned StopGeneration() const override { return m_stopGen.load(); }
    bool MoveInSequence(unsigned generation, int position, bool oneSided) override;
    void Service() override { (void)IsMoving(); }
    void SetMaxTravel(int steps) override { m_maxTravel.store(steps < 0 ? 0 : steps); }
    int  MaxTravel() const override       { return m_maxTravel.load(); }
    MoveRefusal LastRefusalKind() const override { return m_ledger.LastRefusal(); }
    std::string LastRefusal() const override     { return m_ledger.LastRefusalText(); }
    void SetApproachBacklash(int steps) override { m_approach.SetBacklash(steps); }
    void SetApproachDirection(int dir) override  { m_approach.SetDirection(dir); }
    int  ApproachBacklash() const override       { return m_approach.Backlash(); }
    bool MoveRelative(int steps) override;
    bool Stop() override;
    bool IsMoving() const override;
    bool TryGetPosition(int& position) const override;
    int  GetPosition() const override;
    int  GetMaxPosition() const override { return m_info.MaxStep; }
    DeviceIdentity Identity() const override;   // phase 157.3

    void SetReverse(bool reversed) override;
    void SetBacklash(int steps) override;
    int  GetBacklash() const override;

    float GetTemperature() const override;
    int FocuserId() const override { return m_focuserId; }

    // Phase 157.0e (FocuserTrust.h).
    void SetPositionMemory(const std::string& path) override { m_trust.SetPath(path); }
    bool PositionTrusted() const override { return m_trust.Trusted(); }
    std::string TrustProblem() const override { return m_trust.Problem(); }
    int SavedPosition() const override { return m_trust.SavedPosition(); }
    bool AcceptReportedPosition() override;
    bool RestoreSavedPosition() override;
    bool Reconnect() override;

    // Phase 222 (EafLink.h).
    void SetBluetooth(bool on, const std::string& recordPath) override;
    std::string LinkName() const override {
        return m_isOpen ? EafLinkName(m_link.load()) : std::string();
    }
    bool ReturnToUsbIfBack(bool autofocusBusy) override;
    int  BatteryPercent() const override;
    std::string BatteryDetail() const override;

private:
    // Phase 157.0e: open by SDK id, read the position, judge it.
    // Phase 222: on either link; a Bluetooth id is connected, not opened.
    bool OpenId(int id, EafLinkKind kind = EafLinkKind::Usb);
    static std::string SerialOf(int id);
    // Phase 222: the Bluetooth side.
    void CloseLink(int id, EafLinkKind kind);
    void RememberBleName(int id);
    void StartBleWorker();
    void JoinBleWorker();
    std::atomic<EafLinkKind> m_link{EafLinkKind::None};
    bool         m_bleOn = false;
    std::string  m_blePath;
    EafBleRecord m_ble;
    EafBleRetry  m_bleRetry;
    EafUsbReturn m_usbReturn;
    bool         m_bleSaidTrying = false;
    std::mutex   m_bleMx;           // the worker's result
    std::thread  m_bleWorker;
    bool         m_bleRunning = false, m_bleDone = false, m_bleWanted = false;
    EafLinkFound m_bleFound;
    mutable PositionTrust m_trust;
    std::string m_serial;
    int         m_focuserId = -1;
    EAF_INFO    m_info{};
    bool        m_isOpen = false;
    // Phase 139.2: the second leg of a one-sided move.
    mutable ApproachSequencer m_approach;
    // Phase 161.0a: one checked path for every move.
    // relative: a MoveRelative, allowed while the position is untrusted (157.0e).
    bool Command(int position, bool oneSided, bool pastGuard, const unsigned* sequence = nullptr,
                 bool relative = false);
    // Phase 169.1: a new move stops the one in flight and replaces it.
    static constexpr int kReplaceWaitMs = 3000;
    bool ReplaceMoveInFlight(int position);
    // 2026-11-24: the motor's own answer, true only when it says moving.
    bool RawMoving() const;
    std::atomic<int> m_lastReplaced{-1};
public:
    int LastReplacedTarget() const override { return m_lastReplaced.load(); }
    bool ApproachPending() const override { return m_approach.Pending(); }
    std::string LastStopNote() const override { std::lock_guard<std::mutex> nl(m_noteMx); return m_stopNote; }
    mutable std::mutex m_noteMx;
    std::string        m_stopNote;
private:
    // Phase 161.0b: every move, stop, second leg and SDK call, one at a
    // time. Recursive: a move reads the position under it.
    mutable std::recursive_mutex m_cmd;
    std::atomic<unsigned> m_stopGen{0};
    // Debt M5: counted before Stop takes m_cmd, so a replace wait that
    // holds m_cmd sees the STOP and lets it through.
    std::atomic<unsigned> m_stopAsked{0};
    mutable MoveLedger  m_ledger;
    std::atomic<int>    m_maxTravel{kDefaultMaxTravelSteps};
    // The firmware's backlash when opened, put back on Close so other
    // software finds the EAF as it was.
    int         m_fwBacklashAtOpen = -1;
    // Phase 196.1: the move in flight, for its telemetry row at the end.
    struct TelMove { bool active = false; int from = -1, target = -1, leg = -1; long long t0 = 0, steady0 = 0; };
    mutable TelMove m_telMove;
    void TelBegin(int from, int target, int leg) const;
    void TelEnd(int reached, const char* result) const;
    void TelRefused(int from, int target, const std::string& why) const;
};

} // namespace raduk::core

#endif // !RADUK_EMULATOR
