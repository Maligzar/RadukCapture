#pragma once
// ============================================================
//  RigCheckController -- phase 200.0: RIG CHECK, carried out
//
//  core/RigCheck.h decides (the envelope, the arm, the catalog, the
//  results). This carries the checks out the way SkyRunController carries
//  out a sky run: one Tick from the app's loop, every device reached
//  through a hook, so a whole rig check runs headless in
//  tests/rig_check.cpp against a simulated camera, EAF and mount, on the
//  emulator build as the dry run, and on the gear with the owner there.
//
//  What a run looks like:
//    ARM     the person says they are at the scope (ten minutes)
//    Start   refused unless armed and at least one device answers; a
//            check whose device does not answer is not-available
//    Run     rig-camera (moves nothing), rig-eaf, rig-mount, in that order
//    Watch   every tick: the check's time limit, the mount's position
//            against the 2 degree cap, a mount that stops answering
//    End     results through writeResults; the arm is cleared
//
//  How a device is left (the owner's choice 3):
//    pass or fail   each device goes back where the check found it: the
//                   camera's exposure, gain and box; the EAF to its start;
//                   the mount by at most one short jog per axis, toward
//                   the start only, and only once the check has learned
//                   which way each axis turns
//    STOP or Esc    every motion is stopped where it is and nothing moves
//                   again; results say "where it stopped"
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include "../core/RigCheck.h"

namespace raduk::app {

namespace rc = raduk::core::rigcheck;

// A finished recording, as the camera check reads it.
struct RigRecording {
    bool        ok = false;          // it ran its length and stopped normally
    uint64_t    frames = 0;
    uint64_t    unexplained = 0;     // missing frames nobody accounts for
    std::string file, why;
};

struct RigCheckHooks {
    std::function<unsigned()>                         devices;          // rc::Device bits that answer
    // The camera.
    std::function<std::string()>                      cameraIdentity;   // "ZWO ASI678MC; firmware ...", "" none
    std::function<uint64_t()>                         framesSeen;       // frames the app has received
    std::function<bool(int us)>                       setExposureUs;
    std::function<long()>                             exposureUs;
    std::function<bool(long gain)>                    setGain;
    std::function<long()>                             gain;
    std::function<void(long& lo, long& hi)>           gainRange;
    std::function<void()>                             saveCamera;
    std::function<void()>                             restoreCamera;
    std::function<void(int& w, int& h)>               sensorSize;
    std::function<void(int& w, int& h)>               boxNow;
    std::function<bool(int w, int h)>                 setBox;
    std::function<bool(double sec, std::string& why)> startRecording;
    std::function<bool()>                             recording;
    std::function<void()>                             stopRecording;
    std::function<void(int& seq, RigRecording& out)>  lastRecording;    // seq rises once per finished recording
    std::function<double()>                           cameraTempC;      // NaN: none
    // The EAF.
    std::function<std::string()>                      focuserIdentity;
    std::function<int()>                              focuserPos;
    std::function<int()>                              focuserRangeMax;  // the focuser's own last step; 0: not known
    std::function<int()>                              focuserGuard;     // steps one command may travel (FocuserMaxTravelSteps); 0: off
    std::function<bool(int target, std::string& why)> moveFocuser;      // GO TO's path: the guard and the trust check
    std::function<bool()>                             focuserMoving;
    std::function<void()>                             stopFocuser;
    std::function<bool()>                             focuserTrusted;
    // The mount.
    std::function<std::string()>                      mountIdentity;    // version and connection
    std::function<std::string()>                      handControlWarning;
    std::function<std::string()>                      trackingMode;
    // The latest position, read off the render loop: azimuth and altitude
    // in the motor controllers' frame where the mount has it. seq rises
    // once per read; false: no reading.
    std::function<bool(double& az, double& alt, unsigned& seq)> axisRead;
    std::function<bool(int axis, int dir, int preset)> jog;             // axis 0 azimuth, 1 altitude; dir +1 or -1
    std::function<void()>                             stopAxes;         // both axes, and wait for the stops to go out
    std::function<double(int preset)>                 degPerSec;        // the jog's rate
    std::function<bool()>                             cordWrapOver;     // the cable wrap is over its limit
    // Reporting.
    std::function<void(const std::string&)>           log;              // a [RIGCHECK] line
    std::function<void(const std::string& json)>      writeResults;
};

class RigCheckController {
public:
    enum class Phase { Idle, Refused, Running, Done };

    static constexpr int kExposuresUs[3] = {1000, 10000, 100000};
    static constexpr uint64_t kMinFrames = 3;   // frames that must arrive at each setting

    explicit RigCheckController(rc::Envelope env = {}) : m_env(env) {}
    void SetHooks(RigCheckHooks h) { m_h = std::move(h); }
    const rc::Envelope& Env() const { return m_env; }

    // ── The arm ──────────────────────────────────────────────
    void Arm(double now) { m_arm.Set(now); Log("ARMED: the operator is at the scope (10 minutes)"); }
    void Disarm() { m_arm.Clear(); }
    bool Armed(double now) const { return m_arm.Armed(now, m_env.armSec); }
    double ArmLeftSec(double now) const { return m_arm.LeftSec(now, m_env.armSec); }

