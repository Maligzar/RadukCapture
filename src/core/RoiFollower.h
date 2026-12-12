#pragma once
// ============================================================
// RoiFollower.h — Phase 107: keep the target on a small ROI by
// moving the ROI
//
// The fastest correction this rig has, because it has no gears in
// it. The mount still takes the slow part: the tracker is fed the
// target's position plus Offset(), so it keeps seeing the true error
// on the sensor and walks the window back towards home. Without that
// the target would always look centred, the mount would stop
// correcting, and the window would run off the edge of the sensor.
//
// A MOVE HAS TO BE SEEN TO LAND. The SDK says nothing about which
// frame the new origin applies from, so frames after a move can still
// be from the old window. Acting on those would move a second time for
// the same error. So nothing happens until the target has jumped by
// about what the window moved, which also measures the real latency.
// If that never happens the camera is not applying moves mid-capture:
// after kMaxUnconfirmed in a row the follower stops and says so.
//
// RoiFollower is pure, with no Windows and no camera. RoiFollowLink
// adds the lock and the atomics for the two threads that share it.
//
// Phase 109: the follower only needs to know where the target is, so
// RoiFollowLink can answer from a disc's centroid or from SurfaceLock.
// It looks once when armed and stays with that for the lock.
//
// 2026-12-12, the owner: "When I draw a box around a centroid, that
// should become the ROI and area of focus ... Instead of centering, we
// adjust the center." So a dragged box is centred on the bright thing
// inside it (FastCentroidIn), following also runs with PLANET LOCK off,
// and EdgeMask() says which sensor edge the window is running into, so
// the app can ask for a nudge of the mount before the target is lost.
// ============================================================

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>

#include "SurfaceLock.h"

namespace raduk::core {

// Where the bright thing is, cheaply enough to run on every frame on
// the capture thread. Every `stride`th pixel in each direction, weighted
// over the pixels above half the peak. An even stride reads one Bayer
// colour throughout, and RAW16 is left-aligned, so its high byte alone
// is the same scale as RAW8.
//
// FastCentroidIn looks only inside a rectangle of the frame, which is
// clipped to the frame and started on an even pixel so the stride still
// reads one Bayer colour. The answer is in frame coordinates.
inline bool FastCentroidIn(const uint8_t* data, int width, int height,
                           int bitDepth, int stride,
                           int rx, int ry, int rw, int rh,
                           float& outX, float& outY) {
    if (!data || width <= 0 || height <= 0 || stride < 1) return false;
    const int x0 = ((std::max)(0, rx) / 2) * 2;
    const int y0 = ((std::max)(0, ry) / 2) * 2;
    const int x1 = (std::min)(width,  rx + rw);
    const int y1 = (std::min)(height, ry + rh);
    if (x1 <= x0 || y1 <= y0) return false;
    const int bytes = (bitDepth == 16) ? 2 : 1;
    const int high  = bytes - 1;
    const size_t rowBytes = (size_t)width * bytes;

    int peak = 0;
    for (int y = y0; y < y1; y += stride) {
        const uint8_t* row = data + (size_t)y * rowBytes + high;
        for (int x = x0; x < x1; x += stride) {
            const int v = row[(size_t)x * bytes];
            if (v > peak) peak = v;
        }
    }
    constexpr int kMinPeak = 32;   // below this it is noise, not a target
    if (peak < kMinPeak) return false;

    const int floorV = peak / 2;
    double sum = 0.0, sumX = 0.0, sumY = 0.0;
    int count = 0;
    for (int y = y0; y < y1; y += stride) {
        const uint8_t* row = data + (size_t)y * rowBytes + high;
        for (int x = x0; x < x1; x += stride) {
            const int v = row[(size_t)x * bytes];
            if (v <= floorV) continue;
            const double w = v - floorV;
            sum += w; sumX += w * x; sumY += w * y; ++count;
        }
    }
    if (count < 1 || sum <= 0.0) return false;
    outX = (float)(sumX / sum);
    outY = (float)(sumY / sum);
    return true;
}

inline bool FastCentroid(const uint8_t* data, int width, int height,
                         int bitDepth, int stride,
                         float& outX, float& outY) {
    return FastCentroidIn(data, width, height, bitDepth, stride,
                          0, 0, width, height, outX, outY);
}

// Sensor edges, as bits, for EdgeMask() and RoiEdgeWatch.
enum RoiEdge : int { kEdgeLeft = 1, kEdgeRight = 2, kEdgeTop = 4, kEdgeBottom = 8 };

class RoiFollower {
public:
    static constexpr int kStepX = 8;           // as the ROI placement aligns
    static constexpr int kStepY = 2;           // keeps the Bayer pattern
    static constexpr int kLandingTimeoutFrames = 60;
    static constexpr int kMaxUnconfirmed = 3;
    static constexpr int kJumpConfirmFrames = 3;

