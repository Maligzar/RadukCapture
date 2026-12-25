#pragma once
// ============================================================
// IFocuser.h - Abstract focuser interface for RadukCapture
//
// Both the ZWO EAF wrapper and the emulator implement this.
//
// Until P5.2 there was no interface here and none was needed,
// because there was no choice to express: EAFEmulator.h defines a
// class literally named EAFFocuser, and DeviceFactory.h includes
// exactly one of the two headers. The emulator impersonates the
// hardware class by name collision, which works, costs nothing
// at runtime, and has two consequences worth being explicit
// about.
//
// The first is that a second focuser brand cannot be added at
// all. Not "is awkward to add": there is nowhere to put it.
//
// The second is subtler and is the reason this interface earns
// its place today, before any second brand exists. Nothing
// checked that the two classes agreed. They are compiled on
// different days by different build configurations and never in
// the same translation unit, so a signature could drift on one
// side and only the other configuration would notice, at the
// worst possible moment. Both now inherit this, so the compiler
// checks the agreement on every build of either.
//
// What is deliberately NOT here:
//
//   GetCount() stays static on both classes. It answers "how
//   many of these exist" before any instance does, which is not
//   a question an instance can be asked, and C++ has no virtual
//   statics. DeviceFactory still picks which GetCount() is
//   compiled.
//
//   The emulator's extras are not promoted. A caller that wants
//   them knows it has an emulator.
// ============================================================

#include <string>
#include "DeviceIdentity.h"
#include "FocuserGuard.h"
#include "FocuserTrust.h"

namespace raduk::core {

class IFocuser {
public:
    virtual ~IFocuser() = default;

    // ── Connection ─────────────────────────────────────────────
    virtual bool Open(int index) = 0;
    virtual void Close() = 0;
    virtual bool IsOpen() const = 0;

    // ── Motion ─────────────────────────────────────────────────
    // MoveTo is absolute, MoveRelative is signed steps. Both
    // return whether the command was accepted, not whether the
    // move finished: IsMoving() answers that.
    virtual bool MoveTo(int position) = 0;
    virtual bool MoveRelative(int steps) = 0;
    virtual bool Stop() = 0;
    virtual bool IsMoving() const = 0;
    // Phase 139.2: MoveTo and MoveRelative end every move travelling
    // outward (rising numbers) by at least the approach backlash, so a
    // step number is one focus position however it was reached; a move
    // that would end inward goes past and comes back, and IsMoving()
    // stays true until the second leg is done. MoveToDirect is one leg,
    // for autofocus's sweep, which measures both directions on purpose.
    virtual bool MoveToDirect(int position) = 0;
    // Phase 161.0a: no move starts from a position that could not be
    // read, goes outside the focuser's range, or travels further than
    // the guard (rig.ini FocuserMaxTravelSteps; 0: off) in one command.
    // A refused move returns false and LastRefusal() says why.
    // MoveToFar is MoveTo with the travel guard overridden, for a caller
    // that has asked the operator twice. MoveRelative adds to the
    // commanded target while a move is in flight.
    virtual bool MoveToFar(int position) = 0;
    // Phase 161.0b: stop wins. Stop() advances the stop generation, under
    // the lock every move takes. A caller making a sequence of moves
    // (autofocus) takes StopGeneration() when it starts and passes it
    // with each move; once any Stop() has returned, a move carrying the
    // older generation is refused (MoveRefusal::Stopped) and the motor
    // does not turn. oneSided: as MoveTo, else one leg as MoveToDirect.
    // The travel guard is the caller's here: autofocus holds every
    // target within the guard of where its sweep STARTED, which is the
    // bound that matters, so a hop across that span is not refused.
    virtual unsigned StopGeneration() const = 0;
    virtual bool MoveInSequence(unsigned generation, int position, bool oneSided) = 0;
    // Commands the second leg of a one-sided move once the first is
    // done, and notices a move that stopped short. IsMoving() does the
    // same on the way to its answer; the app also calls this from its
    // 500 ms tick, so a move's second half never waits on a question.
    virtual void Service() = 0;
    virtual void SetMaxTravel(int steps) = 0;
    virtual int  MaxTravel() const = 0;
    virtual MoveRefusal LastRefusalKind() const = 0;
    virtual std::string LastRefusal() const = 0;
    virtual void SetApproachBacklash(int steps) = 0;   // 0: off
    virtual int  ApproachBacklash() const = 0;
    // Phase 145.4: which way that final travel goes, +1 outward (rising
    // numbers, the default) or -1 inward (rig.ini FocuserFinalDirection).
    virtual void SetApproachDirection(int dir) = 0;

