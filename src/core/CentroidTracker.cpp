// ============================================================
// CentroidTracker.cpp — Planet centroid tracking
// Out-of-line definitions for CentroidTracker.h.
// ============================================================

#include "CentroidTracker.h"
#include "GuideSolve.h"   // the pixel->pulse solve, shared with phase 47
#include "GuideLaw.h"     // one step of the rate guider (2026-11-22: anti-windup)
#include "CoreLog.h"
#include "SkyRates.h"     // phase 175.0: base rates from the sky model
#include "AltCatchup.h"   // phase 218.0: the altitude motor that falls behind
#include "TelemetryRecords.h"   // phase 196.1: lock events and samples

namespace raduk::core {

// Phase 196.1: a lock event into the telemetry database (a no-op unless
// the app installed the store; never for the emulator). Phase 205.0b: with
// the target the app says it is on (telemetry::Context); it was always empty.
static void TelLock(const char* kind, const std::string& reason = std::string()) {
    const long long t = telemetry::UtcMsNow();
    telemetry::Emit(telemetry::LockEventRow(kind, reason, telemetry::ContextAt(t).target, t,
                                            telemetry::SessionId()));
}

void CentroidTracker::SetMount(IMount* mount) {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_mount = mount;
}

bool CentroidTracker::StartAutoAcquire(std::string& whyNot) {
    if (m_stage.load() != AcquisitionStage::Off) {
        whyNot = "acquisition already running";
        return false;
    }
    IMount* mnt = nullptr;
    { std::lock_guard<std::mutex> lk(m_mutex); mnt = m_mount; }
    if (!mnt || !mnt->IsConnected()) {
        whyNot = "mount not connected";
        return false;
    }
    // While this app drives the axes the hand control reports OFF on
    // purpose; that is a tracked mount, not a still one (2026-11-22).
    if (mnt->GetTrackingMode() == IMount::OFF && !m_appDriving.load()) {
        whyNot = "mount is not tracking - align it on the hand control "
                 "first (Align > Quick Align needs no stars)";
        return false;
    }
    m_autoAdvance.store(true);
    StartSearching();
    CoreLog("[CentroidTracker] Auto-acquire: searching for the planet\n");
    return true;
}

bool CentroidTracker::PromoteToAutoAcquire(std::string& whyNot) {
    if (m_stage.load() != AcquisitionStage::Searching) {
        whyNot = "not searching";
        return false;
    }
    IMount* mnt = nullptr;
    { std::lock_guard<std::mutex> lk(m_mutex); mnt = m_mount; }
    if (!mnt || !mnt->IsConnected()) {
        whyNot = "mount not connected";
        return false;
    }
    // While this app drives the axes the hand control reports OFF on
    // purpose; that is a tracked mount, not a still one (2026-11-22).
    if (mnt->GetTrackingMode() == IMount::OFF && !m_appDriving.load()) {
        whyNot = "mount is not tracking - align it on the hand control "
                 "first (Align > Quick Align needs no stars)";
        return false;
    }
    m_autoAdvance.store(true);
    CoreLog("[CentroidTracker] Search promoted to auto-acquire\n");
    return true;
}

void CentroidTracker::StartSearching() {
    if (m_stage.load() != AcquisitionStage::Off) return;
    _ResetCounters();
    _StartThread();
    m_stage.store(AcquisitionStage::Searching);
    CoreLog("[CentroidTracker] Stage -> SEARCHING\n");
    TelLock("searching");
}

void CentroidTracker::StartCalibration() {
    if (m_stage.load() != AcquisitionStage::Searching) return;
    if (!IsStable()) return;
    // Always a fresh calibration, never a reused one (2026-11-12). Since
    // 2026-11-07 this app guides by taking the axes from the hand
    // control, and only a calibration takes them: it measures the
    // tracking rates here and now, which change with every GoTo. A
    // reused calibration went straight to CENTERING with the hand
    // control still driving, where the loop sends nothing, so after a
    // GoTo from the map the planet sat off centre and nothing moved it
    // (tests/tracking_emulator.cpp, step 4). The stored calibration is
    // kept for click-to-recentre and the jog arrows, which use it under
    // the hand control's tracking.
    m_dwellCount = 0;
    m_calPauses = 0;              // phase 218.0
    m_calPaused.store(false);
    m_stage.store(AcquisitionStage::Calibrating);
    CoreLog("[CentroidTracker] Stage -> CALIBRATING\n");
    TelLock("calibrating");
}

bool CentroidTracker::HasCalibration() const {
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_cal.valid;
}

GuideCalibration CentroidTracker::Calibration() const {
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_cal;
}

bool CentroidTracker::StartLocked() {
    if (!IsDwellMet()) return false;
    // Compare and swap: an abort on the correction thread may have moved
    // the stage since it was read, and must not be overwritten.
    AcquisitionStage st = AcquisitionStage::Centering;
    if (!m_stage.compare_exchange_strong(st, AcquisitionStage::Locked)) return false;
    CoreLog("[CentroidTracker] Stage -> LOCKED\n");
    TelLock("locked");
    return true;
}

void CentroidTracker::Reset() {
    m_stage.store(AcquisitionStage::Off);
    m_errEmaAs.store(1e9f);   // 2026-12-06
    // 2026-11-16 (157.0c): the sequence ends here. Tick used to clear it on
    // seeing Off, but the main loop calls Tick only while the stage is not
    // Off, so after a RESET AutoAdvancing() stayed true and the wide
    // acquire frame was never put back.
    m_autoAdvance.store(false);
    _StopThread();
    {
        IMount* mnt = nullptr;
        { std::lock_guard<std::mutex> lk(m_mutex); mnt = m_mount; }
        _HandBack(mnt, "acquisition reset");
    }
    _ResetCounters();
    m_driftRA.store(0.0f);
    m_driftDec.store(0.0f);
    m_suspended.store(false);
    CoreLog("[CentroidTracker] Reset -> OFF\n");
    TelLock("off");
}

bool CentroidTracker::IsRunning() const {
    auto s = m_stage.load();
    return s == AcquisitionStage::Calibrating ||
           s == AcquisitionStage::Centering   ||
           s == AcquisitionStage::Locked;
}

bool CentroidTracker::SubmitCentroid(float cx, float cy, uint32_t fw, uint32_t fh) {
    float avgX = cx, avgY = cy;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        auto now = std::chrono::steady_clock::now();
        m_centroidX        = cx;
        m_centroidY        = cy;
        m_frameW           = fw;
        m_frameH           = fh;
        m_centroidValid    = true;
        m_centroidEverSeen = true;
        m_lastCentroidTime = now;
        // Phase 53: rolling window for the averaged correction input
        m_samples.push_back({cx, cy, now});
        while (!m_samples.empty() &&
               std::chrono::duration_cast<std::chrono::milliseconds>(
                   now - m_samples.front().t).count() > AVG_WINDOW_MS)
            m_samples.pop_front();
        double sx = 0, sy = 0;
        for (const auto& q : m_samples) { sx += q.x; sy += q.y; }
        avgX = (float)(sx / m_samples.size()); avgY = (float)(sy / m_samples.size());
    }

    auto stage = m_stage.load();

    if (stage == AcquisitionStage::Searching) {
        if (m_stableCount < STABLE_FRAMES) {
            m_stableCount++;
            return (m_stableCount == STABLE_FRAMES); // true exactly once
        }
        return false;
    }

    if (stage == AcquisitionStage::Centering) {
        // The averaged position, as the guider steers by: single
        // centroids jitter with seeing and broke the streak every few
        // frames, so a centred planet never reached LOCKED (2026-11-07).
        float dxPx = avgX - fw * 0.5f;
        float dyPx = avgY - fh * 0.5f;
        float distPx = std::sqrt(dxPx*dxPx + dyPx*dyPx);
        if (distPx <= CENTRE_THRESHOLD_PX) {
            if (m_dwellCount < DWELL_FRAMES) {
                m_dwellCount++;
                if (m_dwellCount == DWELL_FRAMES) {
                    m_dwellPending.store(true); // Tick() fires m_onDwell
                    return true;                // true exactly once
                }
            }
        } else {
            m_dwellCount = 0;
        }
    }

    return false;
}

void CentroidTracker::SubmitCentroidLost(bool tooFaint, int peak) {
    std::lock_guard<std::mutex> lk(m_mutex);
    m_lostTooFaint = tooFaint;
    m_lostPeak     = peak;
    m_centroidValid = false;
    // Reset counters on lost — need fresh run of consecutive frames
    m_stableCount = 0;
    m_dwellCount  = 0;
}

void CentroidTracker::Tick() {
    if (m_lostPending.exchange(false))
        if (m_onLost)  m_onLost();
    if (m_dwellPending.exchange(false))
        if (m_onDwell) m_onDwell();
    if (m_abortPending.exchange(false) && m_onAbort) {
        std::string msg;
        { std::lock_guard<std::mutex> lk(m_mutex); msg = m_abortMessage; }
        m_onAbort(msg);
    }
    if (m_calPending.exchange(false)) {
        if (m_onCalibration) {
            std::string msg;
            { std::lock_guard<std::mutex> lk(m_mutex); msg = m_calMessage; }
            m_onCalibration(m_calSuccess.load(), msg);
        }
    }
    auto stage = m_stage.load();

    // Phase 65: drive the sequence to completion without further
    // button presses. Done here on the main thread, where the other
    // stage transitions already live.
    if (m_autoAdvance.load()) {
        if (stage == AcquisitionStage::Searching && IsStable()) {
            CoreLog("[CentroidTracker] Auto-acquire: centroid stable, "
                   "calibrating\n");
            StartCalibration();
        } else if (stage == AcquisitionStage::Centering && IsDwellMet()) {
            CoreLog("[CentroidTracker] Auto-acquire: centred, locking\n");
            // 2026-12-24: the sequence ends only on a lock that was made.
            // The dwell can be reset between the check above and
            // StartLocked; ending here anyway left a centred planet in
            // CENTERING for good. Refused, the next Tick tries again.
            if (StartLocked()) {
                // Stop here rather than cropping the sensor. The ROI crop
                // changes capture resolution, which is the user's call --
                // auto-acquire's job is to centre and guide.
                m_autoAdvance.store(false);
                if (m_onAutoLocked) m_onAutoLocked();
            }
        } else if (stage == AcquisitionStage::Off) {
            m_autoAdvance.store(false);   // Reset() ends the sequence
        }
    }
}