    struct Move { bool move = false; int x = 0, y = 0; };

    void Arm(int originX, int originY, int frameW, int frameH,
             int sensorW, int sensorH) {
        *this = RoiFollower{};
        m_armed = frameW > 0 && frameH > 0 &&
                  (frameW < sensorW || frameH < sensorH);
        m_x = m_homeX = originX;
        m_y = m_homeY = originY;
        m_w = frameW; m_h = frameH;
        m_maxX = ((std::max)(0, sensorW - frameW) / kStepX) * kStepX;
        m_maxY = ((std::max)(0, sensorH - frameH) / kStepY) * kStepY;
        m_deadband = (float)(std::max)(12, (std::min)(frameW, frameH) / 10);
        m_jumpPx   = (float)(std::max)(frameW, frameH) * 0.5f;
        // Warn with half a frame of travel left: at the 5 to 50 px/s a
        // struggling mount drifts at 0.2"/px, several seconds to minutes.
        // UNVERIFIED(item 90): enough warning to nudge the mount before the window reaches the edge
        m_edgeMarginX = (std::max)(64, frameW / 2);
        m_edgeMarginY = (std::max)(64, frameH / 2);
    }

    void Disarm() { m_armed = false; m_waiting = false; }

    Move Update(float cx, float cy, bool valid) {
        Move none;
        if (!m_armed) return none;

        if (m_waiting) {
            ++m_waited;
            if (valid &&
                Dist(cx, cy, m_expectX, m_expectY) < Dist(cx, cy, m_beforeX, m_beforeY)) {
                m_waiting = false;
                m_unconfirmed = 0;
                ++m_landed;
                m_lastLanding = m_waited;
                m_maxLanding = (std::max)(m_maxLanding, m_waited);
                m_lastX = cx; m_lastY = cy; m_haveLast = true;
            } else if (m_waited >= kLandingTimeoutFrames) {
                RefuseMove();
            }
            return none;
        }

        if (!valid) return none;              // hold; do not chase noise

        if (m_haveLast && Dist(cx, cy, m_lastX, m_lastY) > m_jumpPx) {
            // One odd frame must not throw the window across the sensor.
            // Three in agreement mean the target really is there.
            const bool agrees = m_jumpFrames > 0 &&
                                Dist(cx, cy, m_jumpX, m_jumpY) <= m_jumpPx;
            m_jumpFrames = agrees ? m_jumpFrames + 1 : 1;
            m_jumpX = cx; m_jumpY = cy;
            if (m_jumpFrames < kJumpConfirmFrames) return none;
        }
        m_jumpFrames = 0;
        m_lastX = cx; m_lastY = cy; m_haveLast = true;

        const float ex = cx - m_w * 0.5f, ey = cy - m_h * 0.5f;
        if (std::fabs(ex) <= m_deadband && std::fabs(ey) <= m_deadband) {
            m_pinned = 0;
            return none;
        }

        const int wantX = m_x + Quantise(ex, kStepX);
        const int wantY = m_y + Quantise(ey, kStepY);
        const int nx = (std::clamp)(wantX, 0, m_maxX);
        const int ny = (std::clamp)(wantY, 0, m_maxY);
        // Where the window wanted to go and the sensor would not let it.
        m_pinned = 0;
        if (std::fabs(ex) > m_deadband) {
            if (wantX < 0)      m_pinned |= kEdgeLeft;
            if (wantX > m_maxX) m_pinned |= kEdgeRight;
        }
        if (std::fabs(ey) > m_deadband) {
            if (wantY < 0)      m_pinned |= kEdgeTop;
            if (wantY > m_maxY) m_pinned |= kEdgeBottom;
        }
        if (nx == m_x && ny == m_y) return none;    // against the edge

        if (nx != m_x) m_driftX = nx < m_x ? -1 : 1;
        if (ny != m_y) m_driftY = ny < m_y ? -1 : 1;
        m_prevX = m_x; m_prevY = m_y;
        m_beforeX = cx; m_beforeY = cy;
        m_expectX = cx - (float)(nx - m_x);
        m_expectY = cy - (float)(ny - m_y);
        m_x = nx; m_y = ny;
        m_waiting = true; m_waited = 0;
        ++m_moves;
        none.move = true; none.x = nx; none.y = ny;
        return none;
    }

