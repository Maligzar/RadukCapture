#pragma once
// ============================================================
// MountEmulator.h — Software emulator for Celestron NexStar mount
// Implements IMount — same interface as ASCOMMount and NexStarMount.
// Simulates RA/DEC drift, slewing, tracking modes, PulseGuide.
// Enabled when RADUK_EMULATOR is defined in CMakeLists.txt.
//
// Phase 52 — closed-loop tracking emulation:
// The emulator models a fixed "sky target" (the planet). The pointing
// error (target − mount) is exposed via GetPointingErrorArcsec(), which
// CameraEmulator uses to render the planet displaced from frame centre.
// Guide pulses move the mount → error shrinks → planet re-centres, so
// the full CentroidTracker correction loop runs closed in emulation.
// Imperfect tracking is simulated by drifting the mount away from the
// target at a configurable rate even while "tracking" is on.
//
// Phase 133.1 -- the NexStar as it measured on 2026-11-07, opt-in with
// RADUK_EMU_NEXSTAR=1 (so the scenarios written for the older model
// keep their behaviour). In this mode:
//   - the axes are azimuth and altitude, always, as on the real fork;
//   - a motion command REPLACES that axis's tracking while it runs,
//     rather than adding to it;
//   - while the hand control tracks, it rewrites a guide-scale
//     variable-rate command with its own within a tick (measured:
//     ~0.1 s; the 100"/s bound below which it applies is inferred);
//   - azimuth is mirrored: direction 0 turns its encoder backwards;
//   - the hand control's tracking is slightly mis-set (16.0 against
//     16.3"/s in azimuth, 5.0 against 5.2 in altitude, as measured), so
//     a planet drifts off with tracking on.
// tests/rate_guide.cpp models the same mount on the bench; this puts it
// under the whole app, so the scenarios gate the guiding fixes indoors.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "ThreadName.h"
#include <windows.h>
#include <string>
#include <cstdio>
#include <cmath>
#include <algorithm>   // std::clamp - header was relying on its includer
#include <thread>
#include <atomic>
#include <mutex>
#include "RigConfig.h"
#include "SkyMath.h"
#include <ctime>
#include <chrono>
#include "IMount.h"
#include "CoreLog.h"
#include "EmuFault.h"   // phase 157.0

namespace raduk::core {

// Note: this class was previously named NexStarMount, colliding with the
// real serial backend's class name (ODR landmine if both headers were ever
// included). It is now only ever referred to as MountEmulator.
class MountEmulator : public IMount {
public:
    MountEmulator()  = default;
    ~MountEmulator() override { Disconnect(); }

    MountEmulator(const MountEmulator&) = delete;
    MountEmulator& operator=(const MountEmulator&) = delete;

    // ── Connection ─────────────────────────────────────────────

    bool Connect(const std::string& comPort, int /*baudRate*/ = 9600) override {
        if (m_connected) return false;
        m_comPort   = comPort + " [EMU]";
        m_connected = true;
        {
            const char* ns = getenv("RADUK_EMU_NEXSTAR");
            m_nexstar = ns && ns[0] == '1';
            m_nsValid = false;
            if (m_nexstar)
                raduk::core::CoreLog("[MountEmulator] NexStar semantics: commands replace tracking, "
                       "azimuth mirrored, tracking mis-set\n");
        }
        // Phase 157.0: RADUK_EMU_FAULT=slew-stuck@T: from T s, a GoTo
        // never arrives (the mount reports it is still slewing).
        m_stuckArmed = ActiveEmuFault("slew-stuck", m_stuck);
        // Phase 208.0: a tube that slips against its encoders (NexStar mode).
        {
            const char* v = getenv("RADUK_EMU_FAULT");
            m_slipFaults.clear();
            for (const auto& f : ParseEmuFaults(v ? v : ""))
                if (f.name == "alt-fall" || f.name == "alt-stick" || f.name == "alt-drift" ||
                    f.name == "gust" || f.name == "alt-step" || f.name == "edge-step") m_slipFaults.push_back(f);
            m_slipAltAs = m_slipAzAs = 0.0; m_slipStepDone = m_slipSnapDone = false;
            m_overshootArmed = ActiveEmuFault("goto-overshoot", m_overshoot);
            const char* kt = getenv("RADUK_EMU_GOTO_KEEPS_TARGET");
            m_keepTarget = kt && kt[0] == '1';
            if (m_overshootArmed) raduk::core::CoreLog("[MountEmulator] goto-overshoot injection armed at t+%.0fs\n", m_overshoot.startSec);
            if (m_keepTarget) raduk::core::CoreLog("[MountEmulator] a GoTo within 2 deg keeps the sky target\n");
            for (const auto& f : m_slipFaults)
                raduk::core::CoreLog("[MountEmulator] %s injection armed at t+%.0fs\n", f.name.c_str(), f.startSec);
        }
        m_connectedAt = std::chrono::steady_clock::now();
        if (m_stuckArmed)
            raduk::core::CoreLog("[MountEmulator] slew-stuck injection armed at t+%.0fs\n", m_stuck.startSec);
        // Start with Jupiter's approximate RA/DEC (good test target)
        m_raHours   = 5.5833;  // ~05h 35m (near Orion)
        m_decDeg    = -5.3833; // ~-05° 23'
        m_tracking  = ALT_AZ;
        // Start the simulation thread
        m_simThread = std::thread(&MountEmulator::SimLoop, this);
        raduk::core::CoreLog("[MountEmulator] Connected on %s — simulating NexStar 8SE\n",
               comPort.c_str());
        return true;
    }