std::string CentroidTracker::CentroidBlockReason() const {
    std::lock_guard<std::mutex> lk(m_mutex);
    if (m_centroidValid) return std::string();
    if (m_lostTooFaint) {
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "planet too faint to detect (frame peak %d%%, needs "
                 "above %d%%) - raise exposure or gain",
                 m_lostPeak >= 0 ? (m_lostPeak * 100 / 255) : 0,
                 CENTROID_MIN_PEAK_PCT);
        return std::string(buf);
    }
    return "no planet detected in frame";
}

CentroidTracker::Snapshot CentroidTracker::GetSnapshot() {
    std::lock_guard<std::mutex> lk(m_mutex);
    Snapshot s;
    s.cx = m_centroidX;   s.cy = m_centroidY;
    s.fw = m_frameW;      s.fh = m_frameH;
    s.valid = m_centroidValid;
    s.everSeen = m_centroidEverSeen;
    s.lastTime = m_lastCentroidTime;
    s.mount = m_mount;
    if (!m_samples.empty()) {
        double sx = 0, sy = 0;
        for (const auto& p : m_samples) { sx += p.x; sy += p.y; }
        s.avgX = (float)(sx / m_samples.size());
        s.avgY = (float)(sy / m_samples.size());
        s.nAvg = (int)m_samples.size();
    }
    return s;
}

void CentroidTracker::_ResetCounters() {
    m_stableCount = 0;
    m_dwellCount  = 0;
    m_lostPending.store(false);
    m_dwellPending.store(false);
    std::lock_guard<std::mutex> lk(m_mutex);
    m_centroidValid    = false;
    m_centroidEverSeen = false;
    m_samples.clear();
}

void CentroidTracker::_StartThread() {
    if (m_threadRunning.load()) return;
    m_errEmaAs.store(1e9f);   // 2026-12-06: no error yet for this guiding run
    m_threadRunning.store(true);
    m_thread = std::thread(&CentroidTracker::Run, this);
}

void CentroidTracker::_StopThread() {
    if (!m_threadRunning.load()) return;
    m_threadRunning.store(false);
    if (m_thread.joinable()) m_thread.join();
}

bool CentroidTracker::_CalAlive() const {
    // Phase 218.0: and no jog since the calibration began. A jog that
    // started and ended between two checks (a direction check sleeps a
    // second) moved the mount under the measurement all the same: on the
    // bench it halved the azimuth direction check and still passed.
    return m_threadRunning.load() &&
           m_stage.load() == AcquisitionStage::Calibrating &&
           !m_suspended.load() &&
           m_suspendGen.load() == m_calJogGen.load();
}

bool CentroidTracker::_WaitCentroidAvg(int samples, float& outX, float& outY) {
    auto deadline = std::chrono::steady_clock::now()
                  + std::chrono::milliseconds(CAL_STEP_TIMEOUT_MS);
    std::chrono::steady_clock::time_point lastSeen{};
    float sx = 0, sy = 0; int n = 0;
    while (std::chrono::steady_clock::now() < deadline) {
        if (!_CalAlive()) return false;
        Snapshot s = GetSnapshot();
        if (s.valid && s.everSeen && s.lastTime != lastSeen) {
            lastSeen = s.lastTime;
            sx += s.cx; sy += s.cy; n++;
            if (n >= samples) {
                outX = sx / n; outY = sy / n;
                CoreLog("[CAL] sample (%.1f, %.1f) from %d analyses\n", outX, outY, n);
                return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}

bool CentroidTracker::_CalSettle(int ms) {
    for (int i = 0; i < ms / 50; i++) {
        if (!_CalAlive()) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return _CalAlive();
}

// ── The app drives the axes while it guides (2026-11-07) ───────
//
// Measured at the rig, in this order:
//  - a fixed-rate pulse REPLACES the axis's tracking; at rate 1 it is
//    slower than azimuth tracking, so East and West moved the planet
//    the same way;
//  - a variable-rate command shares its register with the hand
//    control's tracking: an altitude command sent ~100 ms after
//    tracking was re-enabled was overwritten at once (encoder moved
//    -6.3" for +26" commanded).
// So while it guides, this app switches the hand control's tracking
// OFF and drives both axes itself: each at its measured tracking rate
// plus a correction from the image, refreshed several times a second.
// Nothing can overwrite it, there are no pulses and no stops, and
// whatever ends guiding hands tracking back (_HandBack).

static double WrapDeg180(double d) {
    while (d > 180.0) d -= 360.0;
    while (d < -180.0) d += 360.0;
    return d;
}

bool CentroidTracker::_ReadAxes(IMount* mount, double& azDeg, double& altDeg,
                                std::chrono::steady_clock::time_point& t) {
    double alt = 0, az = 0;
    if (!mount->GetAltAz(alt, az)) return false;
    azDeg = az; altDeg = alt; t = std::chrono::steady_clock::now();
    return true;
}

// Both axes at these encoder rates (arcsec/s, signed as GetAltAz).
void CentroidTracker::_DriveAxes(IMount* mount, float azRate, float altRate) {
    float sAz, sAlt;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        sAz = m_axisSign[0]; sAlt = m_axisSign[1];
    }
    // Never exactly zero: a zero variable rate is a stop, and a stop
    // re-asserts the hand control's tracking (NexStarMount's sender).
    auto noZero = [](float v) { return std::fabs(v) < 0.3f ? (v < 0.0f ? -0.3f : 0.3f) : v; };
    const float c0 = noZero(azRate * sAz), c1 = noZero(altRate * sAlt);
    // Never after a hand-back: a GoTo or a stop may have taken the mount
    // a moment ago (YieldMount), and one late rate command would fight it.
    std::lock_guard<std::mutex> dk(m_driveMx);
    if (!m_appDriving.load()) return;
    mount->SlewVariable(0, c0 >= 0.0f ? 0 : 1, std::fabs(c0));
    mount->SlewVariable(1, c1 >= 0.0f ? 0 : 1, std::fabs(c1));
}

// Keep the mount tracking at the measured rates plus the integral (no
// proportional correction): what to do while the image cannot be trusted.
//
// 2026-12-25: plus the altitude catch-up (AltCatchup.h), when the motor has
// been found running behind its command. Left out, the hold ran the motor
// that much slow for the whole loss: 1.16 "/s for 30 s put the Moon 35"
// (171 px) off when the image came back, and its pull-in overshot
// (tests/tracking_moon.cpp section 3, failing on the rig at its site).
void CentroidTracker::_HoldRates(IMount* mount, float altCatchupAs) {
    float a, b;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        a = m_baseRateAs[0] + m_integAs[0];
        b = m_baseRateAs[1] + m_integAs[1] + altCatchupAs;
    }
    _DriveAxes(mount, a, b);
}

// Give tracking back to the hand control, if this app had taken it.
void CentroidTracker::_HandBack(IMount* mount, const char* why) {
    std::lock_guard<std::mutex> dk(m_driveMx);
    if (!m_appDriving.exchange(false)) return;
    if (!mount) return;
    const IMount::TrackingMode mode =
        (m_prevTrackMode == (int)IMount::OFF) ? IMount::ALT_AZ
                                              : (IMount::TrackingMode)m_prevTrackMode;
    // Stop the axes this app was driving before handing back. Turning
    // tracking on does not clear a rate command on every mount: the real
    // NexStar's hand control overwrites a guide-scale rate, but the
    // default emulator keeps it, and so may another driver. Without the
    // stop, a failed calibration left both axes slewing at tracking plus
    // the offset (about 26 and 15 "/s), the planet ran off the sensor and
    // nothing could find it again (2026-11-11, Venus in the emulator;
    // tests/rate_guide.cpp section 5).
    // Phase 175.1: the stops must have gone out before the tracking command,
    // or a queued stop lands after it and switches tracking off again.
    const bool stopped = mount->StopAxesAndWait(1500);
    mount->SetTrackingMode(mode);
    m_handBacks.fetch_add(1);   // phase 175.1: the app watches RA/Dec now
    if (!stopped)
        CoreLog("[GUIDE] the axes' stops were not confirmed before tracking was handed back: "
                "check that the mount is tracking\n");
    CoreLog("[GUIDE] hand control tracking restored (%s): %s\n",
            IMount::TrackingModeName(mode), why);
}

// Kept for phase 47's click-to-recentre, which still nudges with the
// hand control tracking. While this app is driving, a nudge is an
// addition to the driven rates instead.
bool CentroidTracker::RatePulse(IMount* mount, GuideDirection dir, int ms) {
    if (!mount || ms < 10) return false;
    const int   axis = (dir == GuideDirection::East || dir == GuideDirection::West) ? 0 : 1;
    const float sgn  = (dir == GuideDirection::East || dir == GuideDirection::North) ? 1.0f : -1.0f;
    float base[2];
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_ratesValid) return false;
        base[0] = m_baseRateAs[0]; base[1] = m_baseRateAs[1];
    }
    float r[2] = { base[0], base[1] };
    r[axis] += sgn * GUIDE_OFFSET_AS;
    if (m_appDriving.load()) {
        _DriveAxes(mount, r[0], r[1]);
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        _DriveAxes(mount, base[0], base[1]);
        return true;
    }
    float sgnAxis;
    { std::lock_guard<std::mutex> lk(m_mutex); sgnAxis = m_axisSign[axis]; }
    const float c = r[axis] * sgnAxis;
    if (!mount->SlewVariable(axis, c >= 0.0f ? 0 : 1, std::fabs(c))) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    mount->StopSlew(axis);
    return true;
}