    // The move did not happen: the SDK refused it, or it never landed.
    void RefuseMove() {
        m_x = m_prevX; m_y = m_prevY;
        m_waiting = false;
        if (++m_unconfirmed >= kMaxUnconfirmed) {
            m_armed = false;
            m_gaveUp = true;
        }
    }

    bool Armed()     const { return m_armed; }
    bool GaveUp()    const { return m_gaveUp; }
    bool Waiting()   const { return m_waiting; }
    int  OriginX()   const { return m_x; }
    int  OriginY()   const { return m_y; }
    int  OffsetX()   const { return m_x - m_homeX; }
    int  OffsetY()   const { return m_y - m_homeY; }
    int  Moves()     const { return m_moves; }
    int  Landed()    const { return m_landed; }
    int  MaxLandingFrames() const { return m_maxLanding; }
    float DeadbandPx() const { return m_deadband; }

    // Which sensor edges the window is running into: the target is past
    // the deadband and the window can go no further that way, or the
    // window has moved that way and has less than the margin left. A
    // full-width frame has no room across, so only the first applies.
    // Zero when disarmed.
    int EdgeMask() const {
        if (!m_armed) return 0;
        int m = m_pinned;
        if (m_maxX > 0) {
            if (m_driftX < 0 && m_x < m_edgeMarginX)          m |= kEdgeLeft;
            if (m_driftX > 0 && m_maxX - m_x < m_edgeMarginX) m |= kEdgeRight;
        }
        if (m_maxY > 0) {
            if (m_driftY < 0 && m_y < m_edgeMarginY)          m |= kEdgeTop;
            if (m_driftY > 0 && m_maxY - m_y < m_edgeMarginY) m |= kEdgeBottom;
        }
        return m;
    }

private:
    static float Dist(float ax, float ay, float bx, float by) {
        return std::hypot(ax - bx, ay - by);
    }
    static int Quantise(float e, int step) {
        return (int)std::lround(e / step) * step;
    }

    bool  m_armed = false, m_gaveUp = false, m_waiting = false, m_haveLast = false;
    int   m_x = 0, m_y = 0, m_homeX = 0, m_homeY = 0, m_prevX = 0, m_prevY = 0;
    int   m_w = 0, m_h = 0, m_maxX = 0, m_maxY = 0;
    float m_deadband = 0, m_jumpPx = 0;
    float m_expectX = 0, m_expectY = 0, m_beforeX = 0, m_beforeY = 0;
    float m_lastX = 0, m_lastY = 0, m_jumpX = 0, m_jumpY = 0;
    int   m_waited = 0, m_jumpFrames = 0, m_unconfirmed = 0;
    int   m_moves = 0, m_landed = 0, m_lastLanding = 0, m_maxLanding = 0;
    int   m_edgeMarginX = 0, m_edgeMarginY = 0, m_pinned = 0;
    int   m_driftX = 0, m_driftY = 0;
};

// When to say that the window is near an edge: an edge the first time it
// appears, and again only after kRepeatSec if it is still there, so a
// window sitting on the margin does not say it on every frame.
class RoiEdgeWatch {
public:
    static constexpr double kRepeatSec = 60.0;

    // The edges to announce now, out of `mask`.
    int Step(int mask, double nowSec) {
        int say = 0;
        for (int i = 0; i < 4; ++i) {
            const int bit = 1 << i;
            if (!(mask & bit)) continue;
            if (m_said[i] < 0.0 || nowSec - m_said[i] >= kRepeatSec) {
                say |= bit;
                m_said[i] = nowSec;
            }
        }
        return say;
    }
    void Reset() { for (double& t : m_said) t = -1.0; }