    void Disconnect() override {
        if (!m_connected) return;
        m_connected = false;
        if (m_simThread.joinable()) m_simThread.join();
        raduk::core::CoreLog("[MountEmulator] Disconnected\n");
    }

    bool IsConnected() const override { return m_connected; }

    // ── Position readout ───────────────────────────────────────

    bool GetRADec(double& raHours, double& decDegrees) override {
        if (!m_connected) return false;
        std::lock_guard<std::mutex> lk(m_mutex);
        raHours    = m_raHours;
        decDegrees = m_decDeg;
        return true;
    }

    // Phase 199.0: in NexStar mode the encoders are the motor counts HOME
    // keeps; otherwise there are none and HOME falls back to GetAltAz.
    bool GetAxisPositions(double& azDeg, double& altDeg) override {
        if (!m_connected || !m_nexstar) return false;
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_nsValid) return false;
        azDeg = m_nsAz; altDeg = m_nsAlt;
        return true;
    }

    bool GetAltAz(double& altDegrees, double& azDegrees) override {
        if (!m_connected) return false;
        // Phase 133.1: in NexStar mode the encoders ARE the state, so
        // they are what the mount reports, as the real one does. Going
        // through RA/Dec and back would add the conversion's own error.
        if (m_nexstar) {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_nsValid) { altDegrees = m_nsAlt; azDegrees = m_nsAz; return true; }
        }

        // Phase 67: derive this from the emulated pointing instead of
        // returning constants. Static alt/az made the emulator useless
        // for anything azimuth-dependent -- cord wrap could never
        // accumulate, the ADC readout was always the same, and the sky
        // map's mount marker never moved. A test rig that cannot
        // reproduce a behaviour cannot verify it.
        double raH = 0.0, decD = 0.0;
        { std::lock_guard<std::mutex> lk(m_mutex); raH = m_raHours; decD = m_decDeg; }