    // Starts the checks given, in the catalog's order. False, with every
    // reason in Refusals(), when not armed or nothing can run.
    bool Start(const std::vector<std::string>& ids, bool emulator, const std::string& stamp, const std::string& night,
               const std::string& appVersion, const rc::Counts& sort, double now) {
        m_refusals.clear();
        if (m_phase == Phase::Running) { m_refusals.push_back("a rig check is already running"); return false; }
        if (!Armed(now)) m_refusals.push_back("not armed: press ARM once you are at the scope and the area is clear");
        const unsigned dev = m_h.devices ? m_h.devices() : 0;
        m_entries.clear();
        bool any = false;
        for (const auto& t : rc::Catalog()) {
            if (std::find(ids.begin(), ids.end(), t.id) == ids.end()) continue;
            rc::Entry e;
            e.id = t.id;
            if ((t.devices & dev) != t.devices) {
                e.status = rc::Status::NotAvailable;
                e.detail = std::string("needs the ") + (t.devices == rc::kCamera ? "camera" : t.devices == rc::kFocuser ? "focuser" : "mount") +
                           ", which does not answer";
            } else any = true;
            m_entries.push_back(e);
        }
        if (m_entries.empty()) m_refusals.push_back("no rig check by that name");
        else if (!any) m_refusals.push_back("none of the devices these checks need answers");
        if (!m_refusals.empty()) {
            m_phase = Phase::Refused;
            std::string all;
            for (const auto& r : m_refusals) all += (all.empty() ? "" : "; ") + r;
            Log("refused: " + all);
            return false;
        }
        m_info = rc::RunInfo{};
        m_info.stamp = stamp; m_info.night = night; m_info.appVersion = appVersion;
        m_info.emulator = emulator; m_info.sort = sort;
        m_cur = -1;
        m_phase = Phase::Running;
        Log(std::string("started") + (emulator ? " on the emulator (a dry run)" : " on the gear") + ": " +
            std::to_string(m_entries.size()) + " checks");
        NextEntry(now);
        return true;
    }

    // STOP (the window's button, Esc, the mount window's STOP): every
    // motion stops where it is and nothing moves again (the owner's
    // choice 3). The camera's settings go back, since that moves nothing.
    void Stop(const std::string& why, double now) {
        if (m_phase != Phase::Running) return;
        HaltAll();
        if (m_camSaved && m_h.restoreCamera) m_h.restoreCamera();
        m_camSaved = false;
        if (rc::Entry* e = Cur()) {
            if (e->id == "rig-camera") RestoreBox();
            e->status = rc::Status::Stopped;
            e->detail = why + (m_stepText.empty() ? std::string() : " during: " + m_stepText);
            e->returned = e->id == "rig-camera" ? "settings put back" : "where it stopped";
            e->endSec = now;
        }
        for (auto& e : m_entries) if (e.status == rc::Status::Pending) { e.status = rc::Status::NotReached; e.detail = "the run was stopped"; }
        End(why, now);
    }

    void Tick(double now) {
        if (m_phase != Phase::Running) return;
        rc::Entry* e = Cur();
        if (!e) { End("the end of the list", now); return; }
        const rc::Test* t = rc::FindTest(e->id);
        if (t && !m_returning && now - e->startSec > t->budgetSec) {
            Fail("over its time limit of " + std::to_string(t->budgetSec) + " s", now);
            return;
        }
        if (e->id == "rig-camera") StepCamera(now);
        else if (e->id == "rig-eaf") StepEaf(now);
        else if (e->id == "rig-mount") StepMount(now);
    }

    Phase phase() const { return m_phase; }
    const std::vector<std::string>& Refusals() const { return m_refusals; }
    const std::vector<rc::Entry>& Entries() const { return m_entries; }
    std::string StepText() const { return m_stepText; }
    std::string StopReason() const { return m_info.stopReason; }
    bool Emulator() const { return m_info.emulator; }

private:
    // ── Running the list ─────────────────────────────────────
    rc::Entry* Cur() { return m_cur >= 0 && m_cur < (int)m_entries.size() ? &m_entries[(size_t)m_cur] : nullptr; }

    void NextEntry(double now) {
        for (;;) {
            m_cur++;
            rc::Entry* e = Cur();
            if (!e) { End("the end of the list", now); return; }
            if (e->status != rc::Status::Pending) continue;
            e->status = rc::Status::Running;
            e->startSec = now;
            m_step = 0; m_stepStart = now; m_returning = false; m_failDetail.clear();
            Log("check " + e->id);
            return;
        }
    }

    void End(const std::string& why, double now) {
        (void)now;
        m_info.stopReason = why;
        m_phase = Phase::Done;
        m_arm.Clear();
        m_stepText.clear();
        Log("done: " + why);
        if (m_h.writeResults) m_h.writeResults(rc::ResultsJson(m_info, m_entries));
    }

    void Finish(double now) {
        rc::Entry* e = Cur();
        if (!e) return;
        bool failed = !m_failDetail.empty();
        for (const auto& c : e->checks) if (c.status == rc::Status::Failed) failed = true;
        e->status = failed ? rc::Status::Failed : rc::Status::Passed;
        if (e->detail.empty()) e->detail = failed ? m_failDetail : "every check passed";
        e->endSec = now;
        Log("check " + e->id + ": " + rc::StatusText(e->status) + (e->detail.empty() ? "" : " (" + e->detail + ")") +
            (e->returned.empty() ? "" : "; devices left " + e->returned));
        NextEntry(now);
    }

    // A failure that ends the check: motion stops, then the device goes
    // back to its start where that is safe, then the next check.
    void Fail(const std::string& why, double now) {
        rc::Entry* e = Cur();
        if (!e) return;
        if (m_failDetail.empty()) m_failDetail = why;
        if (e->detail.empty()) e->detail = why;
        Log("check " + e->id + " failed: " + why);
        if (e->id == "rig-camera") { CameraCleanUp(); Finish(now); return; }
        if (m_returning) { e->returned = "where it stopped"; Finish(now); return; }   // the return itself failed
        if (e->id == "rig-eaf") { BeginEafReturn(now); return; }
        if (e->id == "rig-mount") { m_h.stopAxes ? m_h.stopAxes() : void(); BeginMountReturn(now); return; }
        Finish(now);
    }

    void Check(const std::string& name, rc::Status st, const std::string& detail = "") {
        if (rc::Entry* e = Cur()) {
            for (auto& c : e->checks) if (c.name == name) { c.status = st; c.detail = detail; return; }
            e->checks.push_back({name, st, detail});
        }
    }
    void Read(const std::string& check, const std::string& what, double v, const std::string& unit) {
        if (rc::Entry* e = Cur()) e->readings.push_back({check, what, v, 0, false, unit});
    }
    void Read(const std::string& check, const std::string& what, double v, double expected, const std::string& unit) {
        if (rc::Entry* e = Cur()) e->readings.push_back({check, what, v, expected, true, unit});
    }