    // "left", "top and right": the frame's edges as the preview shows them.
    static const char* Words(int mask) {
        static const char* const kNames[16] = {
            "", "left", "right", "left and right",
            "top", "top-left", "top-right", "top, left and right",
            "bottom", "bottom-left", "bottom-right", "bottom, left and right",
            "top and bottom", "top, bottom and left", "top, bottom and right", "every"};
        return kNames[mask & 15];
    }

private:
    double m_said[4] = {-1.0, -1.0, -1.0, -1.0};
};

// 2026-12-12, the owner, on who centres the planet once FOLLOW holds it:
// "it should be a warm handoff. So if the box is better for viewing we
// use that. The default is always the center."
//
// PLANET LOCK is fed the target plus Weight() times the window's offset.
// At 1 it sees the true error on the sensor and the mount walks the
// window home (Center, today's behaviour and the default). At 0 it sees
// the target where the window holds it, in the middle, so the mount
// makes no corrections and the window takes all of the drift (Window).
// The weight never jumps: it moves by at most 1/kRampSec a second, so
// what PLANET LOCK sees changes gradually and the mount eases in or out.
//
// Auto starts with the mount. It hands to the window when the planet is
// high (alt-az mounts struggle near the zenith; above 75 degrees unless
// the rig says otherwise) or when the mount has
// not brought the window home for kStruggleSec. It hands back when the
// window nears a sensor edge, when the planet drops below the high band,
// or after kRetrySec, to try the mount again, because the centre is the
// default. Every number here is a guess until a night with the mount
// struggling high in the sky shows what it should be.
enum class FollowHandoffMode { Center = 0, Auto = 1, Window = 2 };

inline FollowHandoffMode ParseFollowHandoff(const char* s) {
    if (!s) return FollowHandoffMode::Center;
    const char c = (char)(*s | 0x20);
    if (c == 'a') return FollowHandoffMode::Auto;
    if (c == 'w') return FollowHandoffMode::Window;
    return FollowHandoffMode::Center;
}
inline const char* FollowHandoffName(FollowHandoffMode m) {
    return m == FollowHandoffMode::Auto ? "auto"
         : m == FollowHandoffMode::Window ? "window" : "center";
}

class FollowHandoff {
public:
    // UNVERIFIED(item 90): slow enough that the mount eases in without a jump in the image
    static constexpr double kRampSec     = 10.0;
    // The owner's rig held Jupiter "perfectly" at 65 degrees (2026-12-12),
    // so the default band starts above that. RigConfig can move it.
    // UNVERIFIED(item 90): where this alt-az mount starts to struggle to hold a planet
    static constexpr double kDefaultHighAltDeg = 75.0;
    // UNVERIFIED(item 90): far enough below the high band that the handoff does not flicker
    static constexpr double kAltHysteresisDeg  = 5.0;
    // UNVERIFIED(item 90): long enough that a normal walk home is not called struggling
    static constexpr double kStruggleSec = 30.0;
    // UNVERIFIED(item 90): how long the window holds before the mount is tried again
    static constexpr double kRetrySec    = 300.0;
    // UNVERIFIED(item 90): after an edge, how long the mount keeps it before the window may take it again
    static constexpr double kEdgeHoldSec = 120.0;

    enum Event { kNone = 0, kToWindow = 1, kToMount = 2 };
    enum Why { kWhyNone = 0, kWhyHigh, kWhyStruggle, kWhyEdge, kWhyLower, kWhyRetry, kWhyMode };

    struct In {
        double nowSec    = 0.0;
        bool   armed     = false;  // FOLLOW is moving the window
        bool   locked    = false;  // PLANET LOCK is LOCKED
        int    edgeMask  = 0;      // RoiFollower::EdgeMask()
        float  offsetPx  = 0.f;    // how far the window is from home
        int    frameW    = 0;      // the window's width
        double altDeg    = -1.0;   // the mount's altitude, or <= 0 unknown
    };

    void SetMode(FollowHandoffMode m) { m_mode = m; }
    FollowHandoffMode Mode() const { return m_mode; }
    // Where Auto hands to the window; it hands back kAltHysteresisDeg lower.
    // Out-of-range values keep the default.
    void SetHighAltitude(double deg) {
        m_highAlt = (deg >= 20.0 && deg <= 89.0) ? deg : kDefaultHighAltDeg;
    }
    double HighAltitude() const { return m_highAlt; }