void CentroidTracker::_RunCalibration(IMount* mount) {
    const unsigned jogGen = m_suspendGen.load();   // phase 218.0
    m_calJogGen.store(jogGen);
    auto finish = [&](bool ok, const std::string& msg) {
        // Phase 218.0: a jog during the measurement pauses it instead of
        // failing the lock (Run restarts it once the jog ends). The hand
        // control is not given its tracking back here: the jog is still
        // moving the mount, and a stop now would cut it short.
        if (!ok && m_suspendGen.load() != jogGen &&
            m_stage.load() == AcquisitionStage::Calibrating && m_calPauses < CAL_MAX_PAUSES) {
            ++m_calPauses;
            m_calPaused.store(true);
            CoreLog("[CAL] paused by a jog (%s): it starts again when the jog ends\n", msg.c_str());
            TelLock("calibration paused", "a jog");
            return;
        }
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_calMessage = msg;
        }
        if (!ok) {
            _HandBack(mount, "calibration failed");
            m_autoAdvance.store(false);
        }
        m_calSuccess.store(ok);
        m_calPending.store(true);
        AcquisitionStage expected = AcquisitionStage::Calibrating;
        m_stage.compare_exchange_strong(expected,
            ok ? AcquisitionStage::Centering : AcquisitionStage::Searching);
        CoreLog("[CentroidTracker] Calibration %s: %s\n",
               ok ? "OK" : "FAILED", msg.c_str());
    };

    CoreLog("[CentroidTracker] Calibration: app-driven axes\n");
    using clk = std::chrono::steady_clock;
    auto secs = [](clk::time_point a, clk::time_point b) {
        return std::chrono::duration<float>(b - a).count();
    };

    // 1. The hand control's tracking, measured: image drift and each
    //    axis's rate from the encoders.
    const IMount::TrackingMode prev = mount->GetTrackingMode();
    if (prev == IMount::OFF)
        return finish(false, "the mount is not tracking - turn tracking on first");
    float b0x, b0y;
    if (!_WaitCentroidAvg(CAL_SAMPLES, b0x, b0y))
        return finish(false, "no stable centroid to calibrate against");
    // 2026-11-08: calibration started with Saturn 348 px from the top of
    // the frame; its moves (~300 px) took it to 62 px, and the operator
    // had to jog to keep it, which aborted the run. Refuse up front.
    {
        uint32_t fw = 0, fh = 0;
        { std::lock_guard<std::mutex> lk(m_mutex); fw = m_frameW; fh = m_frameH; }
        const float mx = fw * CAL_EDGE_MARGIN, my = fh * CAL_EDGE_MARGIN;
        if (fw && fh && (b0x < mx || b0x > fw - mx || b0y < my || b0y > fh - my)) {
            char why[200];
            snprintf(why, sizeof(why),
                     "the planet is near the edge of the frame (%.0f, %.0f of %ux%u) and "
                     "calibration moves it a few hundred pixels - centre it roughly, then press again",
                     b0x, b0y, fw, fh);
            return finish(false, why);
        }
    }
    // Offset length scaled to the frame: at most CAL_OFFSET_FRAC of its
    // shorter side, so a 640x480 box (about 128" x 96") is not walked off
    // by 40" offsets. The full sensor keeps CAL_OFFSET_MS.
    int offMs = CAL_OFFSET_MS;
    {
        uint32_t fw = 0, fh = 0;
        { std::lock_guard<std::mutex> lk(m_mutex); fw = m_frameW; fh = m_frameH; }
        if (fw && fh) {
            const float arc = CAL_OFFSET_FRAC * (float)(std::min)(fw, fh)
                            * RigConfig::Get().plateScaleArcsecPx;
            offMs = (int)(arc / GUIDE_OFFSET_AS * 1000.0f);
            offMs = (std::max)(CAL_OFFSET_MIN_MS, (std::min)(CAL_OFFSET_MS, offMs));
        }
    }
    double az0, alt0; clk::time_point te0;
    if (!_ReadAxes(mount, az0, alt0, te0)) return finish(false, "the mount did not report its position");
    if (!_CalSettle(CAL_DRIFT_MS)) return finish(false, "aborted while measuring tracking");
    double az1, alt1; clk::time_point te1;
    if (!_ReadAxes(mount, az1, alt1, te1)) return finish(false, "the mount did not report its position");
    const float encDt = secs(te0, te1);
    const float rAz  = (float)(WrapDeg180(az1 - az0) * 3600.0 / encDt);
    const float rAlt = (float)((alt1 - alt0) * 3600.0 / encDt);
    CoreLog("[CAL] hand control tracking: az %.2f\"/s alt %.2f\"/s (encoders, %.1f s)\n",
            rAz, rAlt, encDt);
    if (std::fabs(rAz) < 0.5f && std::fabs(rAlt) < 0.5f)
        return finish(false, "the mount's axes are not moving - turn tracking on first");

    // 2. Take the axes. Both are driven for DIR_CHECK_MS in the mount's
    //    "direction 0"; the encoders say which way that is per axis.
    //    Then both straight to their tracking rates.
    m_prevTrackMode = (int)prev;
    m_appDriving.store(true);
    mount->SetTrackingMode(IMount::OFF);
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_axisSign[0] = m_axisSign[1] = 1.0f;
    }
    // One offset above tracking (it was two): about 10" of image motion.
    const float s0 = std::fabs(rAz) + GUIDE_OFFSET_AS;
    const float s1 = std::fabs(rAlt) + GUIDE_OFFSET_AS;
    double c0z, c0l, c1z, c1l; clk::time_point d0, d1;
    if (!_ReadAxes(mount, c0z, c0l, d0)) return finish(false, "no mount position");
    mount->SlewVariable(0, 0, s0);
    mount->SlewVariable(1, 0, s1);
    std::this_thread::sleep_for(std::chrono::milliseconds(DIR_CHECK_MS));
    const bool got = _ReadAxes(mount, c1z, c1l, d1);
    const double movedAz  = WrapDeg180(c1z - c0z) * 3600.0;
    const double movedAlt = (c1l - c0l) * 3600.0;
    const double dt = secs(d0, d1);
    CoreLog("[CAL] direction check: az commanded %.1f\"/s moved %.1f\" (expect %.1f); "
            "alt commanded %.1f\"/s moved %.1f\" (expect %.1f)\n",
            s0, movedAz, s0 * dt, s1, movedAlt, s1 * dt);
    if (!got) return finish(false, "no mount position");
    if (std::fabs(movedAz) < 0.4 * s0 * dt || std::fabs(movedAlt) < 0.4 * s1 * dt)
        return finish(false, "an axis did not follow its rate command - check the mount");
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_axisSign[0] = movedAz  >= 0.0 ? 1.0f : -1.0f;
        m_axisSign[1] = movedAlt >= 0.0 ? 1.0f : -1.0f;
        m_baseRateAs[0] = rAz; m_baseRateAs[1] = rAlt;
        m_integAs[0] = m_integAs[1] = 0.0f;
        m_ffOffset[0] = m_ffOffset[1] = 0.0f;   // phase 175.0: a new calibration trusts the model again
        m_ffLogged = false;
        m_tmLogged = false;
        m_pcLogged.store(false);   // 2026-12-19
        m_rateFold[0] = m_rateFold[1] = RateFoldState{};
        m_ratesValid = true;
    }
    _DriveAxes(mount, rAz, rAlt);

    // Phase 218.0 (AltCatchup.h AltPreloadSign): load the altitude gears
    // on the side they drive before anything is measured.
    if (const int preMs = m_preloadMs.load(); preMs > 0) {
        double pa = 0.0, pz = 0.0, pa2 = 0.0, pz2 = 0.0;
        bool haveModel = false;
        const double lat = m_ffLatDeg.load();
        // 2026-12-23: where the tube points, not the hand control's claim.
        double pAlt = alt1, pAz = az1;
        {
            std::function<bool(double&, double&)> pc;
            { std::lock_guard<std::mutex> lk(m_pcMx); pc = m_pointingCorrector; }
            if (pc) pc(pAlt, pAz);
        }
        if (m_ffOn.load() && AxisRatesAt(pAlt, pAz, lat, pa, pz) &&
            AxisRatesAt(pAlt + pa * 60.0 / 3600.0, pAz + pz * 60.0 / 3600.0, lat, pa2, pz2))
            haveModel = true;
        const int sg = AltPreloadSign(rAlt, haveModel, (float)pa, (float)pa2);
        if (sg != 0) {
            _DriveAxes(mount, rAz, rAlt + (float)sg * GUIDE_OFFSET_AS);
            std::this_thread::sleep_for(std::chrono::milliseconds(preMs));
            _DriveAxes(mount, rAz, rAlt);
            CoreLog("[CAL] altitude gears loaded %s: %+.0f \"/s more for %d ms before measuring\n",
                    sg > 0 ? "upward" : "downward", (float)sg * GUIDE_OFFSET_AS, preMs);
            if (!_CalSettle(CAL_SETTLE_MS)) return finish(false, "aborted while loading the altitude gears");
        } else {
            CoreLog("[CAL] no altitude preload: %s\n",
                    haveModel && ((pa > 0.0) != (pa2 > 0.0))
                        ? "the altitude rate changes sign within the minute (the lock takes up the slack there)"
                        : "the altitude axis is barely turning, or about to turn the other way");
        }
    }

    // Phase 172 finding 11: keep the last calibration's response when
    // nothing about it can have changed, and measure only the drift once.
    {
        GuideCalibration prev;
        uint32_t fw = 0, fh = 0;
        float sAz = 1.0f, sAlt = 1.0f;
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            prev = m_cal; fw = m_frameW; fh = m_frameH;
            sAz = m_axisSign[0]; sAlt = m_axisSign[1];
        }
        const double age = prev.valid ? (double)secs(prev.when, clk::now()) : -1.0;
        GeometryReuse reuse = CanReuseGeometry(prev.valid, prev.altDeg, prev.frameW, prev.frameH,
                                               prev.axisSignAz, prev.axisSignAlt,
                                               fw, fh, sAz, sAlt, age);
        if (reuse.ok && !m_quickRecal.load()) { reuse.ok = false; reuse.why = "QuickRecalibrate is off"; }
        if (reuse.ok) {
            CoreLog("[CAL] quick: keeping the response from %.0f min ago (%s); measuring the drift once\n",
                    age / 60.0, reuse.why);
            auto quickFail = [&](const char* why) {
                // The next lock calibrates in full.
                { std::lock_guard<std::mutex> lk(m_mutex); m_cal = GuideCalibration{}; }
                finish(false, why);
            };
            if (!_CalSettle(TAKEOVER_SETTLE_MS)) return quickFail("aborted");
            float qx0, qy0;
            if (!_WaitCentroidAvg(CAL_SAMPLES, qx0, qy0)) return quickFail("target lost after taking the axes");
            const clk::time_point tq0 = clk::now();
            if (!_CalSettle(CAL_DRIFT_MS)) return quickFail("aborted while measuring drift");
            float qx1, qy1;
            if (!_WaitCentroidAvg(CAL_SAMPLES, qx1, qy1)) return quickFail("target lost while measuring drift");
            const float qdt = secs(tq0, clk::now());
            const float vx = (qx1 - qx0) / qdt, vy = (qy1 - qy0) / qdt;
            const GuideResponse resp = RescaleForAltitude({prev.exPerMs, prev.eyPerMs, prev.nxPerMs, prev.nyPerMs},
                                                          prev.altDeg, (float)alt1);
            const GuidePulses d = SolveGuidePulses(resp, -vx, -vy);
            if (!d.valid) return quickFail("the kept response could not be solved");
            const float dAz  = d.eastMs  * GUIDE_OFFSET_AS / 1000.0f;
            const float dAlt = d.northMs * GUIDE_OFFSET_AS / 1000.0f;
            GuideCalibration cal = prev;
            cal.when = clk::now();
            {
                std::lock_guard<std::mutex> lk(m_mutex);
                m_baseRateAs[0] += dAz;
                m_baseRateAs[1] += dAlt;
                m_cal = cal;
            }
            CoreLog("[CAL] quick: drift (%.1f, %.1f) px/s over %.1f s taken out of the rates: az %+.2f alt %+.2f \"/s\n",
                    vx, vy, qdt, dAz, dAlt);
            char qb[240];
            snprintf(qb, sizeof(qb),
                     "quick: response kept from %.0f min ago (same frame, same axis directions); "
                     "tracking az %.1f alt %.1f\"/s re-measured", age / 60.0, rAz, rAlt);
            return finish(true, qb);
        }
        if (prev.valid) CoreLog("[CAL] full calibration: %s\n", reuse.why);
    }

    // 3. Drift while this app tracks, in DRIFT_WINDOWS consecutive
    //    windows after a settle. On 2026-11-07 the image drifted 7-9"/s
    //    right after takeover with the encoders exactly on the commanded
    //    rates; the windows show whether that dies away or stays.
    if (!_CalSettle(TAKEOVER_SETTLE_MS)) return finish(false, "aborted");
    float bx, by;
    if (!_WaitCentroidAvg(CAL_SAMPLES, bx, by)) return finish(false, "target lost after taking the axes");
    clk::time_point tB = clk::now();
    float driftVx = 0.0f, driftVy = 0.0f;
    for (int w = 0; w < DRIFT_WINDOWS; ++w) {
        double az0w = 0, al0w = 0, az1w = 0, al1w = 0; clk::time_point e0, e1;
        const bool okA = _ReadAxes(mount, az0w, al0w, e0);
        if (!_CalSettle(CAL_DRIFT_MS)) return finish(false, "aborted while measuring drift");
        float nx2, ny2;
        if (!_WaitCentroidAvg(CAL_SAMPLES, nx2, ny2)) return finish(false, "target lost while measuring drift");
        const clk::time_point tN = clk::now();
        const bool okB = _ReadAxes(mount, az1w, al1w, e1);
        const float dt = secs(tB, tN);
        driftVx = (nx2 - bx) / dt; driftVy = (ny2 - by) / dt;
        const float et = secs(e0, e1);
        CoreLog("[CAL] app-tracking window %d: drift (%.1f, %.1f) px/s over %.1f s; encoders az %.2f alt %.2f \"/s (commanded %.2f %.2f)\n",
                w + 1, driftVx, driftVy, dt,
                (okA && okB) ? (float)(WrapDeg180(az1w - az0w) * 3600.0 / et) : 0.0f,
                (okA && okB) ? (float)((al1w - al0w) * 3600.0 / et) : 0.0f, rAz, rAlt);
        bx = nx2; by = ny2; tB = tN;
    }
    float b2x = bx, b2y = by;
    clk::time_point tB2 = tB;

    // 4. One axis at a time: its rate plus an offset for CAL_OFFSET_MS,
    //    then back. Drift is measured again right after the step and the
    //    mean of before and after is taken out, so a drift that is still
    //    changing slowly is not mistaken for the response.
    // 2026-12-06, second look: why the last step failed, for the caller's
    // message, and how long the planet kept moving after it.
    const char* stepWhy = nullptr;
    float stepLagSec = 0.0f;
    auto measure = [&](int axis, float fromX, float fromY, clk::time_point tFrom,
                       float& vx, float& vy, float& endX, float& endY,
                       clk::time_point& tEnd) -> bool {
        stepWhy = nullptr; stepLagSec = 0.0f;
        if (!_CalAlive()) return false;
        // Same direction as the axis already turns, so the motor never
        // reverses: on 2026-11-07 a +10"/s offset on altitude tracking at
        // -6.7"/s flipped the motor and backlash ate the move (1"/s of
        // 10). The response is stored per +GUIDE_OFFSET_AS all the same.
        const float base = (axis == 0) ? rAz : rAlt;
        const float o = (base >= 0.0f ? 1.0f : -1.0f) * GUIDE_OFFSET_AS;
        // 2026-12-06: a slow axis (near the meridian, for altitude) floats
        // in the gears' slack and a step is spent taking it up: 6 px of 196
        // twice that night. A short move the same way first takes it up;
        // the step is measured from where that leaves the planet.
        if (std::fabs(base) < GuideLawParams{}.reverseGuardMinBase) {
            // 2026-12-23 (AltCatchup.h CalSlackTakeUp): pushes, each read in
            // the image, until one moves the planet; 30" fixed was short of
            // the slack near the meridian on 2026-12-21.
            const float scale = RigConfig::Get().plateScaleArcsecPx;
            CalSlackTakeUp tu;
            tu.pushAs = GUIDE_OFFSET_AS * (float)CAL_PRELOAD_MS / 1000.0f;
            if (!(scale > 0.0f)) tu.capAs = tu.pushAs;   // no scale: one push, as before
            const float duePx = scale > 0.0f ? tu.pushAs / scale : 0.0f;
            CoreLog("[CAL] %s is slow (%.2f \"/s): taking up the slack the way the step goes (%s), "
                    "%.0f\" a push, up to %.0f\", until a push moves the planet\n",
                    axis == 0 ? "az" : "alt", base, o > 0.0f ? "+" : "-", tu.pushAs, tu.capAs);
            float px0 = fromX, py0 = fromY;
            clk::time_point tp0 = tFrom;
            bool more = true;
            while (more) {
                _DriveAxes(mount, rAz + (axis == 0 ? o : 0.0f), rAlt + (axis == 1 ? o : 0.0f));
                std::this_thread::sleep_for(std::chrono::milliseconds(CAL_PRELOAD_MS));
                _DriveAxes(mount, rAz, rAlt);
                if (!_CalSettle(CAL_SETTLE_MS)) return false;
                float px1, py1;
                if (!_WaitCentroidAvg(CAL_SAMPLES, px1, py1)) return false;
                const clk::time_point tp1 = clk::now();
                const float dtp = secs(tp0, tp1);
                const float mx = px1 - px0 - driftVx * dtp, my = py1 - py0 - driftVy * dtp;
                const float moved = std::sqrt(mx * mx + my * my);
                more = tu.Feed(moved, duePx);
                if (duePx > 0.0f)
                    CoreLog("[CAL] %s take-up push %d (%.0f\" so far): the planet moved %.0f of %.0f px%s\n",
                            axis == 0 ? "az" : "alt", tu.pushes, tu.spentAs, moved, duePx,
                            tu.engaged ? " - the gears are engaged" : (more ? " - still in the slack" : ""));
                px0 = px1; py0 = py1; tp0 = tp1;
            }
            fromX = px0; fromY = py0; tFrom = tp0;
            if (duePx > 0.0f && !tu.engaged)
                CoreLog("[CAL] %s: %.0f\" of take-up and the planet has not followed; measuring the step anyway\n",
                        axis == 0 ? "az" : "alt", tu.spentAs);
        }
        _DriveAxes(mount, rAz + (axis == 0 ? o : 0.0f), rAlt + (axis == 1 ? o : 0.0f));
        std::this_thread::sleep_for(std::chrono::milliseconds(offMs));
        _DriveAxes(mount, rAz, rAlt);
        const clk::time_point tBack = clk::now();
        if (!_CalSettle(CAL_SETTLE_MS)) return false;
        if (!_WaitCentroidAvg(CAL_SAMPLES, endX, endY)) return false;
        tEnd = clk::now();
        // 2026-12-06, second look (GuideLaw.h StepSettle): the planet is
        // read again until it has stopped arriving. An axis that answers
        // at once settles on the second sample, as before; the altitude
        // tube that night kept moving 6-15 px/s after the motor stopped.
        {
            StepSettle ss;
            ss.baseVx = driftVx; ss.baseVy = driftVy;
            const float stepSpeed = std::sqrt((endX - fromX) * (endX - fromX) + (endY - fromY) * (endY - fromY))
                                    / ((float)offMs / 1000.0f);
            // The night's samples, 3.4 s apart, scattered about 1.3 px/s;
            // 2.3 s apart that is about 2 px/s, so 4 px/s is quiet and the
            // 6-15 px/s the altitude tube kept moving is not.
            ss.tolPxS = (std::max)(4.0f, 0.15f * stepSpeed);
            {
                // The step's way in the image, drift taken out.
                const float t0 = secs(tFrom, tEnd);
                const float sx = endX - fromX - driftVx * t0, sy = endY - fromY - driftVy * t0;
                const float sm = std::sqrt(sx * sx + sy * sy);
                if (sm > 5.0f) { ss.stepUx = sx / sm; ss.stepUy = sy / sm; }
            }
            ss.Feed(secs(tBack, tEnd), endX, endY);
            while (!ss.settled) {
                if (secs(tBack, clk::now()) * 1000.0f > (float)CAL_LAG_MAX_MS) break;
                if (!_CalSettle(CAL_SETTLE_STEP_MS)) return false;
                float sx, sy;
                if (!_WaitCentroidAvg(CAL_SAMPLES, sx, sy)) return false;
                const clk::time_point ts = clk::now();
                ss.Feed(secs(tBack, ts), sx, sy);
                endX = sx; endY = sy; tEnd = ts;   // the response is read from the last sample
            }
            if (!ss.settled) {
                CoreLog("[CAL] %s: the planet was still moving %.0f s after the motor went back to its rate\n",
                        axis == 0 ? "az" : "alt", secs(tBack, tEnd));
                stepWhy = axis == 0
                    ? "the azimuth axis kept moving long after the motor stopped (it lags its motor)"
                    : "the altitude axis kept moving long after the motor stopped (it lags its motor)";
                return false;
            }
            stepLagSec = ss.lagSec;
            if (ss.lagSec >= kCalLagMinSec)
                CoreLog("[CAL] %s: the planet kept moving %.1f s after the motor went back to its rate (lag)\n",
                        axis == 0 ? "az" : "alt", ss.lagSec);
        }
        // Drift after the step, from here.
        if (!_CalSettle(CAL_DRIFT_MS)) return false;
        float ax2, ay2;
        if (!_WaitCentroidAvg(CAL_SAMPLES, ax2, ay2)) return false;
        const clk::time_point tA = clk::now();
        const float da = secs(tEnd, tA);
        const float afterVx = (ax2 - endX) / da, afterVy = (ay2 - endY) / da;
        const float mVx = 0.5f * (driftVx + afterVx), mVy = 0.5f * (driftVy + afterVy);
        const float t = secs(tFrom, tEnd);
        const float tx = endX - fromX - mVx * t, ty = endY - fromY - mVy * t;
        const float per = (o > 0.0f) ? 1.0f : -1.0f;
        vx = per * tx / (float)offMs;    // px per ms of a +GUIDE_OFFSET_AS offset
        vy = per * ty / (float)offMs;
        CoreLog("[CAL] %s %+.0f\"/s for %d ms: raw (%.1f, %.1f), drift before (%.1f, %.1f) after (%.1f, %.1f) px/s, "
                "response (%.1f, %.1f) px\n", axis == 0 ? "az" : "alt", o, offMs,
                endX - fromX, endY - fromY, driftVx, driftVy, afterVx, afterVy, tx, ty);
        // The next step starts from here, with this drift.
        driftVx = afterVx; driftVy = afterVy;
        endX = ax2; endY = ay2; tEnd = tA;
        return true;
    };
    int parityHere = 0;   // 2026-12-06: this calibration's az x alt sign, if measured
    float ex, ey, e2x, e2y; clk::time_point tE;
    if (!measure(0, b2x, b2y, tB2, ex, ey, e2x, e2y, tE))
        return finish(false, stepWhy ? stepWhy : "azimuth measurement failed or aborted");
    // Phase 219.1: kept before the altitude step overwrites it (AzLagWarning.h).
    const float azLag = stepLagSec >= kCalLagMinSec ? stepLagSec : 0.0f;
    float nx, ny, n2x, n2y; clk::time_point tN;
    if (!measure(1, e2x, e2y, tE, nx, ny, n2x, n2y, tN))
        return finish(false, stepWhy ? stepWhy : "altitude measurement failed or aborted");
    const float altLag = stepLagSec >= kCalLagMinSec ? stepLagSec : 0.0f;

    // 2026-12-06: an altitude response cut short by slack would make the
    // loop too fierce, or fail outright; given its expected size, or
    // rebuilt from azimuth by the rig's parity (GuideLaw.h RepairAltResponse).
    {
        const float scale = RigConfig::Get().plateScaleArcsecPx;
        if (scale > 0.0f) {
            const float expect = GUIDE_OFFSET_AS / 1000.0f / scale;   // px per ms
            const float mx = nx, my = ny;
            const AltRepair rep = RepairAltResponse(ex, ey, nx, ny, expect, m_calParity);
            if (rep.changed)
                CoreLog("[CAL] alt response (%.1f, %.1f) px was %.0f%% of the %.0f px due: %s (%.1f, %.1f) px\n",
                        mx * offMs, my * offMs, rep.share * 100.0f, expect * offMs,
                        rep.rebuilt ? "rebuilt from azimuth by the rig's parity as" : "given its full size,",
                        nx * offMs, ny * offMs);
            else if (rep.share < kCalAltMinShare) {
                // 2026-12-06, second look: measured after the planet stopped
                // moving, so the tube really did not follow the motor.
                char why[220];
                snprintf(why, sizeof(why),
                         "the altitude axis did not follow its motor: a %.0f\" move shifted the planet %.0f of %.0f px "
                         "(altitude rate %.1f\"/s here)", GUIDE_OFFSET_AS * offMs / 1000.0f,
                         std::sqrt(mx * mx + my * my) * offMs, expect * offMs, rAlt);
                return finish(false, why);
            }
            else if (rep.share < kCalAltFullShare)
                CoreLog("[CAL] alt response was %.0f%% of what was due, and no earlier calibration gives the parity to rebuild it\n",
                        rep.share * 100.0f);
            if (!rep.rebuilt) {
                const int par = CalParity(ex, ey, nx, ny);
                if (par != 0) parityHere = par;
            }
        }
    }
    const float eMag = std::sqrt(ex*ex + ey*ey) * offMs;
    const float nMag = std::sqrt(nx*nx + ny*ny) * offMs;
    if (eMag < 10.0f || nMag < 10.0f) {
        char why[160];
        snprintf(why, sizeof(why), "an offset barely moved the planet (az %.1f px, alt %.1f px)",
                 eMag, nMag);
        return finish(false, why);
    }
    const float sinAng = std::fabs(ex*ny - ey*nx) / (std::sqrt(ex*ex + ey*ey) * std::sqrt(nx*nx + ny*ny));
    if (sinAng < CAL_MIN_SIN_ANGLE) {
        char why[200];
        snprintf(why, sizeof(why),
                 "the two axes moved the planet only %.0f deg apart (they should be near 90)",
                 std::asin((std::min)(1.0f, sinAng)) * 57.2958f);
        return finish(false, why);
    }

    // The drift measured while this app tracked is a rate error on the
    // axes; the calibration says how much on each, so it is taken out of
    // the base rates now rather than left for the integral to find.
    {
        GuideResponse r{ ex, ey, nx, ny };
        const GuidePulses d = SolveGuidePulses(r, -driftVx, -driftVy);
        if (d.valid) {
            const float dAz  = d.eastMs  * GUIDE_OFFSET_AS / 1000.0f;
            const float dAlt = d.northMs * GUIDE_OFFSET_AS / 1000.0f;
            std::lock_guard<std::mutex> lk(m_mutex);
            m_baseRateAs[0] += dAz;
            m_baseRateAs[1] += dAlt;
            CoreLog("[CAL] drift taken out of the rates: az %+.2f alt %+.2f \"/s -> az %.2f alt %.2f\n",
                    dAz, dAlt, m_baseRateAs[0], m_baseRateAs[1]);
        }
    }

    GuideCalibration cal;
    cal.valid   = true;
    cal.exPerMs = ex; cal.eyPerMs = ey;      // px per ms of a GUIDE_OFFSET_AS offset
    cal.nxPerMs = nx; cal.nyPerMs = ny;
    cal.fourWay = false;
    cal.arcsecPerPx = RigConfig::Get().plateScaleArcsecPx;
    cal.when = clk::now();
    cal.altDeg = (float)alt1;
    cal.altLagSec = altLag;   // 2026-12-06, second look: move-and-wait if non-zero
    cal.azLagSec  = azLag;    // phase 219.1: said on screen (AzLagWarning.h)
    { std::lock_guard<std::mutex> lk(m_limMx); m_limits.AddAzLag(azLag); }   // phase 228.0
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        cal.frameW = m_frameW; cal.frameH = m_frameH;          // finding 11
        cal.axisSignAz = m_axisSign[0]; cal.axisSignAlt = m_axisSign[1];
        m_cal = cal;
        if (parityHere != 0) m_calParity = parityHere;   // 2026-12-06: the rig's sense, for a repair later
    }

    const float secOff = offMs / 1000.0f;
    char buf[320];
    snprintf(buf, sizeof(buf),
             "app-driven: axes %.0f deg apart; a %.0f\"/s offset moved the planet %.1f\"/s in az "
             "(expect %.1f) and %.1f\"/s in alt (expect %.1f); tracking az %.1f alt %.1f\"/s; "
             "axis signs %+.0f %+.0f",
             std::asin((std::min)(1.0f, sinAng)) * 57.2958f, GUIDE_OFFSET_AS,
             eMag * cal.arcsecPerPx / secOff, GUIDE_OFFSET_AS * std::cos((float)alt1 * 0.0174533f),
             nMag * cal.arcsecPerPx / secOff, GUIDE_OFFSET_AS, rAz, rAlt,
             m_axisSign[0], m_axisSign[1]);
    finish(true, buf);
}