    void HaltAll() {
        if (m_h.stopAxes) m_h.stopAxes();
        if (m_h.stopFocuser && m_h.focuserMoving && m_h.focuserMoving()) m_h.stopFocuser();
        if (m_h.recording && m_h.recording() && m_recStarted && m_h.stopRecording) m_h.stopRecording();
        m_recStarted = false;
        m_jog.active = false;
    }

    double Since(double now) const { return now - m_stepStart; }
    void Go(int step, double now) { m_step = step; m_stepStart = now; }
    void Log(const std::string& s) { if (m_h.log) m_h.log("[RIGCHECK] " + s); }

    // ── rig-camera ───────────────────────────────────────────
    //
    // Nothing here moves. Identity, then each exposure set and read back
    // with frames arriving, the gain the same, the box to a third of the
    // sensor and back, a 10 s recording read through the drop ledger, and
    // the sensor's temperature. Each is its own check; one failing does not
    // stop the others.
    void StepCamera(double now) {
        switch (m_step) {
            case 0: {
                const std::string id = m_h.cameraIdentity ? m_h.cameraIdentity() : std::string();
                Check("identity", id.empty() ? rc::Status::Failed : rc::Status::Passed, id.empty() ? "the camera reported nothing" : id);
                if (m_h.saveCamera) { m_h.saveCamera(); m_camSaved = true; }
                m_sensorW = m_sensorH = 0;
                if (m_h.sensorSize) m_h.sensorSize(m_sensorW, m_sensorH);
                m_boxW = m_boxH = 0;
                if (m_h.boxNow) m_h.boxNow(m_boxW, m_boxH);
                m_expIdx = 0;
                CamSetExposure(now);
                return;
            }
            case 1: {   // an exposure, read back with frames arriving
                const int us = kExposuresUs[m_expIdx];
                const double wait = m_env.camSettleSec + 4.0 * us / 1e6;
                if (Since(now) < wait) return;
                const long got = m_h.exposureUs ? m_h.exposureUs() : -1;
                const uint64_t frames = (m_h.framesSeen ? m_h.framesSeen() : 0) - m_frames0;
                const std::string what = "exposure " + std::to_string(us) + " us";
                Read("exposure", what + ", read back", (double)got, (double)us, "us");
                Read("exposure", what + ", frames in " + std::to_string((int)wait) + " s", (double)frames, "frames");
                if (std::labs(got - us) > std::max(1L, (long)(us / 100))) m_camBad += what + " read back " + std::to_string(got) + "; ";
                else if (frames < kMinFrames) m_camBad += what + ": " + std::to_string(frames) + " frames; ";
                if (++m_expIdx < 3) { CamSetExposure(now); return; }
                Check("exposure", m_camBad.empty() ? rc::Status::Passed : rc::Status::Failed,
                      m_camBad.empty() ? "1, 10 and 100 ms each set, read back and delivering frames" : m_camBad);
                m_camBad.clear();
                // The gain: halfway up the camera's own range.
                long lo = 0, hi = 0;
                if (m_h.gainRange) m_h.gainRange(lo, hi);
                m_gainTarget = lo + (hi - lo) / 2;
                m_frames0 = m_h.framesSeen ? m_h.framesSeen() : 0;
                if (hi <= lo || !m_h.setGain || !m_h.setGain(m_gainTarget)) {
                    Check("gain", rc::Status::Failed, hi <= lo ? "the camera gave no gain range" : "the gain was refused");
                    BeginBox(now);
                    return;
                }
                m_stepText = "camera: gain " + std::to_string(m_gainTarget);
                Go(2, now);
                return;
            }
            case 2: {
                if (Since(now) < m_env.camSettleSec) return;
                const long got = m_h.gain ? m_h.gain() : -1;
                const uint64_t frames = (m_h.framesSeen ? m_h.framesSeen() : 0) - m_frames0;
                Read("gain", "gain, read back", (double)got, (double)m_gainTarget, "");
                Read("gain", "frames at that gain", (double)frames, "frames");
                const bool ok = got == m_gainTarget && frames >= kMinFrames;
                Check("gain", ok ? rc::Status::Passed : rc::Status::Failed,
                      ok ? "set and read back" : "read back " + std::to_string(got) + " for " + std::to_string(m_gainTarget) +
                                                 ", " + std::to_string(frames) + " frames");
                BeginBox(now);
                return;
            }
            case 3: {   // the box at a third, then back
                if (Since(now) < m_env.camSettleSec) return;
                int w = 0, h = 0;
                if (m_h.boxNow) m_h.boxNow(w, h);
                const uint64_t frames = (m_h.framesSeen ? m_h.framesSeen() : 0) - m_frames0;
                Read("box", "box width at a third", (double)w, (double)m_boxAskW, "px");
                Read("box", "frames at that box", (double)frames, "frames");
                if (std::abs(w - m_boxAskW) > 16 || std::abs(h - m_boxAskH) > 16 || frames < kMinFrames)
                    m_camBad = "a third read " + std::to_string(w) + "x" + std::to_string(h) + " for " + std::to_string(m_boxAskW) +
                               "x" + std::to_string(m_boxAskH) + ", " + std::to_string(frames) + " frames";
                RestoreBox();
                m_frames0 = m_h.framesSeen ? m_h.framesSeen() : 0;
                m_stepText = "camera: the box back to " + std::to_string(m_boxW) + "x" + std::to_string(m_boxH);
                Go(4, now);
                return;
            }
            case 4: {
                if (Since(now) < m_env.camSettleSec) return;
                int w = 0, h = 0;
                if (m_h.boxNow) m_h.boxNow(w, h);
                const uint64_t frames = (m_h.framesSeen ? m_h.framesSeen() : 0) - m_frames0;
                Read("box", "box width put back", (double)w, (double)m_boxW, "px");
                if (m_camBad.empty() && (w != m_boxW || h != m_boxH || frames < kMinFrames))
                    m_camBad = "put back read " + std::to_string(w) + "x" + std::to_string(h) + ", " + std::to_string(frames) + " frames";
                Check("box", m_camBad.empty() ? rc::Status::Passed : rc::Status::Failed,
                      m_camBad.empty() ? "a third of the sensor and back, frames at each" : m_camBad);
                m_camBad.clear();
                // Back to the settings it found before recording, so the
                // recording is what the owner would record.
                if (m_h.restoreCamera && m_camSaved) m_h.restoreCamera();
                int seq = 0; RigRecording r;
                if (m_h.lastRecording) m_h.lastRecording(seq, r);
                m_recSeq0 = seq;
                std::string why;
                if (m_h.recording && m_h.recording()) why = "a recording is already running";
                else if (!m_h.startRecording || !m_h.startRecording(m_env.recordSec, why)) { if (why.empty()) why = "it did not start"; }
                else { m_recStarted = true; m_stepText = "camera: a 10 s recording"; Go(5, now); return; }
                Check("recording", rc::Status::Failed, why);
                CamTemperature();
                CameraCleanUp();
                Finish(now);
                return;
            }
            case 5: {
                int seq = 0; RigRecording r;
                if (m_h.lastRecording) m_h.lastRecording(seq, r);
                const bool rec = m_h.recording && m_h.recording();
                if (rec || seq == m_recSeq0) {
                    if (Since(now) > m_env.recordSec + m_env.recordGraceSec) {
                        if (rec && m_h.stopRecording) m_h.stopRecording();
                        m_recStarted = false;
                        Check("recording", rc::Status::Failed, "it did not end at its length");
                        CamTemperature();
                        CameraCleanUp();
                        Finish(now);
                    }
                    return;
                }
                m_recStarted = false;
                Read("recording", "frames written", (double)r.frames, "frames");
                Read("recording", "frames missing, unexplained", (double)r.unexplained, 0, "frames");
                const bool ok = r.ok && r.frames > 0 && r.unexplained == 0;
                Check("recording", ok ? rc::Status::Passed : rc::Status::Failed,
                      ok ? std::to_string(r.frames) + " frames, none missing unexplained" + (r.file.empty() ? "" : ", " + r.file)
                         : (r.why.empty() ? std::to_string(r.frames) + " frames, " + std::to_string(r.unexplained) + " missing unexplained" : r.why));
                CamTemperature();
                CameraCleanUp();
                Finish(now);
                return;
            }
        }
    }
    void CamSetExposure(double now) {
        const int us = kExposuresUs[m_expIdx];
        m_frames0 = m_h.framesSeen ? m_h.framesSeen() : 0;
        if (!m_h.setExposureUs || !m_h.setExposureUs(us)) m_camBad += "exposure " + std::to_string(us) + " us refused; ";
        m_stepText = "camera: exposure " + std::to_string(us) + " us";
        Go(1, now);
    }
    void BeginBox(double now) {
        if (m_sensorW <= 0 || m_sensorH <= 0 || !m_h.setBox) {
            Check("box", rc::Status::Failed, "the camera gave no sensor size");
            Go(4, now - 100);   // straight on to the recording
            m_camBad = "the camera gave no sensor size";
            return;
        }
        m_boxAskW = (m_sensorW / 3) & ~7;
        m_boxAskH = (m_sensorH / 3) & ~7;
        m_frames0 = m_h.framesSeen ? m_h.framesSeen() : 0;
        if (!m_h.setBox(m_boxAskW, m_boxAskH)) m_camBad = "the box at a third was refused";
        m_stepText = "camera: the box at " + std::to_string(m_boxAskW) + "x" + std::to_string(m_boxAskH);
        Go(3, now);
    }
    void RestoreBox() {
        if (m_h.setBox && m_boxW > 0 && m_boxH > 0) m_h.setBox(m_boxW, m_boxH);
    }
    void CamTemperature() {
        const double t = m_h.cameraTempC ? m_h.cameraTempC() : NAN;
        if (std::isfinite(t)) Read("temperature", "sensor temperature", t, "C");
    }
    void CameraCleanUp() {
        if (m_recStarted && m_h.recording && m_h.recording() && m_h.stopRecording) m_h.stopRecording();
        m_recStarted = false;
        if (m_camSaved && m_h.restoreCamera) m_h.restoreCamera();
        m_camSaved = false;
        if (rc::Entry* e = Cur()) e->returned = "settings put back";
    }

