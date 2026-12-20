#pragma once
// ============================================================
//  MoonAnchor -- the Moon map as an absolute reference (phase 212)
//
//  PLANET LOCK on the Moon holds a patch of surface (phases 109, 126,
//  211). That is relative: it holds whatever was in the frame when it
//  locked, and after a slip or a loss it holds wherever it finds itself.
//  This is the absolute part. Every MoonAnchorEverySec (15 s) a frame is
//  matched against tonight's Moon from the WAC map (sky/MoonRegister.h),
//  off the window's thread, and the answer is used three ways:
//
//    - FOOTPRINTS. Where a recording really was, and the camera's angle,
//      instead of the mount's estimate (moon_pointing_source = image).
//    - HOLD. A place on the Moon to keep in the middle: a lunar feature
//      picked in GoTo ("Moon - Copernicus"), or where PLANET LOCK first
//      locked. When a trusted answer puts it more than MoonHoldTolPx off
//      centre, the lock's aim point is moved so the surface lock brings
//      it back, at most MoonHoldRampPxPerSec so the guider is never asked
//      for a jump.
//    - RETURN AFTER A SLIP. Nothing extra: a slip moves the hold point,
//      the next trusted answer sees it, and the aim point brings it back.
//
//  TRUST. An answer is used only when MoonRegister says ok AND the one
//  before agreed with it: the same mount error (answer minus the mount's
//  own pointing) within MoonAnchorAgreeArcsec. One good-looking wrong
//  match moves nothing.
//
//  How the aim point works. The window loop hands PLANET LOCK the
//  surface's position plus Shift(). The lock drives that to the middle,
//  so a shift of +h moves the picture by -h: the place h pixels from the
//  middle comes to the middle. A trusted answer made from a frame taken
//  while the shift was S says the hold point is h from the middle, so
//  the new target is S + h.
//
//  The match runs on its own thread; everything else is the window's.
// ============================================================

#include "../sky/MoonRegister.h"
#include "../sky/MoonRender.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

namespace raduk::app {

class MoonAnchor {
public:
    struct Config {
        double everySec      = 15.0;
        double agreeArcsec   = 30.0;
        double holdTolPx     = 25.0;
        double rampPxPerSec  = 25.0;
        double maxShiftPx    = 2400.0;
        bool   synchronous   = false;   // tests: match on the caller's thread
    };

    struct Solve {
        raduk::sky::MoonRegistration reg;
        double jdUt = 0.0;
        bool   haveMount = false;
        double mountEastAs = 0.0, mountNorthAs = 0.0;   // where the mount said
        double offEastAs = 0.0, offNorthAs = 0.0;       // answer minus mount
        double shiftX = 0.0, shiftY = 0.0;              // the aim shift when the frame was taken
        double plate = 0.0;
        raduk::sky::LunarObserver obs;
        bool   trusted = false;
        std::string holdNote;                           // what the hold did, for the log
    };

    MoonAnchor() = default;
    MoonAnchor(const MoonAnchor&) = delete;
    MoonAnchor& operator=(const MoonAnchor&) = delete;
    ~MoonAnchor() { Stop(); }

    void SetConfig(const Config& c) { m_cfg = c; }
    const Config& Cfg() const { return m_cfg; }

    // Once, before the first Offer: the match thread reads it unlocked.
    void SetAlbedo(int w, int h, std::vector<uint8_t> grey) {
        Join();
        m_render.SetAlbedo(w, h, std::move(grey));
    }
    bool HasAlbedo() const { return m_render.HasAlbedo(); }

    // ── The match ──────────────────────────────────────────────
    bool Busy() const { return m_busy.load(); }
    bool Due(double nowSec) const {
        return !m_busy.load() && (m_lastOffer < 0.0 || nowSec - m_lastOffer >= m_cfg.everySec);
    }