        // Shared with the sky map and the cord-wrap predictor (SkyMath.h).
        // This was a local copy; three copies of the same conversion
        // drift, and an emulator that disagrees with the sky map is a
        // test rig that lies.
        RADecToAltAzNow(raH, decD, altDegrees, azDegrees);
        return true;
    }

    // ── GoTo ───────────────────────────────────────────────────

    bool GoToRADec(double raHours, double decDegrees) override {
        if (!m_connected) return false;
        std::lock_guard<std::mutex> lk(m_mutex);
        m_gotoRA  = raHours;
        m_gotoDec = decDegrees;
        m_slewing = true;
        // Phase 208.0: RADUK_EMU_FAULT=goto-overshoot@T: like the hand
        // control's own GoTo, which the owner saw "slewing FAR outside", the
        // slew goes 0.45 deg past in azimuth and 0.25 deg past in altitude,
        // then comes back to its target.
        m_wpActive = false;
        if (m_overshootArmed && m_overshoot.InEffect(
                std::chrono::duration<double>(std::chrono::steady_clock::now() - m_connectedAt).count())) {
            double a = 0, z = 0;
            RADecToAltAzNow(raHours, decDegrees, a, z);
            AltAzToRADecNow(std::clamp(a + 0.25, -5.0, 89.0), std::fmod(z + 0.45 + 360.0, 360.0), m_wpRA, m_wpDec);
            m_wpActive = true;
        }
        raduk::core::CoreLog("[MountEmulator] GoTo RA=%.4f DEC=%.4f%s\n", raHours, decDegrees,
                             m_wpActive ? " (overshooting first)" : "");
        return true;
    }

    bool IsSlewing() override {
        return m_slewing.load();
    }

    void CancelGoTo() override {
        m_slewing = false;
        raduk::core::CoreLog("[MountEmulator] GoTo cancelled\n");
    }

    // ── Safety — NexStarMount compatibility stubs ──────────────
    static constexpr int WATCHDOG_TIMEOUT_MS = 8000;
    void Heartbeat() override {} // no-op — no watchdog in emulator
    void EmergencyStop() { CancelGoTo(); StopSlew(0); StopSlew(1); }
    void EmergencyStopFromCrash() override { EmergencyStop(); }   // debt S5: same name as NexStarMount's

    // ── Phase 52: closed-loop sky model ────────────────────────
    // The "planet" sits at a fixed sky position; CameraEmulator renders it
    // displaced from frame centre by (target − mount pointing).

    void SetSkyTarget(double raHours, double decDeg) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_targetRA  = raHours;
        m_targetDec = decDeg;
    }

    // Simulated tracking imperfection: the mount drifts away from the target
    // at this rate (arcsec/s on each axis) while tracking is ON. Gives the
    // CentroidTracker a real error signal to correct.
    void SetTrackingErrorRate(float raArcsecPerSec, float decArcsecPerSec) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_trackErrRA  = raArcsecPerSec;
        m_trackErrDec = decArcsecPerSec;
    }

    // Pointing error (target − mount) in arcsec. RA error is on-sky
    // (scaled by cos(dec)). Returns false when not connected — the camera
    // then renders the planet centred, matching the old open-loop behavior.
    // Thread-safe: called from CameraEmulator's frame-generator thread.
    bool GetPointingErrorArcsec(float& errRA, float& errDec) {
        if (!m_connected) return false;
        std::lock_guard<std::mutex> lk(m_mutex);
        // Phase 208.0: where the tube points, which a slip moves and the
        // encoders (what the mount reports) do not.
        double ra = m_raHours, dec = m_decDeg;
        if (m_nexstar && m_nsValid && (m_slipAltAs != 0.0 || m_slipAzAs != 0.0)) {
            const double c = std::cos(m_nsAlt * 3.14159265358979 / 180.0);
            AltAzToRADecNow(m_nsAlt - m_slipAltAs / 3600.0,
                            std::fmod(m_nsAz - m_slipAzAs / 3600.0 / (c > 0.05 ? c : 0.05) + 360.0, 360.0), ra, dec);
        }
        double dRA = m_targetRA - ra;
        if (dRA >  12.0) dRA -= 24.0;
        if (dRA < -12.0) dRA += 24.0;
        errRA  = (float)(dRA * 15.0 * 3600.0 * cos(dec * 3.14159265358979 / 180.0));
        errDec = (float)((m_targetDec - dec) * 3600.0);
        return true;
    }

    // ── Tracking ───────────────────────────────────────────────

    bool SetTrackingMode(TrackingMode mode) override {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_tracking = mode;
        raduk::core::CoreLog("[MountEmulator] Tracking: %s\n", TrackingModeName(mode));
        return true;
    }

    TrackingMode GetTrackingMode() override {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_tracking;
    }

    // ── Slewing ────────────────────────────────────────────────

    // Variable rate, so the bench exercises the path the real mount
    // takes. Stored as a signed arcsec/s that supersedes the preset.
    bool SlewVariable(int axis, int direction, double arcsecPerSec) override {
        std::lock_guard<std::mutex> lk(m_mutex);
        const double as = (direction == 0) ? arcsecPerSec : -arcsecPerSec;
        if (axis == 0) { m_slewAsRA  = as; m_slewRateRA  = 0; }
        else           { m_slewAsDec = as; m_slewRateDec = 0; }
        raduk::core::CoreLog("[MountEmulator] SlewVariable axis=%d dir=%d %.2f arcsec/s\n",
               axis, direction, arcsecPerSec);
        return true;
    }
    bool SupportsVariableRate() const override { return true; }
    void DriveAltAzAxes(bool on) override { m_altAzAxes.store(on); }

    bool SlewFixed(int axis, int direction, int rate) override {
        std::lock_guard<std::mutex> lk(m_mutex);
        // A preset supersedes any variable rate on that axis, and the
        // other way round, or the two would fight over one motor.
        if (axis == 0) m_slewAsRA = 0.0; else m_slewAsDec = 0.0;
        // Store active slew command (axis 0=RA/AZM, 1=DEC/ALT)
        // direction 0=positive, 1=negative; rate 0-9
        if (axis == 0) {
            m_slewRateRA  = (direction == 0) ? rate : -rate;
        } else {
            m_slewRateDec = (direction == 0) ? rate : -rate;
        }
        if (rate > 0) {
            raduk::core::CoreLog("[MountEmulator] Slew axis=%d dir=%d rate=%d\n",
                   axis, direction, rate);
        }
        return true;
    }

    void StopSlew(int axis) override {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (axis == 0) { m_slewRateRA  = 0; m_slewAsRA  = 0.0; }
        else           { m_slewRateDec = 0; m_slewAsDec = 0.0; }
        raduk::core::CoreLog("[MountEmulator] Stop axis=%d\n", axis);
    }

    // ── Sync ───────────────────────────────────────────────────

    bool SyncRADec(double raHours, double decDegrees) override {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_raHours = raHours;
        m_decDeg  = decDegrees;
        m_nsValid = false;   // 133.1: the encoders re-seat on the next tick
        raduk::core::CoreLog("[MountEmulator] Sync to RA=%.4f DEC=%.4f\n", raHours, decDegrees);
        return true;
    }

    // ── Info ───────────────────────────────────────────────────

    bool GetVersion(int& major, int& minor) override {
        major = 6; minor = 10;  // Plausible StarSense HC version
        return true;
    }

    // Phase 67: RADUK_EMU_UNALIGNED=1 makes the emulator report itself
    // unaligned, so the whole tracking-blocked path -- the align
    // helper, refused acquisition, the warnings -- can be reproduced
    // without waiting for a cloudless night and an unaligned mount.
    bool IsAligned() override {
        char buf[8] = {};
        if (GetEnvironmentVariableA("RADUK_EMU_UNALIGNED", buf, sizeof(buf)) > 0
            && buf[0] == '1')
            return false;
        return true;
    }


    static std::string FormatDec(double decDegrees) {
        char sign = (decDegrees >= 0) ? '+' : '-';
        double abs_dec = fabs(decDegrees);
        int d = (int)abs_dec;
        int m = (int)((abs_dec - d) * 60.0);
        int s = (int)(((abs_dec - d) * 60.0 - m) * 60.0);
        char buf[32];
        sprintf_s(buf, "%c%02d\xB0 %02d' %02d\"", sign, d, m, s);
        return std::string(buf);
    }

    static const char* TrackingModeName(TrackingMode mode) {
        switch (mode) {
            case OFF:      return "OFF";
            case ALT_AZ:   return "ALT-AZ";
            case EQ_NORTH: return "EQ-NORTH";
            case EQ_SOUTH: return "EQ-SOUTH";
            default:       return "UNKNOWN";
        }
    }