    // ── rig-eaf ──────────────────────────────────────────────
    //
    // Five GO TOs around the start (inside the guard, across the backlash,
    // back where it began), one move replaced in flight (phase 169.1's
    // case: the newest command wins), and a move past the travel guard,
    // which must be refused before anything is sent. Then the start.
    enum EafStep { E_Begin = 0, E_Move, E_ReplaceStart, E_ReplaceWait, E_Guard, E_GuardHold, E_Return };

    void StepEaf(double now) {
        switch (m_step) {
            case E_Begin: {
                m_eaf0 = m_h.focuserPos ? m_h.focuserPos() : 0;
                m_eafMax = m_h.focuserRangeMax ? m_h.focuserRangeMax() : 0;
                m_eafGuard = m_h.focuserGuard ? m_h.focuserGuard() : 0;
                const std::string id = m_h.focuserIdentity ? m_h.focuserIdentity() : std::string();
                const bool trusted = !m_h.focuserTrusted || m_h.focuserTrusted();
                Read("identity", "position at the start", m_eaf0, "steps");
                Read("identity", "last step of the range", m_eafMax, "steps");
                Read("identity", "travel guard, steps in one command", m_eafGuard, "steps");
                Check("identity", trusted ? rc::Status::Passed : rc::Status::Failed,
                      (id.empty() ? std::string("no identity reported") : id) + (trusted ? "" : "; the kept position is not trusted"));
                if (!trusted) {   // the guard and the trust check would refuse every move anyway
                    m_failDetail = "the focuser's kept position is not trusted; nothing was moved";
                    if (rc::Entry* e = Cur()) e->returned = "start (nothing moved)";
                    Finish(now);
                    return;
                }
                // Inside the guard too: half of it at most, so each GO TO is one the guard allows.
                const int span = m_eafGuard > 0 ? std::min(m_env.eafSpan, m_eafGuard / 2) : m_env.eafSpan;
                m_eafTargets = rc::EafTargets(m_eaf0, m_eafMax > 0 ? m_eafMax : m_eaf0 + span, span);
                if (m_eafTargets.empty()) {
                    Check("moves", rc::Status::NotAvailable, "the focuser is too close to an end of its travel to move 20 steps each way");
                    BeginGuard(now);
                    return;
                }
                m_eafIdx = 0; m_eafWorst = 0;
                EafMove(m_eafTargets[0], now);
                return;
            }
            case E_Move: {
                int landed = 0;
                const int r = EafPoll(now, landed);
                if (r == 0) return;
                if (r < 0) return;   // EafPoll failed the check
                m_eafWorst = std::max(m_eafWorst, std::abs(landed - m_eafTarget));
                if (++m_eafIdx < (int)m_eafTargets.size()) { EafMove(m_eafTargets[(size_t)m_eafIdx], now); return; }
                Read("moves", "worst landing of five GO TOs", m_eafWorst, m_env.eafTolSteps, "steps");
                Check("moves", rc::Status::Passed, "five GO TOs, each within " + std::to_string(m_eafWorst) + " steps");
                // The replaced move: out to the first target, replaced by the third in flight.
                m_replaced = false;
                EafMove(m_eafTargets[0], now);
                m_step = E_ReplaceStart;
                m_stepText = "EAF: a move to " + std::to_string(m_eafTargets[0]) + ", to be replaced in flight";
                return;
            }
            case E_ReplaceStart: {
                const bool moving = m_h.focuserMoving && m_h.focuserMoving();
                if (moving && !m_replaced) {
                    std::string why;
                    m_replaced = true;
                    m_eafTarget = m_eafTargets[2];
                    if (!m_h.moveFocuser || !m_h.moveFocuser(m_eafTarget, why)) {
                        Check("replace", rc::Status::Failed, "the second move was refused while moving: " + why);
                        Fail("a move sent while moving was refused: " + why, now);
                        return;
                    }
                    m_eafStarted = true;
                    m_step = E_ReplaceWait; m_stepStart = now;
                    m_stepText = "EAF: replaced in flight by " + std::to_string(m_eafTarget);
                    return;
                }
                int landed = 0;
                const int r = EafPoll(now, landed);
                if (r < 0) return;
                if (r > 0) {   // it arrived before it could be replaced
                    Check("replace", rc::Status::NotReached, "the move ended before a second could be sent");
                    BeginGuard(now);
                }
                return;
            }
            case E_ReplaceWait: {
                int landed = 0;
                const int r = EafPoll(now, landed);
                if (r == 0 || r < 0) return;
                Read("replace", "landing after the replaced move", landed, m_eafTarget, "steps");
                Check("replace", rc::Status::Passed, "the newest move won, landed at " + std::to_string(landed));
                BeginGuard(now);
                return;
            }
            case E_GuardHold: {
                const int pos = m_h.focuserPos ? m_h.focuserPos() : 0;
                const bool moving = m_h.focuserMoving && m_h.focuserMoving();
                if (m_guardAccepted) {
                    // It took the move: stopped at once in BeginGuard; say how far it went.
                    if (moving && Since(now) < 5) return;
                    Read("guard", "steps moved by the move that should have been refused", pos - m_guardFrom, 0, "steps");
                    Check("guard", rc::Status::Failed, "a GO TO " + std::to_string(std::abs(m_guardTarget - m_guardFrom)) +
                          " steps away, past the travel guard of " + std::to_string(m_eafGuard) + ", was accepted and stopped");
                    Fail("the travel guard accepted a move past it", now);
                    return;
                }
                if (Since(now) < 1.0) return;
                Read("guard", "steps moved by the refused move", pos - m_guardFrom, 0, "steps");
                if (moving || std::abs(pos - m_guardFrom) > m_env.eafTolSteps) {
                    if (moving && m_h.stopFocuser) m_h.stopFocuser();
                    Check("guard", rc::Status::Failed, "refused, yet the focuser moved");
                    Fail("the focuser moved after a refused move", now);
                    return;
                }
                Check("guard", rc::Status::Passed, "refused before it was sent: " + m_guardWhy);
                BeginEafReturn(now);
                return;
            }
            case E_Return: {
                int landed = 0;
                const int r = EafPoll(now, landed);
                if (r == 0) return;
                rc::Entry* e = Cur();
                if (r > 0) {
                    Read("return", "back at the start", landed, m_eaf0, "steps");
                    if (e) e->returned = std::abs(landed - m_eaf0) <= m_env.eafTolSteps ? "start" : "where it stopped";
                }
                Finish(now);
                return;
            }
        }
    }