    // A frame to match, copied. haveMount: the mount's J2000 pointing.
    void Offer(const uint8_t* data, int w, int h, int bitDepth, double plate, double jdUt,
               const raduk::sky::LunarObserver& obs, bool haveMount, double raH, double decD,
               double nowSec) {
        if (!data || w <= 0 || h <= 0 || m_busy.load()) return;
        Join();
        m_lastOffer = nowSec;
        const size_t bytes = (size_t)w * h * (bitDepth == 16 ? 2 : 1);
        m_frame.assign(data, data + bytes);
        Solve job;
        job.jdUt = jdUt; job.plate = plate; job.obs = obs;
        job.haveMount = haveMount;
        job.shiftX = m_shiftX; job.shiftY = m_shiftY;
        if (haveMount)
            raduk::sky::MountGuessOnMoon(jdUt, obs, raH, decD, job.mountEastAs, job.mountNorthAs);
        raduk::sky::MoonRegisterRequest q;
        q.width = w; q.height = h; q.bitDepth = bitDepth;
        q.plateScaleArcsecPx = plate; q.jdUt = jdUt; q.obs = obs;
        if (haveMount) {
            q.haveGuess = true;
            q.guessEastArcsec = job.mountEastAs; q.guessNorthArcsec = job.mountNorthAs;
            // Once the mount's error is known, look near where it says.
            if (m_haveTrusted) {
                q.guessEastArcsec += m_last.offEastAs; q.guessNorthArcsec += m_last.offNorthAs;
                q.searchRadiusArcsec = 300.0;
            } else {
                q.searchRadiusArcsec = 900.0;
            }
        }
        if (m_haveAngle) {
            q.haveAngle = true; q.angleDeg = m_angle; q.mirror = m_mirrored ? 1 : 0;
        }
        m_busy.store(true);
        auto work = [this, q, job, sync = m_cfg.synchronous]() mutable {
#ifdef _WIN32
            // Under the capture and writer threads: a 4K run at 38 fps
            // needs them more than this needs to be quick.
            if (!sync) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#else
            (void)sync;
#endif
            raduk::sky::MoonRegisterRequest r = q;
            r.data = m_frame.data();
            r.albedo = [this](double la, double lo) { return m_render.AlbedoAt(la, lo); };
            job.reg = raduk::sky::RegisterMoonFrame(r);
            {
                std::lock_guard<std::mutex> lk(m_mx);
                m_done = job;
                m_haveDone = true;
            }
            m_busy.store(false);
        };
        if (m_cfg.synchronous) work();
        else m_worker = std::thread(work);
    }

    // A finished match, once. Trust is decided here, on the window's thread.
    bool Poll(Solve& out) {
        {
            std::lock_guard<std::mutex> lk(m_mx);
            if (!m_haveDone) return false;
            out = m_done;
            m_haveDone = false;
        }
        Join();
        const auto& r = out.reg;
        if (r.ok) {
            if (out.haveMount) {
                out.offEastAs = r.eastArcsec - out.mountEastAs;
                out.offNorthAs = r.northArcsec - out.mountNorthAs;
            }
            bool agree = false;
            if (m_havePrevOk) {
                if (out.haveMount && m_prevOk.haveMount)
                    agree = std::hypot(out.offEastAs - m_prevOk.offEastAs,
                                       out.offNorthAs - m_prevOk.offNorthAs) <= m_cfg.agreeArcsec;
                else   // no mount: a locked frame holds still, but for the aim shift
                    agree = std::hypot(r.eastArcsec - m_prevOk.reg.eastArcsec,
                                       r.northArcsec - m_prevOk.reg.northArcsec) <=
                            m_cfg.agreeArcsec + out.plate * std::hypot(out.shiftX - m_prevOk.shiftX,
                                                                       out.shiftY - m_prevOk.shiftY);
            }
            m_prevOk = out;
            m_havePrevOk = true;
            out.trusted = agree;
            if (agree) {
                m_last = out;
                m_haveTrusted = true;
                m_haveAngle = true;
                m_angle = r.angleDeg;
                m_mirrored = r.mirrored;
                ApplyHold(out);
            }
        }
        return true;
    }

    bool HaveTrusted() const { return m_haveTrusted; }
    const Solve& LastTrusted() const { return m_last; }
    // A trusted answer this recent, by its frame's time.
    bool TrustedWithin(double jdNow, double seconds) const {
        return m_haveTrusted && (jdNow - m_last.jdUt) * 86400.0 <= seconds;
    }
    // Forget the mount error and the camera's angle: after a new Quick
    // Align, a rotated camera, or a change of target.
    void Forget() {
        m_haveTrusted = m_havePrevOk = m_haveAngle = false;
    }

    // ── The hold ───────────────────────────────────────────────
    void SetHold(double latDeg, double lonDeg, const std::string& name) {
        m_hold = true; m_holdLat = latDeg; m_holdLon = lonDeg; m_holdName = name;
        m_holdHere = false;
    }
    // Hold where the next trusted answer says the frame centre is.
    void HoldHereNext(const std::string& name) {
        if (m_hold) return;
        m_holdHere = true; m_holdName = name;
    }
    void ClearHold() { m_hold = m_holdHere = false; m_holdName.clear(); }
    bool HasHold() const { return m_hold; }
    const std::string& HoldName() const { return m_holdName; }
    double HoldLat() const { return m_holdLat; }
    double HoldLon() const { return m_holdLon; }