// Phase 218.0: 2026-12-20, 03:40:51-03:41:41. The lock was abandoned with
// the planet still in the frame; the relock waited for the recording to
// end (a calibration moves the mount), and the planet drifted out in the
// 50 s before it did. When the abandon kept its calibration, nothing needs
// measuring again: the axes are taken back at the rates the lock held and
// the planet is centred from where it is, as after a hand jog.
bool CentroidTracker::ResumeKeptLock(std::string& why) {
    if (m_stage.load() != AcquisitionStage::Searching) { why = "not searching"; return false; }
    IMount* mnt = nullptr;
    bool ok = false;
    float a = 0.0f, b = 0.0f;
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        mnt = m_mount;
        ok = m_cal.valid && m_ratesValid && m_centroidValid;
        a = m_baseRateAs[0] + m_integAs[0];
        b = m_baseRateAs[1] + m_integAs[1];
        if (!m_cal.valid) why = "no calibration kept";
        else if (!m_ratesValid) why = "no rates kept";
        else if (!m_centroidValid) why = "the planet is not in the frame";
    }
    if (!ok) return false;
    if (!mnt || !mnt->IsConnected()) { why = "mount not connected"; return false; }
    if (!m_threadRunning.load()) { why = "the guide thread is not running"; return false; }
    {
        std::lock_guard<std::mutex> dk(m_driveMx);
        if (!m_appDriving.load()) {
            const IMount::TrackingMode prev = mnt->GetTrackingMode();
            if (prev == IMount::OFF) { why = "the mount is not tracking"; return false; }
            m_prevTrackMode = (int)prev;
            m_appDriving.store(true);
            mnt->SetTrackingMode(IMount::OFF);
        }
    }
    _DriveAxes(mnt, a, b);
    m_suspended.store(false);
    m_abortKeptCal.store(false);
    m_resumeReset.store(true);
    m_dwellCount = 0;
    { std::lock_guard<std::mutex> lk(m_mutex); m_samples.clear(); }
    m_autoAdvance.store(true);
    m_stage.store(AcquisitionStage::Centering);
    CoreLog("[CentroidTracker] Lock resumed on the kept calibration: rates az %.2f alt %.2f \"/s, centring\n", a, b);
    TelLock("resumed", "kept calibration");
    return true;
}