    void EafMove(int target, double now) {
        m_eafTarget = target;
        m_eafStarted = false;
        std::string why;
        m_step = E_Move; m_stepStart = now;
        m_stepText = "EAF: GO TO " + std::to_string(target) + (m_eafIdx < 5 ? " (" + std::to_string(m_eafIdx + 1) + " of 5)" : "");
        if (!m_h.moveFocuser || !m_h.moveFocuser(target, why)) {
            Check(m_returning ? "return" : "moves", rc::Status::Failed, "GO TO " + std::to_string(target) + " refused: " + why);
            Fail("GO TO " + std::to_string(target) + " refused: " + why, now);
        }
    }

    // 0 still going, 1 landed within tolerance (landed set), -1 failed
    // (the check is failed and Fail has run).
    int EafPoll(double now, int& landed) {
        const int pos = m_h.focuserPos ? m_h.focuserPos() : 0;
        const bool moving = m_h.focuserMoving && m_h.focuserMoving();
        const std::string check = m_returning ? "return" : (m_step == E_Move ? "moves" : "replace");
        if (moving) {
            m_eafStarted = true;
            if (Since(now) > m_env.eafMoveLimitSec) {
                if (m_h.stopFocuser) m_h.stopFocuser();
                Check(check, rc::Status::Failed, "GO TO " + std::to_string(m_eafTarget) + " did not arrive in a minute");
                Fail("GO TO " + std::to_string(m_eafTarget) + " did not arrive in a minute (stopped)", now);
                return -1;
            }
            return 0;
        }
        if (!m_eafStarted && std::abs(pos - m_eafTarget) > m_env.eafTolSteps) {
            if (Since(now) > m_env.eafStartSec) {
                Check(check, rc::Status::Failed, "GO TO " + std::to_string(m_eafTarget) + " never started (dropped)");
                Fail("GO TO " + std::to_string(m_eafTarget) + " never started", now);
                return -1;
            }
            return 0;
        }
        landed = pos;
        if (std::abs(pos - m_eafTarget) > m_env.eafTolSteps) {
            Check(check, rc::Status::Failed, "GO TO " + std::to_string(m_eafTarget) + " stopped " + std::to_string(pos - m_eafTarget) + " steps away");
            Fail("GO TO " + std::to_string(m_eafTarget) + " stopped " + std::to_string(pos - m_eafTarget) + " steps away", now);
            return -1;
        }
        return 1;
    }