    // Advance one render tick. Returns kToWindow or kToMount when the
    // target changes; Weight() then ramps towards it.
    int Step(const In& in) {
        const double dt = m_lastSec < 0.0 ? 0.0 : (std::max)(0.0, in.nowSec - m_lastSec);
        m_lastSec = in.nowSec;
        int ev = kNone;
        bool wantWindow = m_window;

        if (!in.armed) {
            // No window to hand to: the mount has it, at once, because the
            // offset is zero and so is what changing the weight would move.
            if (m_window) ev = kToMount;
            m_window = false; m_weight = 1.0f; m_why = kWhyNone;
            m_struggleRef = 0.f; m_struggleSince = in.nowSec;
            return ev;
        }

        if (m_mode == FollowHandoffMode::Center) {
            wantWindow = false;
            if (m_window) m_why = kWhyMode;
        } else if (m_mode == FollowHandoffMode::Window) {
            wantWindow = true;
            if (!m_window) m_why = kWhyMode;
        } else if (!in.locked) {
            // PLANET LOCK is not centring anything, so there is nothing to
            // hand over; the window holds the planet either way.
            wantWindow = false;
        } else if (m_window) {
            const bool high = in.altDeg > 0.0 && in.altDeg >= m_highAlt - kAltHysteresisDeg;
            if (in.edgeMask) {
                wantWindow = false; m_why = kWhyEdge; m_holdUntil = in.nowSec + kEdgeHoldSec;
            } else if (m_why == kWhyHigh && in.altDeg > 0.0 && !high) {
                wantWindow = false; m_why = kWhyLower;
            } else if (m_why != kWhyHigh && in.nowSec - m_since >= kRetrySec) {
                wantWindow = false; m_why = kWhyRetry;
            }
        } else if (in.nowSec >= m_holdUntil && m_weight >= 1.0f) {
            if (in.altDeg > 0.0 && in.altDeg >= m_highAlt) {
                wantWindow = true; m_why = kWhyHigh;
            } else if (Struggling(in)) {
                wantWindow = true; m_why = kWhyStruggle;
            }
        }
        if (!wantWindow && m_window) { m_struggleRef = 0.f; m_struggleSince = in.nowSec; }

        if (wantWindow != m_window) {
            m_window = wantWindow;
            m_since = in.nowSec;
            ev = m_window ? kToWindow : kToMount;
        }
        const float target = m_window ? 0.0f : 1.0f;
        const float stepW = (float)(dt / kRampSec);
        if (m_weight < target) m_weight = (std::min)(target, m_weight + stepW);
        else if (m_weight > target) m_weight = (std::max)(target, m_weight - stepW);
        return ev;
    }

    float Weight() const { return m_weight; }
    bool  WindowHolds() const { return m_window; }
    Why   LastWhy() const { return m_why; }
    void  Reset() {
        m_window = false; m_weight = 1.0f; m_lastSec = -1.0; m_since = 0.0;
        m_holdUntil = 0.0; m_why = kWhyNone; m_struggleRef = 0.f; m_struggleSince = 0.0;
    }

    static const char* WhyWords(Why w) {
        switch (w) {
            case kWhyHigh:     return "the planet is high in the sky";
            case kWhyStruggle: return "the mount is not bringing it back to the middle";
            case kWhyEdge:     return "the window is near the sensor's edge";
            case kWhyLower:    return "the planet is lower in the sky";
            case kWhyRetry:    return "trying the mount again";
            case kWhyMode:     return "the FOLLOW setting changed";
            default:           return "";
        }
    }

private:
    // The window has stayed away from home, without getting closer, for
    // kStruggleSec. Closer means a tenth nearer than the last best.
    bool Struggling(const In& in) {
        const float farPx = (float)(std::max)(32, in.frameW / 10);
        if (in.offsetPx < farPx) {
            m_struggleRef = 0.f; m_struggleSince = in.nowSec;
            return false;
        }
        if (m_struggleRef <= 0.f || in.offsetPx < 0.9f * m_struggleRef) {
            m_struggleRef = in.offsetPx; m_struggleSince = in.nowSec;
            return false;
        }
        return in.nowSec - m_struggleSince >= kStruggleSec;
    }

    FollowHandoffMode m_mode = FollowHandoffMode::Center;
    double m_highAlt = kDefaultHighAltDeg;
    bool   m_window = false;
    float  m_weight = 1.0f;
    double m_lastSec = -1.0;
    double m_since = 0.0;
    double m_holdUntil = 0.0;
    Why    m_why = kWhyNone;
    float  m_struggleRef = 0.f;
    double m_struggleSince = 0.0;
};

// The follower between its two threads. OnFrame runs on the capture
// thread; everything else on the render loop. Disarmed, OnFrame is one
// relaxed load, so the path nobody asked for costs nothing.
class RoiFollowLink {
public:
    static constexpr int kStride = 4;