void CentroidTracker::YieldMount(const char* why) {
    if (m_stage.load() == AcquisitionStage::Off) return;
    m_suspended.store(true);        // no corrections; a calibration aborts
    IMount* mnt = nullptr;
    { std::lock_guard<std::mutex> lk(m_mutex); mnt = m_mount; }
    _HandBack(mnt, why);
    m_autoAdvance.store(false);
    m_lostPending.store(true);      // the main thread resets on its next Tick
    CoreLog("[CentroidTracker] Mount yielded: %s\n", why);
    TelLock("yielded", why ? why : "");
}

void CentroidTracker::_AbortGuiding(IMount* mount, const std::string& why, bool keepCal) {
    _HandBack(mount, "guiding abandoned");
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        // It is what sent the mount the wrong way, unless the altitude
        // motor itself fell behind (phase 218.0): then it is kept, and so
        // are the rates, for ResumeKeptLock.
        if (!keepCal) m_cal = GuideCalibration{};
        m_abortMessage = why;
        m_samples.clear();
    }
    m_abortKeptCal.store(keepCal);
    m_autoAdvance.store(false);
    AcquisitionStage st = m_stage.load();
    if (st == AcquisitionStage::Centering || st == AcquisitionStage::Locked)
        m_stage.compare_exchange_strong(st, AcquisitionStage::Searching);
    m_abortPending.store(true);
    CoreLog("[CentroidTracker] Guiding abandoned: %s\n", why.c_str());
    TelLock("abandoned", why);
}