    // The travel guard (phase 161.0a): a GO TO further than the guard in
    // one command must be refused before anything is sent. Aimed inside
    // the focuser's range, so the refusal is the guard's and not the range's.
    void BeginGuard(double now) {
        m_guardFrom = m_h.focuserPos ? m_h.focuserPos() : 0;
        m_guardAccepted = false;
        m_guardWhy.clear();
        if (m_eafGuard <= 0) {
            Check("guard", rc::Status::NotAvailable, "the travel guard is off (FocuserMaxTravelSteps), so there is nothing to refuse");
            BeginEafReturn(now);
            return;
        }
        const int pastBy = m_eafGuard + m_env.eafPastGuard;
        int target = m_guardFrom + pastBy;
        if (m_eafMax > 0 && target > m_eafMax) target = m_guardFrom - pastBy;
        if (target < 0) {
            Check("guard", rc::Status::NotAvailable, "the focuser's range is too short to aim past the guard inside it");
            BeginEafReturn(now);
            return;
        }
        m_guardTarget = target;
        m_stepText = "EAF: a GO TO " + std::to_string(pastBy) + " steps away, past the guard of " + std::to_string(m_eafGuard) +
                     ", which must be refused";
        Go(E_GuardHold, now);
        if (m_h.moveFocuser && m_h.moveFocuser(target, m_guardWhy)) {
            m_guardAccepted = true;
            if (m_h.stopFocuser) m_h.stopFocuser();   // at once: this move must never run
        }
    }

    void BeginEafReturn(double now) {
        m_returning = true;
        const int pos = m_h.focuserPos ? m_h.focuserPos() : m_eaf0;
        if (m_h.focuserMoving && m_h.focuserMoving() && m_h.stopFocuser) m_h.stopFocuser();
        if (std::abs(pos - m_eaf0) <= m_env.eafTolSteps) {
            if (rc::Entry* e = Cur()) e->returned = "start";
            Finish(now);
            return;
        }
        m_eafIdx = 99;   // not one of the five
        EafMove(m_eaf0, now);
        if (m_phase != Phase::Running || !Cur() || Cur()->status != rc::Status::Running) return;   // refused, finished
        m_step = E_Return;
        m_stepText = "EAF: back to the start, " + std::to_string(m_eaf0);
    }

    // ── rig-mount ────────────────────────────────────────────
    //
    // Short jogs at a slow preset, each read back, never more than the cap
    // from the start, none while the cable wrap is over its limit: azimuth
    // out and back, altitude out and back (each axis must move, and the two
    // directions must be opposite). Then a stop that holds: half a jog, the
    // stop, and the axis still a second later. Then back to the start.
    enum MountStep { M_Begin = 0, M_Jog, M_Hold, M_Return, M_ReturnSettle };

    struct JogState {
        bool active = false;
        int axis = 0, dir = 1;
        double dur = 0, t0 = 0, tStop = -1;
        unsigned seqStop = 0;
        double az0 = 0, alt0 = 0;    // the reading before the jog
        double moved = 0;            // the jog's axis, signed, once settled
        unsigned prevSeq = 0;        // the reading before the newest, to see an axis still moving
        double prevAz = 0, prevAlt = 0, prevT = 0;
        bool havePrev = false;
    };

    bool ReadNow(double& az, double& alt, unsigned& seq) {
        return m_h.axisRead && m_h.axisRead(az, alt, seq);
    }