    // ── Readout ────────────────────────────────────────────────
    // Phase 161.0a: TryGetPosition is false when the read failed.
    // GetPosition never invents a number: after a failed read it returns
    // the last good one. Anything that MOVES from a position, or saves
    // one, uses TryGetPosition.
    virtual bool  TryGetPosition(int& position) const = 0;
    virtual int   GetPosition() const = 0;
    virtual int   GetMaxPosition() const = 0;
    virtual float GetTemperature() const = 0;

    // ── Configuration ──────────────────────────────────────────
    virtual void SetReverse(bool reversed) = 0;
    virtual void SetBacklash(int steps) = 0;   // the EAF firmware's own
    virtual int  GetBacklash() const = 0;       // compensation, 0-255

    // ── Identity ───────────────────────────────────────────────
    virtual int FocuserId() const = 0;
    // Phase 157.3: model, firmware, SDK and serial (DeviceIdentity.h).
    virtual DeviceIdentity Identity() const { return {}; }

    // ── Phase 157.0e: is the number the focuser reports the one it had? ──
    // The record of the last position (FocuserTrust.h), set before Open.
    // Empty: no record, always trusted. Defaults here so a test's fake
    // focuser need not care.
    virtual void SetPositionMemory(const std::string& /*path*/) {}
    // False after an open whose number disagreed with the record. Until
    // the owner answers, every absolute move (GO TO, a profile's
    // position, autofocus, a refocus) is refused (MoveRefusal::Untrusted);
    // a relative step still works.
    virtual bool PositionTrusted() const { return true; }
    // Empty while trusted; else both numbers and what to do.
    virtual std::string TrustProblem() const { return {}; }
    // The number saved when it was last used, -1 if none (for Dash's card).
    virtual int SavedPosition() const { return -1; }
    // The owner: the focuser's number is right. Records it. No motion.
    virtual bool AcceptReportedPosition() { return true; }
    // The owner: put the saved number back (EAFResetPostion). No motion.
    virtual bool RestoreSavedPosition() { return false; }
    // After an unplug: close, find the same focuser (by serial), open it,
    // and judge its number as on any open. Never moves anything.
    virtual bool Reconnect() { return false; }
    // ── Phase 222: Bluetooth while the cable is out (EafLink.h) ──
    // On: when the USB link is lost, Reconnect tries USB and then the
    // EAF's Bluetooth, by the name remembered in recordPath. Set before
    // Open, so the name is read and saved when it opens on USB.
    virtual void SetBluetooth(bool /*on*/, const std::string& /*recordPath*/) {}
    // "USB", "Bluetooth", or empty when not open (or not an EAF).
    virtual std::string LinkName() const { return {}; }
    // On Bluetooth: true when the cable was back and the link moved to USB
    // just now. Never while moving or autofocus runs; never moves anything.
    virtual bool ReturnToUsbIfBack(bool /*autofocusBusy*/) { return false; }
    // The EAF's battery, percent; -1 when it has none or does not say.
    virtual int BatteryPercent() const { return -1; }
    // Every battery field the EAF gives, as it gives them, for the log;
    // empty when there is no reading.
    virtual std::string BatteryDetail() const { return {}; }
    // Phase 169.1: when the last move command stopped a move in flight and
    // replaced it, that move's target; -1 when it replaced none.
    virtual int LastReplacedTarget() const { return -1; }
    // 2026-12-06: a one-sided move's second leg is still to come.
    virtual bool ApproachPending() const { return false; }
    // What the last Stop() said: where it left the focuser and whether it
    // cancelled a return leg. Empty before the first stop.
    virtual std::string LastStopNote() const { return {}; }
};

} // namespace raduk::core