void CentroidTracker::Run() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    CoreLog("[CentroidTracker] Correction thread running\n");
    bool wasLost = false;
    auto lastAltPoll = std::chrono::steady_clock::now()
                     - std::chrono::seconds(60);
    float lastAltDeg = -1.0f;
    double lastAzDeg = 0.0;        // phase 175.0
    bool   havePointing = false;
    double prevPAlt = 0.0;         // phase 175.2: last tick's model alt rate
    bool   havePrevPAlt = false;
    auto   reversalUntil = std::chrono::steady_clock::now();
    bool   zenithNoted = false;    // phase 175.3
    // Runaway watch (RUNAWAY_*): the closest to centre seen since this
    // run of corrections began, and how many cycles in a row the planet
    // has been well beyond it.
    AcquisitionStage watchStage = AcquisitionStage::Off;
    auto lastControl  = std::chrono::steady_clock::now();
    // 2026-12-06: each axis's last command and when it last changed sign,
    // for the slow-axis rule in GuideLaw.h (the integral lives in m_integAs).
    GuideAxisState axSt[2];
    auto lastGuideLog = lastControl;
    auto lostSince    = lastControl;
    bool lostReported = false;
    uint32_t lastFw = 0, lastFh = 0;
    bool wasSuspended = false;
    float bestErrPx = 1e9f;
    int   overCycles = 0;
    // Phase 218.0 (AltCatchup.h): the altitude motor against its command,
    // read from the mount's own position every 2 s while locked.
    AltCatchupParams cuP;
    AltCatchupState  cu;
    SlackTakeUp      takeUp;
    double cuPrevAlt = 0.0;
    bool   cuHavePrev = false;
    auto   cuPrevT = std::chrono::steady_clock::now();
    double cuCmdInt = 0.0;       // the altitude command, integrated since the last poll
    float  cuCmdSec = 0.0f;
    float  encAltRate = NAN;     // the encoder's altitude rate at the last poll
    bool   deferSaid = false;
    // Phase 218.0: the error the fold judges calm by, smoothed over about
    // 10 s. On 2026-12-20 the lock held 1-2" (median 1.3") for eight
    // minutes with a peak of 4-7" in every 20 s, so the raw error never
    // stayed under 2" for the fold's 60 s. The integral kept carrying the
    // +2.3 "/s the model was short, which left the fast band (half the
    // model's 5.17) 0.3 "/s of room when altitude fell behind at 03:40.
    float  foldEmaAs = 1e9f;
    // Phase 219.0 (GuideLaw.h AltFastBandOn): the planet has been centred
    // in this centring, so the altitude band applies before LOCKED too.
    bool   centredOnce = false;
    auto cuForget = [&]() { cuHavePrev = false; cuCmdInt = 0.0; cuCmdSec = 0.0f; };

    while (m_threadRunning.load()) {
        auto stage = m_stage.load();

        // Sleep at stage-appropriate rate
        int sleepMs = (stage == AcquisitionStage::Locked) ? S3_RATE_MS : S2_RATE_MS;
        std::this_thread::sleep_for(std::chrono::milliseconds(sleepMs));
        if (!m_threadRunning.load()) break;
        stage = m_stage.load();

        // No corrections in Searching or Off
        if (stage == AcquisitionStage::Searching ||
            stage == AcquisitionStage::Off) {
            if (cu.Active() || cu.everActive) AltCatchupReset(cu);
            takeUp = SlackTakeUp{};
            cuForget();
            centredOnce = false;   // phase 219.0
            continue;
        }
        // Phase 218.0: ResumeKeptLock took the axes again; the watch and
        // the catch-up start afresh from where the planet is.
        if (m_resumeReset.exchange(false)) {
            AltCatchupReset(cu); takeUp = SlackTakeUp{}; cuForget();
            watchStage = AcquisitionStage::Off;
            deferSaid = false;
            for (GuideAxisState& a : axSt) { a.owedAs = 0.0f; a.waitLeft = 0.0f; }
        }

        // A jog mid-calibration stops the measurement (via _CalAlive), the
        // measurement being poisoned anyway. Phase 218.0: it no longer
        // fails the lock; the calibration waits for the jog to end and
        // starts again (below).
        if (m_suspended.load()) { wasSuspended = true; cuForget(); continue; }

        Snapshot s = GetSnapshot();
        if (!s.mount || !s.mount->IsConnected()) continue;

        // Phase 218.0: 2026-12-20, 23:55:09 and 04:00:48, "azimuth
        // measurement failed or aborted": the owner's jogs began in the
        // middle of the setup measurement, the lock failed and auto-acquire
        // ended. Now the calibration paused (its finish saw the jog), and
        // with the jog over the hand control's tracking is restored and
        // the measurement starts again from the beginning.
        if (m_calPaused.load() && stage == AcquisitionStage::Calibrating) {
            m_calPaused.store(false);
            wasSuspended = false;
            if (m_appDriving.load()) _HandBack(s.mount, "the calibration paused for a jog");
            std::this_thread::sleep_for(std::chrono::milliseconds(CAL_SETTLE_MS));
            CoreLog("[CAL] the jog ended: measuring again from the start (pause %d of %d)\n",
                    m_calPauses.load(), CAL_MAX_PAUSES);
            continue;
        }

        // 2026-11-08: a hand jog during a lock moved Saturn 250 px on
        // purpose, and when the jog ended the guider read the new position
        // against its best error from before and abandoned it as a
        // runaway. The jog's stop also left that axis standing still. So
        // when a suspension ends: both axes straight back on their rates,
        // and the planet's new place is the new reference to centre from.
        if (wasSuspended) {
            wasSuspended = false;
            cuForget();
            if (m_appDriving.load() && stage != AcquisitionStage::Calibrating) {
                _HoldRates(s.mount, cu.ff);
                { std::lock_guard<std::mutex> lk(m_mutex); m_samples.clear(); }
                watchStage = AcquisitionStage::Off;
                CoreLog("[GUIDE] hand jog ended: rates restored, centring from the new position\n");
                continue;
            }
        }

        // Phase 51: run the calibration sequence in-line
        if (stage == AcquisitionStage::Calibrating) {
            centredOnce = false;   // phase 219.0: a new centring follows
            _RunCalibration(s.mount);
            continue;
        }

        // Centroid timeout
        bool timedOut = !s.everSeen;
        if (s.everSeen) {
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - s.lastTime).count();
            timedOut = (elapsed > CENTROID_TIMEOUT_MS);
        }

        // 2026-11-08: a format change (3840 -> 1280 -> 640 -> 3840) ended a
        // good lock -- the frame's centre and pixel coordinates moved under
        // the guider, a few frames had no centroid, and the jump read as a
        // runaway. So a frame change re-references, and while the app drives
        // the axes a loss is held for LOST_GRACE_MS at the plain tracking
        // rates before guiding gives up and hands tracking back.
        const bool frameChanged = m_frameChanged.exchange(false) ||
            (s.fw != 0 && (s.fw != lastFw || s.fh != lastFh) && lastFw != 0);
        if (s.fw != 0) { lastFw = s.fw; lastFh = s.fh; }
        if (frameChanged) {
            CoreLog("[GUIDE] the frame changed (%ux%u): holding the rates and re-referencing\n",
                    s.fw, s.fh);
            { std::lock_guard<std::mutex> lk(m_mutex); m_samples.clear(); }
            watchStage = AcquisitionStage::Off;   // runaway reference restarts
            if (m_appDriving.load()) _HoldRates(s.mount, cu.ff);
            cuForget();
            continue;
        }
        if (!s.valid || timedOut) {
            const auto nowL = std::chrono::steady_clock::now();
            if (!wasLost) {
                wasLost = true;
                lostSince = nowL;
                CoreLog("[CentroidTracker] Centroid lost%s\n",
                        m_appDriving.load() ? " - holding the tracking rates" : "");
                TelLock("lost", m_appDriving.load() ? "holding the tracking rates" : "");
                if (m_appDriving.load()) _HoldRates(s.mount, cu.ff);
            }
            const bool graceOver = std::chrono::duration_cast<std::chrono::milliseconds>(
                nowL - lostSince).count() >= m_lostGraceMs.load();
            if ((!m_appDriving.load() || graceOver) && !lostReported) {
                lostReported = true;
                // Do not fly the mount blind: tracking goes back to the
                // hand control now, before the main thread resets.
                _HandBack(s.mount, "target lost");
                m_lostPending.store(true);
            }
            continue;
        }
        if (wasLost) {
            wasLost = false; lostReported = false;
            CoreLog("[CentroidTracker] Reacquired\n");
            TelLock("reacquired");
            watchStage = AcquisitionStage::Off;   // judge runaway from here
        }
        if (s.fw == 0 || s.fh == 0) continue;

        // Phase 53: correct on the window-averaged centroid, not the
        // raw sample — and only once enough analyses have accumulated.
        if (s.nAvg < AVG_MIN_SAMPLES) continue;

        // ASCOM PulseGuide is asynchronous: don't stack a new correction
        // on top of one still executing. (NexStar pulses block in
        // PulseGuide itself; its IsPulseGuiding is always false.)
        if (s.mount->IsPulseGuiding()) continue;

        GuideCalibration cal;
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            cal = m_cal;
        }
        if (!cal.valid) continue; // Centering/Locked require calibration

        // Occasionally refresh altitude for the cos(alt) azimuth rescale
        auto now = std::chrono::steady_clock::now();
        // Phase 175.0: every 2 s while the base rates come from the sky
        // model, which needs the mount's azimuth as well. Phase 218.0: and
        // while the altitude catch-up watches the encoder.
        const bool cuWatch = m_cuOn.load() && m_appDriving.load() &&
                             (stage == AcquisitionStage::Locked || stage == AcquisitionStage::Centering);
        const int pollSec = (m_ffOn.load() || cuWatch) ? 2 : 30;
        if (cal.altDeg >= 0 &&
            std::chrono::duration_cast<std::chrono::seconds>(now - lastAltPoll).count() >= pollSec) {
            lastAltPoll = now;
            double alt = 0, az = 0;
            if (s.mount->GetAltAz(alt, az)) {
                // 2026-12-19: where the tube really points, by the pointing
                // model, when main.cpp has one applied.
                std::function<bool(double&, double&)> pc;
                { std::lock_guard<std::mutex> lk(m_pcMx); pc = m_pointingCorrector; }
                const double mAlt = alt, mAz = az;
                if (pc && pc(alt, az) && !m_pcLogged.exchange(true)) {
                    CoreLog("[GUIDE] rates worked out at alt %.2f az %.2f, where the tube points (the GoTo target, or the pointing model); the hand control says alt %.2f az %.2f\n",
                            alt, az, mAlt, mAz);
                }
                lastAltDeg = (float)alt; lastAzDeg = az; havePointing = true;
                // Phase 218.0: the motor's own altitude rate (the hand
                // control's position, not the model's), against the
                // command it was given over the same seconds.
                if (cuWatch) {
                    const float pdt = std::chrono::duration<float>(now - cuPrevT).count();
                    if (cuHavePrev && cuCmdSec > 1.0f && pdt > 1.0f && pdt < 10.0f) {
                        encAltRate = (float)((mAlt - cuPrevAlt) * 3600.0 / pdt);
                        const float cmdAvg = (float)(cuCmdInt / cuCmdSec);
                        float baseNow = 0.0f;
                        { std::lock_guard<std::mutex> lk(m_mutex); baseNow = m_baseRateAs[1]; }
                        const float was = cu.ff;
                        if (AltCatchupPoll(cmdAvg, encAltRate, baseNow, cuP, cu)) {
                            if (cu.ff != 0.0f && was == 0.0f)
                                CoreLog("[GUIDE] alt catch-up: the motor reads %.2f \"/s against %.2f commanded "
                                        "(%.2f behind): adding %+.2f \"/s, up to %.1f\n",
                                        encAltRate, cmdAvg, cu.lastShort, cu.ff, AltCatchupCap(baseNow, cuP));
                            else if (cu.ff == 0.0f)
                                CoreLog("[GUIDE] alt catch-up ended: the motor reads %.2f \"/s against %.2f commanded\n",
                                        encAltRate, cmdAvg);
                            else if (cu.lastShort < -cuP.minShortAs)
                                CoreLog("[GUIDE] alt catch-up eased: the motor ran ahead (%.2f \"/s against %.2f): %+.2f\n",
                                        encAltRate, cmdAvg, cu.ff);
                            else if (std::fabs(cu.ff) >= AltCatchupCap(baseNow, cuP) - 1e-3f &&
                                     std::fabs(was) < AltCatchupCap(baseNow, cuP) - 1e-3f)
                                CoreLog("[GUIDE] alt catch-up at its limit (%+.2f \"/s): the motor reads %.2f against %.2f\n",
                                        cu.ff, encAltRate, cmdAvg);
                        }
                    }
                    cuPrevAlt = mAlt; cuPrevT = now; cuHavePrev = true;
                    cuCmdInt = 0.0; cuCmdSec = 0.0f;
                }
            }
        }

        float dxPx = s.avgX - s.fw * 0.5f;
        float dyPx = s.avgY - s.fh * 0.5f;
        m_driftRA.store(dxPx * cal.arcsecPerPx);
        m_driftDec.store(dyPx * cal.arcsecPerPx);

        // Phase 196.1: the lock's error once a second, into telemetry.
        {
            static telemetry::Every every(1000);
            static telemetry::LockContextSampler ctxSampler;   // phase 205.0b
            const long long nowMs = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                now.time_since_epoch()).count();
            if (every.Due(nowMs)) {
                const long long tUtc = telemetry::UtcMsNow();
                telemetry::Emit(telemetry::TrackSampleRow(
                    stage == AcquisitionStage::Locked ? "locked" : "centering", s.avgX, s.avgY, dxPx, dyPx,
                    cal.arcsecPerPx, havePointing ? lastAltDeg : NAN, havePointing ? lastAzDeg : NAN,
                    tUtc, telemetry::SessionId()));
                // Phase 205.0b: the seeing, exposure, gain and who drives the
                // axes beside it (env_sample, same time), for the rig model.
                for (auto& r : ctxSampler.Take(telemetry::ContextAt(tUtc), m_appDriving.load() ? 1 : 0,
                                               tUtc, telemetry::SessionId()))
                    telemetry::Emit(std::move(r));
            }
        }

        // 2026-11-07: centring on a bad calibration pushed the planet
        // away at the guide rate, steadily, until it left the frame.
        // Corrections that make things steadily worse are stopped.
        {
            const float errPx = std::sqrt(dxPx*dxPx + dyPx*dyPx);
            if (stage != watchStage) {
                watchStage = stage; bestErrPx = errPx; overCycles = 0;
                cu.deferSec = 0.0f; deferSaid = false;
                foldEmaAs = 1e9f;
                // 2026-12-06: a move-and-wait still owed from an earlier
                // lock is not carried into this one.
                if (stage != AcquisitionStage::Locked)
                    for (GuideAxisState& a : axSt) { a.owedAs = 0.0f; a.waitLeft = 0.0f; }
                // Phase 202.1: a new acquisition starts its swing watch afresh.
                if (stage == AcquisitionStage::Off || stage == AcquisitionStage::Searching)
                    for (GuideAxisState& a : axSt) {
                        a.swingCaught = false; a.swingCount = 0; a.swingSign = 0;
                        a.calmSec = 0.0f; a.haveCalm = false; a.avgSeeded = false;
                    }
            }
            if (errPx < bestErrPx) bestErrPx = errPx;
            // 2026-12-06, second look: with an altitude lag the tube arrives
            // in jumps (tests/alt_lag.cpp: up to about 25" past centre on the
            // way in), so the watch allows twice the growth; the frame is
            // still ten times wider than that.
            // Phase 202.1: the same once a swing was caught and the
            // altitude axis moves and waits.
            const float growth = (cal.altLagSec > 0.0f || axSt[1].swingCaught) ? 2.0f * RUNAWAY_GROWTH_PX
                                                                                : RUNAWAY_GROWTH_PX;
            // Phase 218.0 (AltCatchup.h): while the altitude catch-up is
            // still climbing against a motor that has fallen behind, the
            // growth is what it is there to undo; the watch waits for it
            // (bounded, and never with the planet near the frame's edge).
            const float edgeFrac = (std::max)(s.fw ? std::fabs(dxPx) / (s.fw * 0.5f) : 0.0f,
                                              s.fh ? std::fabs(dyPx) / (s.fh * 0.5f) : 0.0f);
            if (errPx > bestErrPx + growth) {
                const float dtw = (float)sleepMs / 1000.0f;
                if (RunawayDeferred(cu, cuP, edgeFrac, dtw)) {
                    overCycles = 0;
                    if (!deferSaid) {
                        deferSaid = true;
                        CoreLog("[GUIDE] the planet is %.0f px out (best %.0f): the runaway watch waits while the "
                                "altitude catch-up (%+.2f \"/s) climbs\n", errPx, bestErrPx, cu.ff);
                    }
                } else if (++overCycles >= RUNAWAY_CYCLES) {
                    char why[260];
                    // Phase 218.0: an encoder that fell behind its command
                    // says the calibration was not what went wrong; it is
                    // kept, for ResumeKeptLock.
                    const bool motorBehind = m_cuOn.load() &&
                        (cu.everActive || cu.lastShort > cuP.minShortAs);
                    if (motorBehind)
                        snprintf(why, sizeof(why),
                                 "the altitude motor fell behind its command (%.1f \"/s short at worst, "
                                 "catch-up %+.1f \"/s) and the planet kept moving away (%.0f px, best was "
                                 "%.0f px) - calibration kept",
                                 cu.peakShort, cu.ff, errPx, bestErrPx);
                    else
                        snprintf(why, sizeof(why),
                                 "the planet kept moving away from centre (%.0f px, best "
                                 "was %.0f px) - corrections were making it worse",
                                 errPx, bestErrPx);
                    _AbortGuiding(s.mount, why, motorBehind);
                    AltCatchupReset(cu); takeUp = SlackTakeUp{}; cuForget();
                    watchStage = AcquisitionStage::Off;
                    continue;
                }
            } else {
                overCycles = 0;
                cu.deferSec = 0.0f;
            }
        }

        // 2026-11-07: no pulses. This app drives both axes (see
        // _DriveAxes): each at its tracking rate plus a correction, the
        // image error turned into axis arcseconds by the calibration.
        // Proportional for the error now, integral for a tracking rate
        // that is a little off, both clamped.
        if (!m_appDriving.load()) continue;
        // Narrow: the old pulse deadbands (2-2.5") equal the 10 px LOCKED
        // threshold at 0.2"/px, so the guider stopped exactly at its edge.
        const float deadband = GUIDE_DEADBAND_AS;
        const float kp = (stage == AcquisitionStage::Locked) ? GUIDE_KP_LOCKED : GUIDE_KP;
        const float errAs = std::sqrt(dxPx*dxPx + dyPx*dyPx) * cal.arcsecPerPx;
        {   // 2026-12-06: smoothed, for "still centred" (GuideErrArcsec)
            const float was = m_errEmaAs.load();
            m_errEmaAs.store(was > 1e8f ? errAs : 0.7f * was + 0.3f * errAs);
        }

        GuideResponse resp{ cal.exPerMs, cal.eyPerMs, cal.nxPerMs, cal.nyPerMs };
        resp = RescaleForAltitude(resp, cal.altDeg, lastAltDeg);
        const GuidePulses g = SolveGuidePulses(resp, -dxPx, -dyPx);
        if (!g.valid) continue;
        float aAz  = g.eastMs  * GUIDE_OFFSET_AS / 1000.0f;   // axis arcsec to centre
        float aAlt = g.northMs * GUIDE_OFFSET_AS / 1000.0f;
        const float aAzRaw = aAz, aAltRaw = aAlt;   // phase 228.0: before the dead band
        if (errAs <= deadband) { aAz = 0.0f; aAlt = 0.0f; }
        // Phase 175.3: near the zenith the azimuth an image error needs
        // grows without bound; the model's rates carry the mount through and
        // the image corrections stop until it is lower again.
        const bool zenith = havePointing && lastAltDeg >= m_zenithDeg.load();
        if (zenith) {
            aAz = 0.0f; aAlt = 0.0f;
            if (!zenithNoted) {
                zenithNoted = true;
                CoreLog("[GUIDE] altitude %.1f deg, above %.1f: no image corrections until it is lower; "
                        "the sky model's rates carry the mount\n", lastAltDeg, m_zenithDeg.load());
            }
        } else if (zenithNoted && lastAltDeg < m_zenithDeg.load() - 0.5f) {
            zenithNoted = false;
            CoreLog("[GUIDE] altitude %.1f deg: image corrections resume\n", lastAltDeg);
        }

        const auto tNow = std::chrono::steady_clock::now();
        float dtc = std::chrono::duration<float>(tNow - lastControl).count();
        lastControl = tNow;
        if (dtc <= 0.0f || dtc > 2.0f) dtc = 0.5f;
        // core/GuideLaw.h: proportional plus integral, clamped, and never
        // reversing an axis (a reversal is backlash, a move that does not
        // happen: on the slow side a correction stops 1"/s short of zero).
        // 2026-11-22 22:53: the integral no longer grows while the output is
        // pinned at a limit by the error's own sign. It had wound up to its
        // clamp during a long centring and carried the planet 146 px past
        // the centre, and the lock was abandoned (tests/guide_windup.cpp).
        float base[2], corr[2];
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            GuideLawParams gp;
            gp.kp = kp; gp.ki = GUIDE_KI; gp.maxCorr = GUIDE_MAX_CORR_AS;
            gp.maxInteg = GUIDE_MAX_CORR_AS * 0.5f;
            // 2026-12-06: the slow axis's dead band (GuideLaw.h, 3") is wider
            // than CENTERING's threshold (CENTRE_THRESHOLD_PX, 10 px, about
            // 2"), so while centring it would leave the planet 13 px off and
            // the lock never made (tracking_emulator, CI on PR 310). It
            // applies once LOCKED; centring gets inside the threshold first.
            if (stage != AcquisitionStage::Locked) gp.slowDeadbandAs = 0.0f;
            // Phase 175.0: the base is the sky model's rate here and now plus
            // what the lock has learned on top of it.
            double pAlt = 0.0, pAz = 0.0;
            // Phase 211: plus the target's own motion, for the Moon.
            const bool tm = m_tmOn.load();
            const bool ff = m_ffOn.load() && havePointing &&
                            MovingAxisRatesAt(lastAltDeg, lastAzDeg, m_ffLatDeg.load(),
                                              tm ? m_tmRa.load() : 0.0, tm ? m_tmDec.load() : 0.0,
                                              pAlt, pAz);
            if (ff && tm && !m_tmLogged) {
                m_tmLogged = true;
                CoreLog("[GUIDE] base rates include the target's own motion: RA %+.3f Dec %+.3f \"/s\n",
                        m_tmRa.load(), m_tmDec.load());
            }
            if (ff) {
                if (!m_ffLogged) {
                    m_ffLogged = true;
                    CoreLog("[GUIDE] base rates from the sky model: az %.2f alt %.2f \"/s at az %.1f alt %.1f "
                            "(calibration had az %.2f alt %.2f)\n", pAz, pAlt, lastAzDeg, lastAltDeg,
                            m_baseRateAs[0], m_baseRateAs[1]);
                }
                m_baseRateAs[0] = (float)pAz  + m_ffOffset[0];
                m_baseRateAs[1] = (float)pAlt + m_ffOffset[1];
            }
            // Phase 175.2: the model says when the altitude axis reverses;
            // the integral is held for a few seconds then, so the gears'
            // slack is not taken for a rate error and integrated.
            if (ff) {
                if (havePrevPAlt && ((pAlt > 0.0) != (prevPAlt > 0.0)) && m_revHoldSec.load() > 0.0f) {
                    reversalUntil = tNow + std::chrono::milliseconds((int)(m_revHoldSec.load() * 1000.0f));
                    CoreLog("[GUIDE] the altitude axis reverses here (model %.2f -> %.2f \"/s): "
                            "integral held %.1f s for the backlash\n", prevPAlt, pAlt, m_revHoldSec.load());
                }
                // Phase 218.0 (AltCatchup.h SlackTakeUp): and the motor is
                // driven across the slack the new way at once.
                if (havePrevPAlt && ((pAlt > 0.0) != (prevPAlt > 0.0)) && m_takeUpAs.load() > 0.0f &&
                    stage == AcquisitionStage::Locked) {
                    takeUp.Start(m_takeUpAs.load(), pAlt > 0.0 ? 1 : -1);
                    CoreLog("[GUIDE] altitude slack taken up the new way: %.0f\" at %.0f \"/s\n",
                            m_takeUpAs.load(), ALT_TAKEUP_RATE_AS);
                }
                prevPAlt = pAlt; havePrevPAlt = true;
            }
            const bool holding = tNow < reversalUntil;
            GuideLawParams gpAlt = gp;
            if (holding) gpAlt.ki = 0.0f;
            // 2026-12-06, second look: an altitude tube that lags its motor
            // is steered move-and-wait (GuideLaw.h lagSec), on a slow axis.
            gpAlt.lagSec = cal.altLagSec;
            // 2026-12-17 (GuideLaw.h fastBandFrac): once LOCKED, a fast
            // altitude axis is corrected within half its rate either way,
            // so the motor never nears a stop or doubles. Centring keeps
            // the full range: a GoTo's 250" is pulled in at 30 "/s.
            // Phase 219.0 (GuideLaw.h AltFastBandOn): and once the planet
            // has been centred in this centring, before LOCKED. On
            // 2026-12-19 a centring left centred for seven minutes ran the
            // full law into a stalled tube and wound the gears up.
            if (stage == AcquisitionStage::Centering && !centredOnce && IsDwellMet()) {
                centredOnce = true;
                CoreLog("[GUIDE] centred: the altitude correction now stays within %.0f%% of its rate, "
                        "as when LOCKED, until the lock starts again\n", GUIDE_ALT_FAST_BAND * 100.0f);
            }
            if (AltFastBandOn(stage == AcquisitionStage::Locked, stage == AcquisitionStage::Centering,
                              centredOnce)) {
                gpAlt.fastBandFrac = GUIDE_ALT_FAST_BAND;
                gpAlt.bandExtraAs = cu.ff;   // phase 218.0: the motor fell behind; room to catch up
            }
            base[0] = m_baseRateAs[0]; base[1] = m_baseRateAs[1];
            GuideAxisState& sa = axSt[0];
            GuideAxisState& sb = axSt[1];
            sa.integ = m_integAs[0]; sb.integ = m_integAs[1];
            const bool caughtBefore[2] = { sa.swingCaught, sb.swingCaught };
            corr[0] = GuideAxisStep(aAz,  base[0], dtc, gp, sa);
            corr[1] = GuideAxisStep(aAlt, base[1], dtc, gpAlt, sb);
            m_integAs[0] = sa.integ; m_integAs[1] = sb.integ;
            // Phase 228.0 (TrackLimits.h): tonight's limits, while LOCKED.
            if (stage == AcquisitionStage::Locked && !zenith) {
                const double tS = std::chrono::duration<double>(tNow.time_since_epoch()).count();
                std::lock_guard<std::mutex> ll(m_limMx);
                if (m_limits.Feed(tS, aAltRaw, aAzRaw, sa.integ, sb.integ))
                    CoreLog("%s\n", tracklimits::SlipLine(m_limits.LastSlip(), m_limits.Slips(),
                                                          RigConfig::Get().heaterControllerOn).c_str());
            }
            for (int ax = 0; ax < 2; ++ax) {
                const GuideAxisState& a = axSt[ax];
                if (a.swingCaught && !caughtBefore[ax])
                    CoreLog("[GUIDE] %s swing caught (out past %.0f\" each way): move and wait %.0f s from here, "
                            "on a held rate of %+.2f \"/s\n", ax == 0 ? "az" : "alt", gp.swingMinAs,
                            gp.slowLagSec, a.integ);
            }
            // Phase 172 finding 4: a calm lock moves its integral into the
            // base rate, so the base follows the target across the sky and
            // the integral keeps its headroom. The command is unchanged.
            const bool locked = (stage == AcquisitionStage::Locked);
            foldEmaAs = foldEmaAs > 1e8f ? errAs : foldEmaAs + (errAs - foldEmaAs) * (std::min)(1.0f, dtc / 10.0f);
            for (int ax = 0; ax < 2; ++ax) {
                const float was = m_baseRateAs[ax], moved = m_integAs[ax];
                if (FoldIntegralIntoBase(foldEmaAs, locked, dtc, m_baseRateAs[ax], m_integAs[ax], m_rateFold[ax])) {
                    // Phase 202.1: the swing watch's saved integrals move with it.
                    axSt[ax].calmInteg -= moved; axSt[ax].avgInteg -= moved;
                    CoreLog("[GUIDE] %s base rate follows the lock: %.2f -> %.2f \"/s (the integral's %+.2f)\n",
                            ax == 0 ? "az" : "alt", was, m_baseRateAs[ax], moved);
                }
                // Phase 175.0: what folded is learned on top of the model.
                if (ff) m_ffOffset[ax] = m_baseRateAs[ax] - (float)(ax == 0 ? pAz : pAlt);
            }
        }
        if (!m_threadRunning.load() || m_suspended.load()) continue;
        // Phase 218.0: the catch-up's feedforward and the slack take-up ride
        // on the altitude command.
        AltCatchupTick(base[1], dtc, cuP, cu);
        const float tu = takeUp.Step(dtc, ALT_TAKEUP_RATE_AS);
        const float altCmd = base[1] + corr[1] + cu.ff + tu;
        _DriveAxes(s.mount, base[0] + corr[0], altCmd);
        cuCmdInt += (double)altCmd * dtc; cuCmdSec += dtc;
        if (std::chrono::duration<float>(tNow - lastGuideLog).count() >= 2.0f) {
            lastGuideLog = tNow;
            CoreLog("[GUIDE] %s err %.1f\" (%.0f, %.0f px)  axis err az %.1f alt %.1f\"  "
                    "rates az %.2f%+.2f alt %.2f%+.2f%+.2f \"/s  alt motor %.2f \"/s%s\n",
                    AcquisitionStageName(stage), errAs, dxPx, dyPx, aAz, aAlt,
                    base[0], corr[0], base[1], corr[1], cu.ff + tu, encAltRate,
                    takeUp.Active() ? " (taking up slack)" : "");
        }
    }

    // Phase 228.0: tonight's limits so far, each time guiding stops.
    if (LimitsLockedHours() > 0.0)
        for (const auto& line : LimitsSummary()) CoreLog("%s\n", line.c_str());
    CoreLog("[CentroidTracker] Correction thread stopped\n");
}

} // namespace raduk::core