    void StepMount(double now) {
        double az = 0, alt = 0; unsigned seq = 0;
        const bool have = ReadNow(az, alt, seq);
        if (have && seq != m_lastSeq) { m_lastSeq = seq; m_lastFresh = now; }
        // Watches: a mount that stops answering, and the cap.
        if (now - m_lastFresh > m_env.readLimitSec && m_step != M_Begin) {
            if (m_h.stopAxes) m_h.stopAxes();
            m_jog.active = false;
            if (m_returning) { m_failDetail = m_failDetail.empty() ? "the mount stopped answering" : m_failDetail; Fail("the mount stopped answering", now); return; }
            m_returning = true;   // no return without readings
            Fail("the mount stopped answering", now);
            return;
        }
        if (have && m_haveStart) {
            const rc::Offset off = rc::OffsetFrom(m_az0, m_alt0, az, alt);
            if (off.Worst() > m_env.axisCapDeg) {
                if (m_h.stopAxes) m_h.stopAxes();
                m_jog.active = false;
                Read("cap", "furthest from the start", off.Worst(), m_env.axisCapDeg, "deg");
                Check("cap", rc::Status::Failed, "ran past the cap and was stopped");
                m_returning = true;   // a mount that ran away is left for the owner
                Fail("ran " + Fmt(off.Worst()) + " deg from the start, past the " + Fmt(m_env.axisCapDeg) + " deg cap; stopped", now);
                return;
            }
        }
        switch (m_step) {
            case M_Begin: {
                if (m_lastFresh < m_stepStart) {   // wait for a reading taken during this check
                    if (Since(now) > m_env.readLimitSec) { m_returning = true; Fail("the mount gave no position", now); }
                    return;
                }
                if (!have) return;
                m_az0 = az; m_alt0 = alt; m_haveStart = true;
                m_rate = m_h.degPerSec ? m_h.degPerSec(m_env.jogPreset) : 0.13;
                const std::string id = m_h.mountIdentity ? m_h.mountIdentity() : std::string();
                const std::string hc = m_h.handControlWarning ? m_h.handControlWarning() : std::string();
                const std::string tm = m_h.trackingMode ? m_h.trackingMode() : std::string();
                Read("identity", "azimuth at the start", az, "deg");
                Read("identity", "altitude at the start", alt, "deg");
                Check("identity", rc::Status::Passed, (id.empty() ? std::string("answers") : id) +
                      (tm.empty() ? "" : "; tracking " + tm) + (hc.empty() ? "" : "; hand control: " + hc));
                m_jogIdx = 0;
                for (auto& s : m_sign) s = 0;
                m_measuredRate[0] = m_measuredRate[1] = 0;
                BeginJog(kJogs[0][0], kJogs[0][1], m_env.jogSec, now);
                return;
            }
            case M_Jog: {
                double moved = 0;
                const int r = PollJog(now, have, az, alt, seq, moved);
                if (r <= 0) return;
                const int axis = kJogs[m_jogIdx][0], dir = kJogs[m_jogIdx][1];
                const std::string name = std::string(axis == 0 ? "azimuth" : "altitude") + (dir > 0 ? " +" : " -");
                Read("jogs", name + " jog moved", moved, "deg");
                if (std::fabs(moved) < m_env.minMoveDeg) {
                    Check("jogs", rc::Status::Failed, name + " moved " + Fmt(moved) + " deg in " + Fmt(m_env.jogSec) + " s: the axis did not move");
                    Fail(name + " jog: the axis did not move", now);
                    return;
                }
                m_sign[axis * 2 + (dir > 0 ? 0 : 1)] = moved > 0 ? 1 : -1;
                m_measuredRate[axis] = std::max(m_measuredRate[axis], std::fabs(moved) / m_env.jogSec);
                if (dir < 0 && m_sign[axis * 2] == m_sign[axis * 2 + 1]) {
                    Check("jogs", rc::Status::Failed, std::string(axis == 0 ? "azimuth" : "altitude") + " moved the same way for + and -");
                    Fail(std::string(axis == 0 ? "azimuth" : "altitude") + " moved the same way for + and - (a wrong-way axis)", now);
                    return;
                }
                if (++m_jogIdx < 4) { BeginJog(kJogs[m_jogIdx][0], kJogs[m_jogIdx][1], m_env.jogSec, now); return; }
                Check("jogs", rc::Status::Passed, "each axis moved both ways, the opposite way for each direction");
                Read("jogs", "azimuth rate", m_measuredRate[0], "deg/s");
                Read("jogs", "altitude rate", m_measuredRate[1], "deg/s");
                // The stop that holds: half a jog in azimuth, then STOP.
                m_holdPhase = 0;
                BeginJog(0, +1, m_env.jogSec / 2, now);
                m_step = M_Hold;
                m_stepText = "mount: a stop that holds";
                return;
            }
            case M_Hold: {
                if (m_holdPhase == 0) {
                    double moved = 0;
                    const int r = PollJog(now, have, az, alt, seq, moved);
                    if (r <= 0) return;
                    m_holdAz = az; m_holdSeq = seq; m_holdPhase = 1; m_stepStart = now;
                    return;
                }
                if (m_holdPhase == 1) {   // a second later, and two fresh readings
                    if (Since(now) < 1.0 || seq < m_holdSeq + 2) return;
                    const double drift = rc::AzDelta(m_holdAz, az);
                    Read("stop", "drift in the second after the stop", std::fabs(drift), m_env.stopDriftDeg, "deg");
                    if (std::fabs(drift) > m_env.stopDriftDeg) {
                        Check("stop", rc::Status::Failed, "the axis drifted " + Fmt(drift) + " deg after the stop");
                        Fail("after a stop, azimuth kept moving " + Fmt(drift) + " deg", now);
                        return;
                    }
                    Check("stop", rc::Status::Passed, "held within " + Fmt(std::fabs(drift)) + " deg");
                    BeginMountReturn(now);
                    return;
                }
                return;
            }
            case M_Return: {
                double moved = 0;
                const int r = PollJog(now, have, az, alt, seq, moved);
                if (r <= 0) return;
                NextCorrection(now);
                return;
            }
        }
    }

    static constexpr int kJogs[4][2] = {{0, +1}, {0, -1}, {1, +1}, {1, -1}};

    void BeginJog(int axis, int dir, double dur, double now) {
        double az = 0, alt = 0; unsigned seq = 0;
        ReadNow(az, alt, seq);
        const rc::Offset off = rc::OffsetFrom(m_az0, m_alt0, az, alt);
        std::string why;
        const std::string name = std::string(axis == 0 ? "azimuth" : "altitude") + (dir > 0 ? " +" : " -");
        if (axis == 0 && m_h.cordWrapOver && m_h.cordWrapOver()) {
            Check("jogs", rc::Status::Failed, "the cable wrap is over its limit: no azimuth jog");
            Fail("the cable wrap is over its limit, so no azimuth jog was sent", now);
            return;
        }
        if (!m_returning && !rc::JogFits(m_env, off, axis, dir, std::max(m_rate, m_measuredRate[axis]), &why)) {
            Check("jogs", rc::Status::Failed, why);
            Fail(name + " jog not sent: " + why, now);
            return;
        }
        m_jog = JogState{};
        m_jog.active = true; m_jog.axis = axis; m_jog.dir = dir; m_jog.dur = dur; m_jog.t0 = now;
        m_jog.az0 = az; m_jog.alt0 = alt;
        if (!m_returning) m_step = M_Jog;
        m_stepStart = now;
        m_stepText = "mount: " + name + " jog, " + Fmt(dur) + " s";
        if (!m_h.jog || !m_h.jog(axis, dir, m_env.jogPreset)) {
            m_jog.active = false;
            if (m_h.stopAxes) m_h.stopAxes();
            Check(m_returning ? "return" : "jogs", rc::Status::Failed, name + " jog refused by the mount");
            Fail(name + " jog refused by the mount", now);
        }
    }