private:
    // Simulation loop — runs at 10 Hz
    // Celestron NexStar fixed slew rates, arcsec/sec.
    //
    // Rates 1-7 are multiples of sidereal and 8-9 are the fast slew
    // rates, so the curve is roughly LOGARITHMIC. The emulator used to
    // interpolate it linearly as rate * (3 deg/s / 9), which made FINE
    // (rate 5) 1.67 deg/s instead of 241 arcsec/s - twenty-five times
    // too fast. A fine nudge threw the planet straight out of frame, so
    // nothing that depends on a SMALL mount move - centroid tracking
    // through a nudge, the motion plot, guide-pulse calibration - could
    // be tested on the bench at all.
    // The table moved to IMount.h, because once a rate can be sent as
    // a number rather than an index the rest of the app needs to know
    // what a rate means too. This forwards rather than keeping a
    // second copy that would drift.
    static double JogArcsecPerSec(int rate) { return JogRateArcsecPerSec(rate); }

    // Handles: sidereal drift, GoTo slewing, manual jog
    void SimLoop() {
        NameThisThread(L"Raduk mount emulator");   // 135.5
        // Degrees per arcsecond per tick (10Hz)
        // Sidereal rate: 15 arcsec/sec = 15/3600 deg/sec = 0.0015 deg/tick at 10Hz
        const double SIDEREAL_DEG_PER_TICK = 15.0 / 3600.0 / 10.0;
        // GoTo slew speed: ~2 deg/sec
        const double GOTO_DEG_PER_TICK = 2.0 / 10.0;

        while (m_connected) {
            {
                std::lock_guard<std::mutex> lk(m_mutex);
                TickSlip();   // phase 208.0

                if (m_slewing && m_stuckArmed && m_stuck.InEffect(
                        std::chrono::duration<double>(std::chrono::steady_clock::now() - m_connectedAt).count())) {
                    // Phase 157.0: stuck. Still slewing, going nowhere.
                } else if (m_slewing) {
                    m_nsValid = false;   // 133.1: re-read the axes after a GoTo
                    // GoTo: move toward target (208.0: by the overshoot first)
                    const double aimRA = m_wpActive ? m_wpRA : m_gotoRA, aimDec = m_wpActive ? m_wpDec : m_gotoDec;
                    double dRA  = aimRA  - m_raHours;
                    double dDec = aimDec - m_decDeg;
                    // Wrap RA difference
                    if (dRA >  12.0) dRA -= 24.0;
                    if (dRA < -12.0) dRA += 24.0;
                    // Convert RA target delta to degrees for comparison
                    double dRADeg = dRA * 15.0;
                    double dist = sqrt(dRADeg * dRADeg + dDec * dDec);

                    if (dist < 0.01 && m_wpActive) {
                        m_wpActive = false;   // 208.0: past it; now back to the target
                    } else if (dist < 0.01) {
                        // Arrived. Phase 52: the object slewed to IS the sky
                        // target, and the mount lands with a realistic GoTo
                        // pointing error (~45"/25") so acquisition starts with
                        // the planet off-centre and Centering has real work.
                        m_raHours   = m_gotoRA - (45.0 / 3600.0 / 15.0);
                        m_decDeg    = m_gotoDec - (25.0 / 3600.0);
                        // Phase 208.0: RADUK_EMU_GOTO_KEEPS_TARGET=1 keeps the sky
                        // target through a GoTo within 2 deg of it (LOCATE's and
                        // CHASE's steps search round the planet; they do not move it).
                        double tdRA = (m_gotoRA - m_targetRA) * 15.0;
                        if (tdRA > 180.0) tdRA -= 360.0; else if (tdRA < -180.0) tdRA += 360.0;
                        const bool nearTarget = std::hypot(tdRA * std::cos(m_decDeg * 3.14159265358979 / 180.0),
                                                     m_gotoDec - m_targetDec) < 2.0;
                        if (!(m_keepTarget && nearTarget)) {
                            m_targetRA  = m_gotoRA;
                            m_targetDec = m_gotoDec;
                        }
                        m_slewing = false;
                        raduk::core::CoreLog("[MountEmulator] GoTo complete (sim pointing error 45\"/25\")\n");
                    } else {
                        // Along the axes, as the real fork slews: both
                        // move at once, each at most GOTO_DEG_PER_TICK.
                        // A straight line in RA and Dec could swing a
                        // long slew under the horizon, which a real
                        // alt-az mount never does: its altitude runs
                        // from one end to the other and no lower.
                        double alt = 0.0, az = 0.0, gAlt = 0.0, gAz = 0.0;
                        RADecToAltAzNow(m_raHours, m_decDeg, alt, az);
                        // 2026-12-24: toward the waypoint while overshooting. It
                        // stepped toward the target while arrival was judged at
                        // the waypoint, so an overshooting GoTo never arrived
                        // (locate-crossing failed so on every run).
                        RADecToAltAzNow(aimRA, aimDec, gAlt, gAz);
                        const double dAz  = ShortestTurnDeg(az, gAz);
                        const double dAlt = gAlt - alt;
                        auto stepOf = [&](double d) {
                            return d > GOTO_DEG_PER_TICK ? GOTO_DEG_PER_TICK
                                 : (d < -GOTO_DEG_PER_TICK ? -GOTO_DEG_PER_TICK : d);
                        };
                        AltAzToRADecNow(alt + stepOf(dAlt), az + stepOf(dAz),
                                        m_raHours, m_decDeg);
                    }
                } else if (m_nexstar) {
                    TickNexStar();
                } else {
                    // Sidereal drift when tracking is OFF
                    // Phase 116: while a pass is flown the axes are azimuth
                    // and altitude, as they are on the real fork. Everything
                    // else here treats them as RA and Dec.
                    const bool altAzDrive = m_altAzAxes.load();
                    if (altAzDrive) {
                        double alt = 0.0, az = 0.0;
                        RADecToAltAzNow(m_raHours, m_decDeg, alt, az);
                        az  += m_slewAsRA  * 0.1 / 3600.0;
                        alt += m_slewAsDec * 0.1 / 3600.0;
                        AltAzToRADecNow(alt, az, m_raHours, m_decDeg);
                    } else if (m_tracking == OFF) {
                        m_raHours -= SIDEREAL_DEG_PER_TICK / 15.0;
                    } else {
                        // Phase 52: tracking ON = mount compensates, but not
                        // perfectly — drift away from the target at the
                        // configured rate so the guide loop has work to do.
                        m_raHours -= (m_trackErrRA  / 3600.0 / 15.0) * 0.1; // per 100ms tick
                        m_decDeg  -= (m_trackErrDec / 3600.0)        * 0.1;
                    }

                    // Manual jog, on the real rate curve. 0.1 = one 10Hz
                    // tick; sign comes from the stored signed rate.
                    // A variable rate, when one is set, otherwise the
                    // preset. Both already carry their sign.
                    if (altAzDrive) {
                        // Done above.
                    } else if (m_slewAsRA != 0.0) {
                        m_raHours += ((m_slewAsRA * 0.1) / 3600.0) / 15.0;
                    } else if (m_slewRateRA != 0) {
                        // MAGNITUDE into the table, sign applied after.
                        // m_slewRateRA is signed -- negative is
                        // direction 1 -- and JogRateArcsecPerSec takes a
                        // PRESET INDEX, clamping anything below 0 to
                        // kRate[0], which is "stopped". Passing the
                        // signed value straight in meant every westward
                        // and southward jog looked up 0 arcsec/s and the
                        // emulated mount sat still.
                        const int rateRA = (m_slewRateRA < 0) ? -m_slewRateRA
                                                              : m_slewRateRA;
                        double as = JogArcsecPerSec(rateRA) * 0.1;
                        if (m_slewRateRA < 0) as = -as;
                        m_raHours += (as / 3600.0) / 15.0;
                    }
                    if (altAzDrive) {
                        // Done above.
                    } else if (m_slewAsDec != 0.0) {
                        m_decDeg += (m_slewAsDec * 0.1) / 3600.0;
                    } else if (m_slewRateDec != 0) {
                        // Magnitude in, sign after -- see the RA case.
                        const int rateDec = (m_slewRateDec < 0) ? -m_slewRateDec
                                                                : m_slewRateDec;
                        double as = JogArcsecPerSec(rateDec) * 0.1;
                        if (m_slewRateDec < 0) as = -as;
                        m_decDeg += as / 3600.0;
                    }
                }

                // Wrap RA to 0-24
                while (m_raHours <  0.0) m_raHours += 24.0;
                while (m_raHours >= 24.0) m_raHours -= 24.0;
                // Clamp DEC to ±90
                m_decDeg = std::clamp(m_decDeg, -90.0, 90.0);
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    // ── Phase 133.1: one 0.1 s tick of the measured NexStar ───
    //
    // The mount's state is its two encoders. Where the sky point it was
    // on has moved to since the last tick is what perfect tracking would
    // do; the hand control does a little less of it, a command replaces
    // it, and with tracking off the axis stands still while the sky
    // turns. Called with m_mutex held.
    static constexpr double kNsTrackAz  = 16.0 / 16.3;
    static constexpr double kNsTrackAlt =  5.0 /  5.2;
    static constexpr double kNsOverwriteBelowAs = 100.0;
    void TickNexStar() {
        // Where the sky point the mount was on has moved to since the last
        // tick, measured against that point's own reading at the last
        // tick: the RA/Dec <-> alt/az round trip is not exact, and taking
        // both readings through the same conversion cancels its error.
        double alt = 0.0, az = 0.0;
        RADecToAltAzNow(m_raHours, m_decDeg, alt, az);
        if (!m_nsValid) {
            m_nsAlt = alt; m_nsAz = az; m_nsRefAlt = alt; m_nsRefAz = az;
            m_nsValid = true;
            return;
        }
        const bool tracking = (m_tracking != OFF);
        // The hand control's tracking overwrites a guide-scale variable
        // rate. Measured for an altitude command at guide rates; jogs at
        // hundreds of arcsec/s worked that night, so the bound of
        // 100"/s is inferred, not measured. tests/rate_guide.cpp's bench
        // mount clears both axes, and so does this.
        if (tracking) {
            bool over = false;
            if (m_slewAsRA  != 0.0 && std::fabs(m_slewAsRA)  < kNsOverwriteBelowAs) { m_slewAsRA  = 0.0; over = true; }
            if (m_slewAsDec != 0.0 && std::fabs(m_slewAsDec) < kNsOverwriteBelowAs) { m_slewAsDec = 0.0; over = true; }
            if (over) raduk::core::CoreLog("[MountEmulator] hand control tracking overwrote a variable rate\n");
        }
        auto commanded = [](double as, int preset) {
            if (as != 0.0) return as;
            if (preset == 0) return 0.0;
            const double r = JogArcsecPerSec(preset < 0 ? -preset : preset);
            return preset < 0 ? -r : r;
        };
        const double cAz  = commanded(m_slewAsRA,  m_slewRateRA);
        const double cAlt = commanded(m_slewAsDec, m_slewRateDec);
        const double trkAz  = ShortestTurnDeg(m_nsRefAz, az) * kNsTrackAz;
        const double trkAlt = (alt - m_nsRefAlt) * kNsTrackAlt;
        const double dAz  = (cAz  != 0.0) ? -cAz * 0.1 / 3600.0      // mirrored
                          : (tracking ? trkAz : 0.0);
        const double dAlt = (cAlt != 0.0) ?  cAlt * 0.1 / 3600.0
                          : (tracking ? trkAlt : 0.0);
        m_nsAz  = std::fmod(m_nsAz + dAz + 360.0, 360.0);
        m_nsAlt = std::clamp(m_nsAlt + dAlt, -5.0, 90.0);
        AltAzToRADecNow(m_nsAlt, m_nsAz, m_raHours, m_decDeg);
        RADecToAltAzNow(m_raHours, m_decDeg, m_nsRefAlt, m_nsRefAz);
    }

    // ── Phase 208.0: a tube that slips against its encoders ─────
    //
    // RADUK_EMU_FAULT faults, for CHASE and LOCATE's scenarios, NexStar
    // mode only. The slip is how far the tube is from where the encoders
    // say: on-sky arcseconds, the tube = the encoders minus the slip, so a
    // GoTo afterwards misses by it, as on 2026-12-19.
    //   alt-fall@T[+D]  2026-12-19 20:32: the altitude axis runs away, ~1 to
    //                   57 "/s over D s (9), then slows over ~3 s
    //   alt-stick@T     20:15 and 20:19: a 20 s wind-up, then a 120" snap in 0.4 s
    //   alt-drift@T     a steady slip, 1.0 "/s altitude and 0.7 "/s azimuth
    //   gust@T[+D]      100" in azimuth in 0.5 s, back after D s (for ever: stays)
    //   alt-step@T      0.4 deg at once, as the night's slips had added up to
    //   edge-step@T     phase 208.2: 300" azimuth and 150" altitude at once, so
    //                   a GoTo lands the planet near the frame's edge
    // Called every 0.1 s with m_mutex held.
    void TickSlip() {
        if (m_slipFaults.empty()) return;
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_connectedAt).count();
        const double dt = 0.1;
        double gustAz = 0.0; bool gust = false;
        for (const auto& f : m_slipFaults) {
            if (t < f.startSec) continue;
            const double u = t - f.startSec;
            if (f.name == "alt-fall") {
                const double D = f.durationSec > 0 ? f.durationSec : 9.0;
                const double k = std::log(57.0) / D;
                const double v = u < D ? std::exp(k * u) : 57.0 * std::exp(-(u - D) / 3.0);
                if (v > 0.05) m_slipAltAs += v * dt;
            } else if (f.name == "alt-stick") {
                if (u < 20.0) m_slipAltAs -= 0.8 * dt;
                else if (u < 20.4) m_slipAltAs += 120.0 / 0.4 * dt;
            } else if (f.name == "alt-drift") {
                if (f.InEffect(t)) { m_slipAltAs += 1.0 * dt; m_slipAzAs += 0.7 * dt; }
            } else if (f.name == "gust") {
                gust = true;
                const double hold = f.durationSec > 0 ? f.durationSec : 1e18;
                gustAz = u < 0.5 ? 200.0 * u : u < 0.5 + hold ? 100.0 : u < 1.5 + hold ? 100.0 * (1.5 + hold - u) : 0.0;
            } else if (f.name == "alt-step" && !m_slipStepDone) {
                m_slipAltAs += 0.4 * 3600.0; m_slipStepDone = true;
            } else if (f.name == "edge-step" && !m_slipStepDone) {
                m_slipAzAs += 300.0; m_slipAltAs += 150.0; m_slipStepDone = true;
            }
        }
        if (gust) m_slipAzAs = gustAz;
    }

    // ── IMount new methods ───────────────────────────────────
    const std::string& ConnectionId() const override { return m_comPort; }

    bool PulseGuide(GuideDirection dir, int durationMs) override {
        // Emulator: simulate a guide pulse by nudging position
        if (!m_connected) return false;
        std::lock_guard<std::mutex> lk(m_mutex);
        // Phase 127, found by a scenario. This nudged RA and Dec at 15"/s,
        // but the real 8SE's PulseGuide (NexStarMount) is a fixed-rate
        // slew of the azimuth or altitude motor at guide rate 1. So the
        // emulator measured a guide rate of 3.8"/s against 7.5, its RA
        // response shrank with cos(dec) where the real azimuth response
        // shrinks with cos(alt), and image-only tracking, which converts
        // pulses into azimuth and altitude, drove a star at dec +74 out
        // of the frame. Now the axes and the rate are the real ones.
        const double nudgeDeg = (durationMs / 1000.0) *
                                RigConfig::Get().guideRateArcsecPerSec / 3600.0;
        double alt = 0.0, az = 0.0;
        RADecToAltAzNow(m_raHours, m_decDeg, alt, az);
        switch (dir) {
            case GuideDirection::North: alt += nudgeDeg; break;
            case GuideDirection::South: alt -= nudgeDeg; break;
            case GuideDirection::East:  az  += nudgeDeg; break;
            case GuideDirection::West:  az  -= nudgeDeg; break;
        }
        AltAzToRADecNow(alt, az, m_raHours, m_decDeg);
        raduk::core::CoreLog("[MountEmulator] PulseGuide dir=%d %dms\n", (int)dir, durationMs);
        return true;
    }

    bool IsPulseGuiding() override { return false; } // emulator: instantaneous

    bool        m_connected = false;
    // Phase 157.0: fault injection.
    bool        m_stuckArmed = false;
    EmuFault    m_stuck;
    std::vector<EmuFault> m_slipFaults;   // phase 208.0
    double      m_slipAltAs = 0.0, m_slipAzAs = 0.0;
    bool        m_slipStepDone = false, m_slipSnapDone = false;
    bool        m_overshootArmed = false, m_wpActive = false, m_keepTarget = false;
    EmuFault    m_overshoot;
    double      m_wpRA = 0.0, m_wpDec = 0.0;
    std::chrono::steady_clock::time_point m_connectedAt{};
    std::string m_comPort;

    // Position (protected by m_mutex)
    double      m_raHours  = 5.5833;
    double      m_decDeg   = -5.3833;
    TrackingMode m_tracking = ALT_AZ;
    std::atomic<bool> m_altAzAxes{false};

    // Phase 133.1: the measured NexStar (RADUK_EMU_NEXSTAR=1).
    bool        m_nexstar = false;
    bool        m_nsValid = false;
    double      m_nsAlt   = 0.0;   // encoder, degrees
    double      m_nsAz    = 0.0;
    double      m_nsRefAlt = 0.0;  // the pointed sky point, read at the last tick
    double      m_nsRefAz  = 0.0;

    // GoTo state
    double      m_gotoRA  = 0.0;
    double      m_gotoDec = 0.0;
    std::atomic<bool> m_slewing{false};

    // Phase 52: sky target ("the planet") + simulated tracking error rate.
    // Defaults match the connect position so the loop starts near-centred.
    double      m_targetRA    = 5.5833;
    double      m_targetDec   = -5.3833;
    float       m_trackErrRA  = 0.3f;   // arcsec/s
    float       m_trackErrDec = 0.1f;   // arcsec/s

    // Active jog rates (-9 to +9, 0=stopped)
    double      m_slewAsRA    = 0.0;   // variable rate, arcsec/s, signed
    double      m_slewAsDec   = 0.0;
    int         m_slewRateRA  = 0;
    int         m_slewRateDec = 0;

    std::mutex  m_mutex;
    std::thread m_simThread;
};

} // namespace raduk::core