    // Every window tick: the aim shift walks toward its target, and only
    // while PLANET LOCK holds the surface. Anything else zeroes it.
    void Step(double nowSec, bool lockHolding) {
        const double dt = m_lastStep < 0.0 ? 0.0 : (std::min)(1.0, nowSec - m_lastStep);
        m_lastStep = nowSec;
        m_lockHolding = lockHolding;
        if (!lockHolding) { ResetShift(); return; }
        const double dx = m_targetX - m_shiftX, dy = m_targetY - m_shiftY;
        const double d = std::hypot(dx, dy), step = m_cfg.rampPxPerSec * dt;
        if (d <= step || d < 1e-9) { m_shiftX = m_targetX; m_shiftY = m_targetY; }
        else { m_shiftX += dx / d * step; m_shiftY += dy / d * step; }
    }
    double ShiftX() const { return m_shiftX; }
    double ShiftY() const { return m_shiftY; }
    bool   Moving() const { return std::hypot(m_targetX - m_shiftX, m_targetY - m_shiftY) > 0.5; }
    void ResetShift() { m_shiftX = m_shiftY = m_targetX = m_targetY = 0.0; }

    void Stop() { Join(); }

private:
    void Join() { if (m_worker.joinable()) m_worker.join(); }

    void ApplyHold(Solve& s) {
        const auto& r = s.reg;
        if (m_holdHere && m_lockHolding) {
            m_hold = true; m_holdHere = false;
            m_holdLat = r.latDeg; m_holdLon = r.lonDeg;
            char b[160];
            std::snprintf(b, sizeof(b), "holding %s: lat %.2f lon %.2f", m_holdName.c_str(), m_holdLat, m_holdLon);
            s.holdNote = b;
            return;
        }
        if (!m_hold || !m_lockHolding) return;
        double hE = 0.0, hN = 0.0;
        if (!raduk::sky::PlaceOnSky(s.jdUt, s.obs, m_holdLat, m_holdLon, hE, hN)) {
            s.holdNote = m_holdName + " is turned away from us: hold cleared";
            ClearHold();
            return;
        }
        double hx = 0.0, hy = 0.0;
        raduk::sky::SkyToFrame(hE, hN, r.eastArcsec, r.northArcsec, r.angleDeg, r.mirrored,
                               s.plate, hx, hy);
        char b[200];
        if (std::hypot(hx, hy) <= m_cfg.holdTolPx) {
            std::snprintf(b, sizeof(b), "%s is %.0f px from the middle: held", m_holdName.c_str(), std::hypot(hx, hy));
            s.holdNote = b;
            return;
        }
        double tx = s.shiftX + hx, ty = s.shiftY + hy;
        const double t = std::hypot(tx, ty);
        if (t > m_cfg.maxShiftPx) { tx *= m_cfg.maxShiftPx / t; ty *= m_cfg.maxShiftPx / t; }
        m_targetX = tx; m_targetY = ty;
        std::snprintf(b, sizeof(b), "%s is %.0f px from the middle (%+.0f, %+.0f): moving the aim to (%+.0f, %+.0f)",
                      m_holdName.c_str(), std::hypot(hx, hy), hx, hy, tx, ty);
        s.holdNote = b;
    }

    Config m_cfg;
    raduk::sky::MoonRender m_render;      // its albedo lookup only
    mutable std::mutex m_mx;
    std::thread m_worker;
    std::atomic<bool> m_busy{false};
    std::vector<uint8_t> m_frame;
    double m_lastOffer = -1.0;
    Solve m_done;
    bool m_haveDone = false;

    Solve m_prevOk, m_last;
    bool m_havePrevOk = false, m_haveTrusted = false;
    bool m_haveAngle = false, m_mirrored = false;
    double m_angle = 0.0;

    bool m_hold = false, m_holdHere = false;
    double m_holdLat = 0.0, m_holdLon = 0.0;
    std::string m_holdName;

    bool m_lockHolding = false;
    double m_lastStep = -1.0;
    double m_shiftX = 0.0, m_shiftY = 0.0, m_targetX = 0.0, m_targetY = 0.0;
};

} // namespace raduk::app