    // 0 still going, 1 settled (moved set), -1 failed.
    int PollJog(double now, bool have, double az, double alt, unsigned seq, double& moved) {
        if (!m_jog.active) return -1;
        // How fast the jog's axis moved between the last two readings.
        double speed = 0;
        bool fresh = false;
        if (have && (!m_jog.havePrev || seq != m_jog.prevSeq)) {
            if (m_jog.havePrev && now > m_jog.prevT) {
                const double step = m_jog.axis == 0 ? rc::AzDelta(m_jog.prevAz, az) : alt - m_jog.prevAlt;
                speed = std::fabs(step) / (now - m_jog.prevT);
            }
            fresh = m_jog.havePrev;
            m_jog.prevSeq = seq; m_jog.prevAz = az; m_jog.prevAlt = alt; m_jog.prevT = now; m_jog.havePrev = true;
        }
        if (m_jog.tStop < 0) {
            if (now - m_jog.t0 < m_jog.dur) return 0;
            if (m_h.stopAxes) m_h.stopAxes();
            m_jog.tStop = now;
            m_jog.seqStop = seq;
            return 0;
        }
        if (now - m_jog.tStop < m_env.settleSec || seq < m_jog.seqStop + 2 || !have) return 0;
        // Settled by the clock: the axis must also have stopped. One still
        // moving after its stop is never driven again, back or otherwise.
        const double still = std::max(0.01, 0.25 * std::max(m_rate, m_measuredRate[m_jog.axis]));
        if (fresh && speed > still) {
            if (m_h.stopAxes) m_h.stopAxes();
            m_jog.active = false;
            const std::string name = std::string(m_jog.axis == 0 ? "azimuth" : "altitude");
            Read(m_returning ? "return" : "jogs", name + " speed after its stop", speed, 0, "deg/s");
            Check(m_returning ? "return" : "jogs", rc::Status::Failed, name + " kept moving after its stop");
            m_returning = true;   // never driven again
            Fail(name + " kept moving after its stop was sent (" + Fmt(speed) + " deg/s); stop it at the mount", now);
            return -1;
        }
        if (!fresh) return 0;     // judge stillness on a new reading
        moved = m_jog.axis == 0 ? rc::AzDelta(m_jog.az0, az) : alt - m_jog.alt0;
        m_jog.active = false;
        return 1;
    }

    // Back to the start: one short jog per axis, toward the start, sized
    // from the rate the jogs measured, once the jogs have shown which way
    // each axis turns. Never on a STOP, never after a runaway.
    void BeginMountReturn(double now) {
        m_returning = true;
        m_corrAxis = -1;
        m_step = M_Return;
        NextCorrection(now);
    }
    void NextCorrection(double now) {
        rc::Entry* e = Cur();
        double az = 0, alt = 0; unsigned seq = 0;
        if (!ReadNow(az, alt, seq) || !m_haveStart) { if (e) e->returned = "where it stopped"; Finish(now); return; }
        const rc::Offset off = rc::OffsetFrom(m_az0, m_alt0, az, alt);
        for (m_corrAxis++; m_corrAxis < 2; m_corrAxis++) {
            const double res = m_corrAxis == 0 ? off.az : off.alt;
            if (std::fabs(res) <= m_env.returnTolDeg) continue;
            const double rate = m_measuredRate[m_corrAxis];
            // The direction that moves the axis against the residual.
            int dir = 0;
            if (m_sign[m_corrAxis * 2] != 0 && m_sign[m_corrAxis * 2] == (res > 0 ? -1 : 1)) dir = +1;
            else if (m_sign[m_corrAxis * 2 + 1] != 0 && m_sign[m_corrAxis * 2 + 1] == (res > 0 ? -1 : 1)) dir = -1;
            if (dir == 0 || rate <= 0) continue;   // which way it turns is not known: left as it is
            const double dur = std::min(m_env.jogSec, std::fabs(res) / rate);
            BeginJog(m_corrAxis, dir, dur, now);
            m_stepText = std::string("mount: back to the start, ") + (m_corrAxis == 0 ? "azimuth" : "altitude");
            return;
        }
        Read("return", "azimuth from the start", off.az, 0, "deg");
        Read("return", "altitude from the start", off.alt, 0, "deg");
        const bool home = off.Worst() <= m_env.returnTolDeg;
        if (e) e->returned = home ? "start" : "where it stopped";
        if (!home && m_failDetail.empty()) {
            Check("return", rc::Status::Failed, "left " + Fmt(off.Worst()) + " deg from the start");
            m_failDetail = "not back at the start: " + Fmt(off.Worst()) + " deg off";
        } else if (home) Check("return", rc::Status::Passed, "within " + Fmt(off.Worst()) + " deg of the start");
        Finish(now);
    }

    static std::string Fmt(double v) {
        char b[32];
        std::snprintf(b, sizeof b, "%.3g", v);
        return b;
    }

    rc::Envelope m_env;
    RigCheckHooks m_h;
    rc::Arm m_arm;
    Phase m_phase = Phase::Idle;
    std::vector<std::string> m_refusals;
    std::vector<rc::Entry> m_entries;
    rc::RunInfo m_info;
    int m_cur = -1;
    int m_step = 0;
    double m_stepStart = 0;
    bool m_returning = false;
    std::string m_failDetail, m_stepText;
    // camera
    bool m_camSaved = false, m_recStarted = false;
    int m_sensorW = 0, m_sensorH = 0, m_boxW = 0, m_boxH = 0, m_boxAskW = 0, m_boxAskH = 0;
    int m_expIdx = 0, m_recSeq0 = 0;
    long m_gainTarget = 0;
    uint64_t m_frames0 = 0;
    std::string m_camBad;
    // EAF
    int m_eaf0 = 0, m_eafMax = 0, m_eafGuard = 0, m_guardTarget = 0, m_eafIdx = 0, m_eafTarget = 0, m_eafWorst = 0, m_guardFrom = 0;
    bool m_eafStarted = false, m_replaced = false, m_guardAccepted = false;
    std::string m_guardWhy;
    std::vector<int> m_eafTargets;
    // mount
    JogState m_jog;
    bool m_haveStart = false;
    double m_az0 = 0, m_alt0 = 0, m_rate = 0, m_lastFresh = -1e9, m_holdAz = 0;
    double m_measuredRate[2] = {0, 0};
    int m_sign[4] = {0, 0, 0, 0};   // the sign each jog moved: az+, az-, alt+, alt-
    unsigned m_lastSeq = 0, m_holdSeq = 0;
    int m_jogIdx = 0, m_holdPhase = 0, m_corrAxis = -1;
};

} // namespace raduk::app