    enum class Mode : int { Unknown, Disc, Surface };

    // Runs on the capture thread, so the SDK is only ever called from
    // the thread that is already talking to it.
    void SetMover(std::function<bool(int, int)> mover) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_mover = std::move(mover);
    }

    void Arm(int originX, int originY, int frameW, int frameH,
             int sensorW, int sensorH) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_f.Arm(originX, originY, frameW, frameH, sensorW, sensorH);
        m_surface.Reset();
        m_mode.store((int)Mode::Unknown, std::memory_order_relaxed);
        Publish();
    }

    void Disarm() {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_f.Disarm();
        Publish();
    }

    // Forget a give-up, so the button can try again.
    void Reset() {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_f = RoiFollower{};
        Publish();
    }

    void OnFrame(const uint8_t* data, int width, int height, int bitDepth) {
        if (!m_armed.load(std::memory_order_relaxed)) return;
        if (CurrentMode() == Mode::Unknown) {
            const bool filled = FrameIsFilled(data, width, height, bitDepth, kStride);
            m_mode.store((int)(filled ? Mode::Surface : Mode::Disc),
                         std::memory_order_relaxed);
        }
        float cx = 0.f, cy = 0.f;
        bool valid = false;
        const bool surface = CurrentMode() == Mode::Surface;
        if (!surface)
            valid = FastCentroid(data, width, height, bitDepth, kStride, cx, cy);

        std::lock_guard<std::mutex> lk(m_mutex);
        if (surface)
            valid = m_surface.Measure(data, width, height, bitDepth, cx, cy);
        const int fromX = m_f.OriginX(), fromY = m_f.OriginY();
        const RoiFollower::Move m = m_f.Update(cx, cy, valid);
        if (m.move) {
            if (surface) m_surface.ExpectMove(m.x - fromX, m.y - fromY);
            if (!m_mover || !m_mover(m.x, m.y)) m_f.RefuseMove();
        }
        if (surface && !m_f.Waiting()) m_surface.ClearExpect();
        Publish();
    }

    bool Armed()   const { return m_armed.load(std::memory_order_relaxed); }
    int  OffsetX() const { return m_offX.load(std::memory_order_relaxed); }
    int  OffsetY() const { return m_offY.load(std::memory_order_relaxed); }
    int  OriginX() const { return m_orgX.load(std::memory_order_relaxed); }
    int  OriginY() const { return m_orgY.load(std::memory_order_relaxed); }
    bool GaveUp()  const { return m_gaveUp.load(std::memory_order_relaxed); }
    int  EdgeMask() const { return m_edge.load(std::memory_order_relaxed); }
    Mode CurrentMode() const { return (Mode)m_mode.load(std::memory_order_relaxed); }

    RoiFollower Snapshot() {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_f;
    }

    int SurfaceLostFrames() {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_surface.LostFrames();
    }
    int SurfaceRefreshes() {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_surface.Refreshes();
    }

private:
    void Publish() {
        m_armed.store(m_f.Armed(), std::memory_order_relaxed);
        m_gaveUp.store(m_f.GaveUp(), std::memory_order_relaxed);
        // Disarmed, the window stays where it went and the render loop
        // takes that as the new origin, so there is no offset left to
        // add: a stale one sent PLANET LOCK the wrong error.
        m_offX.store(m_f.Armed() ? m_f.OffsetX() : 0, std::memory_order_relaxed);
        m_offY.store(m_f.Armed() ? m_f.OffsetY() : 0, std::memory_order_relaxed);
        m_edge.store(m_f.EdgeMask(), std::memory_order_relaxed);
        m_orgX.store(m_f.OriginX(), std::memory_order_relaxed);
        m_orgY.store(m_f.OriginY(), std::memory_order_relaxed);
    }

    std::mutex        m_mutex;
    RoiFollower       m_f;
    SurfaceLock       m_surface;
    std::function<bool(int, int)> m_mover;
    std::atomic<int>  m_mode{0};
    std::atomic<bool> m_armed{false}, m_gaveUp{false};
    std::atomic<int>  m_offX{0}, m_offY{0}, m_orgX{0}, m_orgY{0}, m_edge{0};
};

} // namespace raduk::core
