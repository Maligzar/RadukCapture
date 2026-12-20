#pragma once
// ============================================================
// ChaseSolve.h -- Phase 208.0: CHASE, where the planet went after it
// left the frame, and the search that brings it back
// ============================================================
//
// 2026-12-19, 20:32-20:33, Saturn at alt 51 az 216 (the owner's night,
// read from the live log and telemetry.db by his StarMachine session):
// the altitude axis ran away by itself, the planet accelerating from 5 to
// 280 px/s along the altitude direction while PLANET LOCK cut its altitude
// command toward -1 "/s. Guiding was abandoned at 20:32:35 with the planet
// 918 px off centre; the hand control took over and the planet drifted
// about 6 px/s down-left until it left through the bottom edge near x 590
// at 20:33:40. After that the search found nothing and sent no mount
// command. The owner: "we should build a feature that 'chases' the
// centroid down, upon request, after it leaves the frame. we should be
// able to predict the trajectory based on what caused it to leave".
//
// What is known at the moment of loss is enough to say where it went:
//   - where the planet sat in the image, frame by frame, until it left;
//   - whether PLANET LOCK was driving the axes then or the hand control was;
//   - the lock's own calibration (which way the azimuth and altitude axes
//     move the image, px per arcsecond), kept after the lock discards it;
//   - where the hand control said it pointed near that moment.
// From the image track, through the calibration, the planet's position
// in the hand control's own frame (where the encoders must point to see
// it) and how fast that was changing, in arcseconds on the sky. A slipping
// clutch moves the tube without moving the encoders, and that is exactly
// what this sees: the image moves, the reported position does not.
//
// The cause decides how the motion is carried past the last frame:
//   AltFall    fast along altitude and speeding up (the 20:32 runaway):
//              it slows once the motor stops; carried on with a decay and
//              searched along the whole path out to plain continuation.
//   StickSlip  an abrupt jump along altitude from near standstill (the
//              stall, wind-up and ~300 px snap of 20:15 and 20:19): a snap
//              travels a bounded distance; searched both ways along it.
//   HandDrift  a steady drift with the hand control tracking (20:32:35 to
//              20:33:40): carried on in a straight line at that rate.
//   RateError  a steady drift while PLANET LOCK drove: carried on in a
//              line, wider, since the hand control's rate replaces the
//              lock's once it hands back.
//   Gust       a jolt that does not keep going: back where it sat before.
//   Unknown    too few frames: around the last place it was seen.
//
// The search is LocateSearch's step-and-look (core/LocateSearch.h), given
// its look points by ChasePattern: nearest to the prediction first in an
// ellipse along the path, and none farther than maxFromLastDeg from where
// the planet was last seen. Each point is relative to the prediction at
// the moment of the move, so a steady drift is followed while it searches.
//
// Pure: no I/O, no Windows, no mount. main.cpp records, decides and moves;
// tests/chase.cpp drives every cause on a simulated sky.
//
// UNVERIFIED(item 145): CHASE brings a planet back after a real loss at the scope
// ============================================================

#include "GuideSolve.h"
#include "LocateSearch.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

namespace raduk::core {

enum class ChaseCause : int { Unknown, AltFall, StickSlip, HandDrift, RateError, Gust };

inline const char* ChaseCauseName(ChaseCause c) {
    switch (c) {
        case ChaseCause::Unknown:   return "unknown";
        case ChaseCause::AltFall:   return "altitude runaway";
        case ChaseCause::StickSlip: return "altitude stick-slip snap";
        case ChaseCause::HandDrift: return "drift on the hand control's tracking";
        case ChaseCause::RateError: return "drift while PLANET LOCK drove";
        case ChaseCause::Gust:      return "a jolt (wind or a knock)";
    }
    return "?";
}

// One analysed frame, in full-sensor pixels.
struct ChaseSample {
    double t = 0.0;        // seconds, steady clock
    float  x = 0.0f, y = 0.0f;
    bool   valid = false;  // a centroid
    bool   driven = false; // PLANET LOCK was driving the axes (calibrating, centring, locked)
};

// The image <-> axis map from a lock's calibration (GuideCalibration):
// px per ms of a GUIDE_OFFSET_AS offset, East = +azimuth, North = +altitude,
// in the encoders' own sense (CentroidTracker's axis sign is already in it).
struct ChaseAxes {
    bool  valid = false;
    float ex = 0, ey = 0, nx = 0, ny = 0;
    float offsetAs = 10.0f;     // CentroidTracker::GUIDE_OFFSET_AS
    float calAltDeg = -1.0f;
    double when = 0.0;          // steady seconds it was taken

    // Where the encoders must go, relative to where they point, to put a
    // planet seen dx, dy px from the pointing at the pointing: on-sky
    // arcseconds (azimuth times cos(alt)) and altitude arcseconds.
    bool PlanetOffset(float dx, float dy, float altNowDeg, double& azSkyAs, double& altAs) const {
        if (!valid) return false;
        GuideResponse r{ex, ey, nx, ny};
        r = RescaleForAltitude(r, calAltDeg, altNowDeg);
        const GuidePulses p = SolveGuidePulses(r, -dx, -dy);
        if (!p.valid) return false;
        const double c = std::cos((altNowDeg >= 0 ? altNowDeg : 45.0) * 3.14159265358979 / 180.0);
        azSkyAs = p.eastMs * offsetAs / 1000.0 * c;
        altAs   = p.northMs * offsetAs / 1000.0;
        return true;
    }
};

// The frame the samples were taken in, for the exit edge.
struct ChaseFrame {
    float sensorW = 3840, sensorH = 2160;   // the pointing is the sensor's centre
    float roiX0 = 0, roiY0 = 0, roiX1 = 3840, roiY1 = 2160;
    float altDeg = 45.0f;                   // the planet's altitude (cos(alt) for azimuth)
    float plateScale = 0.203f;              // "/px, for a classification with no calibration
};

// What the last frames say, at the moment the planet was last seen.
struct ChaseLoss {
    bool   ok = false;
    std::string why;           // when not ok
    ChaseCause cause = ChaseCause::Unknown;
    double tLast = 0.0;
    float  lastX = 0, lastY = 0;
    std::string exitEdge;      // "bottom", "left", ... the ROI side it was nearest
    bool   nearEdge = false;   // last seen near that side, or heading for it fast: it left, not faded
    bool   axesKnown = false;  // false: offsets below are in the image frame, for the cause only
    // The planet's offset from the pointing at tLast, and its rate and
    // acceleration, on-sky arcseconds (x: azimuth * cos(alt), y: altitude).
    double offX = 0, offY = 0;
    double vX = 0, vY = 0;
    double aX = 0, aY = 0;
    double medX = 0, medY = 0; // where it sat over the window (a jolt's way back)
    double snapAs = 0.0;       // a snap's size, for StickSlip
    double pxPerSec = 0.0;     // image speed at exit
    double edgePx = 0.0;       // how far from the nearest ROI side it was last seen
    int    samples = 0;
    float  drivenShare = 0.0f;

    double Speed() const { return std::hypot(vX, vY); }
    std::string Summary() const {
        char b[320];
        std::snprintf(b, sizeof b,
                      "%s; left near the %s edge at (%.0f, %.0f) px moving %.0f px/s; "
                      "%.0f\"/s on the sky (az %+.1f, alt %+.1f), %d frames, %.0f%% while PLANET LOCK drove%s",
                      ChaseCauseName(cause), exitEdge.empty() ? "?" : exitEdge.c_str(), lastX, lastY, pxPerSec,
                      Speed(), vX, vY, samples, drivenShare * 100.0f,
                      axesKnown ? "" : "; no calibration, so where it went is not known, only around where it left");
        return b;
    }
};

// A least-squares fit of position against time (t relative to tLast).
struct ChaseFit { double p = 0, v = 0, a = 0, rms = 0; bool ok = false; };

inline ChaseFit FitTrack(const std::vector<double>& t, const std::vector<double>& p, bool quadratic) {
    ChaseFit f;
    const size_t n = t.size();
    if (n < 2) { if (n == 1) { f.p = p[0]; f.ok = true; } return f; }
    if (!quadratic || n < 4) {
        double st = 0, sp = 0, stt = 0, stp = 0;
        for (size_t i = 0; i < n; ++i) { st += t[i]; sp += p[i]; stt += t[i] * t[i]; stp += t[i] * p[i]; }
        const double d = n * stt - st * st;
        if (std::fabs(d) < 1e-12) { f.p = sp / n; f.ok = true; }
        else { f.v = (n * stp - st * sp) / d; f.p = (sp - f.v * st) / n; f.ok = true; }
    } else {
        // Normal equations for p + v t + c t^2.
        double s[5] = {0, 0, 0, 0, 0}, r[3] = {0, 0, 0};
        for (size_t i = 0; i < n; ++i) {
            double tk = 1.0;
            for (int k = 0; k < 5; ++k) { s[k] += tk; if (k < 3) r[k] += tk * p[i]; tk *= t[i]; }
        }
        double M[3][4] = {{s[0], s[1], s[2], r[0]}, {s[1], s[2], s[3], r[1]}, {s[2], s[3], s[4], r[2]}};
        for (int c = 0; c < 3; ++c) {
            int piv = c;
            for (int k = c + 1; k < 3; ++k) if (std::fabs(M[k][c]) > std::fabs(M[piv][c])) piv = k;
            if (std::fabs(M[piv][c]) < 1e-12) return FitTrack(t, p, false);
            if (piv != c) for (int k = 0; k < 4; ++k) std::swap(M[c][k], M[piv][k]);
            for (int k = 0; k < 3; ++k) if (k != c) {
                const double m = M[k][c] / M[c][c];
                for (int j = c; j < 4; ++j) M[k][j] -= m * M[c][j];
            }
        }
        f.p = M[0][3] / M[0][0]; f.v = M[1][3] / M[1][1]; f.a = 2.0 * M[2][3] / M[2][2]; f.ok = true;
    }
    double ss = 0;
    for (size_t i = 0; i < n; ++i) { const double e = p[i] - (f.p + f.v * t[i] + 0.5 * f.a * t[i] * t[i]); ss += e * e; }
    f.rms = std::sqrt(ss / n);
    return f;
}

// Thresholds, named so the tests and the Help say the same thing.
inline constexpr double kChaseFastAs      = 15.0;  // "/s: past this the planet was not drifting, it was thrown
inline constexpr double kChaseAltShare    = 0.7;   // share of the speed along altitude for an altitude cause
inline constexpr double kChaseAbrupt      = 0.25;  // speed just before, against speed at exit, for a snap
inline constexpr double kChaseSpeedingUp  = 1.0;   // "/s^2 along the motion: speeding up
inline constexpr double kChaseSnapMinAs   = 60.0;  // a snap goes at least this far (~300 px at 0.2 "/px)
inline constexpr double kChaseWindowSec   = 20.0;  // frames looked at before the loss
inline constexpr double kChaseFitSec      = 6.0;   // the exit fit
inline constexpr double kChaseLateSec     = 1.5;   // "at exit"
inline constexpr double kChaseMissSec     = 2.0;   // gone this long counts as left

inline ChaseLoss AnalyseLoss(const std::deque<ChaseSample>& all, const ChaseAxes& axes, const ChaseFrame& fr) {
    ChaseLoss L;
    const ChaseSample* last = nullptr;
    for (auto it = all.rbegin(); it != all.rend(); ++it) if (it->valid) { last = &*it; break; }
    if (!last) { L.why = "no frame saw the planet before it left"; return L; }
    L.tLast = last->t; L.lastX = last->x; L.lastY = last->y;
    {
        const float dl = last->x - fr.roiX0, dr = fr.roiX1 - last->x, dt = last->y - fr.roiY0, db = fr.roiY1 - last->y;
        const float m = (std::min)((std::min)(dl, dr), (std::min)(dt, db));
        L.exitEdge = m == db ? "bottom" : m == dt ? "top" : m == dl ? "left" : "right";
        L.edgePx = m;
    }
    L.axesKnown = axes.valid;
    const float cx0 = fr.sensorW * 0.5f, cy0 = fr.sensorH * 0.5f;
    auto toSky = [&](float x, float y, double& sx, double& sy) {
        if (L.axesKnown && axes.PlanetOffset(x - cx0, y - cy0, fr.altDeg, sx, sy)) return;
        // No calibration: the image frame itself, for the cause only.
        sx = (x - cx0) * fr.plateScale; sy = -(y - cy0) * fr.plateScale;
    };
    std::vector<double> tw, xw, yw, pxw, pyw; int driven = 0;
    for (const auto& s : all) {
        if (!s.valid || s.t < L.tLast - kChaseWindowSec || s.t > L.tLast) continue;
        double sx, sy; toSky(s.x, s.y, sx, sy);
        tw.push_back(s.t - L.tLast); xw.push_back(sx); yw.push_back(sy);
        pxw.push_back(s.x); pyw.push_back(s.y);
        if (s.driven) ++driven;
    }
    L.samples = (int)tw.size();
    L.drivenShare = L.samples ? (float)driven / L.samples : 0.0f;
    toSky(last->x, last->y, L.offX, L.offY);
    if (L.samples > 0) {
        auto med = [](std::vector<double> v) { std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end()); return v[v.size() / 2]; };
        L.medX = med(xw); L.medY = med(yw);
    }
    L.ok = true;
    const float roiMin = (std::min)(fr.roiX1 - fr.roiX0, fr.roiY1 - fr.roiY0);
    L.nearEdge = L.edgePx < 0.15 * roiMin;
    if (L.samples < 3) { L.cause = ChaseCause::Unknown; return L; }

    auto window = [&](double from, double to, std::vector<double>& t, std::vector<double>& x, std::vector<double>& y,
                      std::vector<double>* px = nullptr, std::vector<double>* py = nullptr) {
        t.clear(); x.clear(); y.clear(); if (px) px->clear(); if (py) py->clear();
        for (size_t i = 0; i < tw.size(); ++i) if (tw[i] >= from && tw[i] <= to) {
            t.push_back(tw[i]); x.push_back(xw[i]); y.push_back(yw[i]);
            if (px) px->push_back(pxw[i]);
            if (py) py->push_back(pyw[i]);
        }
    };
    std::vector<double> t, x, y, px, py;
    window(-kChaseFitSec, 0.0, t, x, y, &px, &py);
    const ChaseFit fx = FitTrack(t, x, true), fy = FitTrack(t, y, true);
    L.vX = fx.v; L.vY = fy.v; L.aX = fx.a; L.aY = fy.a;
    // Image speed at exit, from the late frames.
    std::vector<double> tl, xl, yl, pxl, pyl;
    window(-kChaseLateSec, 0.0, tl, xl, yl, &pxl, &pyl);
    if (tl.size() >= 2) {
        const ChaseFit a = FitTrack(tl, pxl, false), b = FitTrack(tl, pyl, false);
        L.pxPerSec = std::hypot(a.v, b.v);
        const ChaseFit lx = FitTrack(tl, xl, false), ly = FitTrack(tl, yl, false);
        // The late fit is the better "at exit" when the motion is changing fast.
        if (std::hypot(lx.v, ly.v) > L.Speed()) { L.vX = lx.v; L.vY = ly.v; }
        // Fast enough to cross what was left of the frame in the next half-second or so.
        if (L.pxPerSec * 0.5 >= L.edgePx) L.nearEdge = true;
    }
    const double s = L.Speed();
    const double altShare = s > 0 ? std::fabs(L.vY) / s : 0.0;
    const double accAlong = s > 0 ? (L.aX * L.vX + L.aY * L.vY) / s : 0.0;
    // Speed just before the late window.
    std::vector<double> tp, xp, yp;
    window(-2.0 * kChaseLateSec - 1.0, -kChaseLateSec, tp, xp, yp);
    double before = -1.0;
    if (tp.size() >= 2) before = std::hypot(FitTrack(tp, xp, false).v, FitTrack(tp, yp, false).v);

    if (s >= kChaseFastAs) {
        if (before >= 0.0 && before < kChaseAbrupt * s) {
            if (altShare >= kChaseAltShare) {
                L.cause = ChaseCause::StickSlip;
                double moved = 0.0;
                if (!xl.empty()) moved = std::hypot(xl.back() - xl.front(), yl.back() - yl.front());
                L.snapAs = (std::max)(kChaseSnapMinAs, 1.5 * moved);
            } else {
                L.cause = ChaseCause::Gust;
            }
        } else if (altShare >= kChaseAltShare || (accAlong > kChaseSpeedingUp && altShare >= 0.5)) {
            L.cause = ChaseCause::AltFall;   // thrown along altitude, or speeding up mostly along it
        } else {
            L.cause = ChaseCause::Gust;
        }
        return L;
    }
    // Slow: a drift, unless the track jitters far more than it moves.
    std::vector<double> ta, xa, ya;
    window(-kChaseWindowSec, 0.0, ta, xa, ya);
    const ChaseFit lx = FitTrack(ta, xa, false), ly = FitTrack(ta, ya, false);
    const double span = ta.empty() ? 0.0 : -ta.front();
    const double rms = std::hypot(lx.rms, ly.rms);
    if (rms > (std::max)(20.0, 0.5 * std::hypot(lx.v, ly.v) * span)) { L.cause = ChaseCause::Gust; return L; }
    L.vX = lx.v; L.vY = ly.v;   // a steady drift: the whole window measures it best
    L.cause = L.drivenShare < 0.5f ? ChaseCause::HandDrift : ChaseCause::RateError;
    return L;
}

// Where it is predicted to be now, and how sure: an ellipse along the path.
struct ChaseTuning {
    double fallTauSec = 3.0;     // rig.ini ChaseFallTauSec: a runaway slows over this once stopped
    double fallMaxSec = 20.0;    // a runaway is not carried on longer than this
    double rateKeepSec = 30.0;   // a lock's drift, carried this long before the hand control's rate rules
    double baseSigmaAs = 60.0;   // the least uncertainty, whatever the cause
    double maxSigmaAs = 3600.0;
};

struct ChasePrediction {
    double offX = 0, offY = 0;      // on-sky arcsec from the pointing at tLast
    double dirX = 1, dirY = 0;      // unit, along the path
    double sigAlongAs = 60, sigAcrossAs = 60;
    double dt = 0;
};

inline ChasePrediction PredictChase(const ChaseLoss& L, double now, const ChaseTuning& k = ChaseTuning()) {
    ChasePrediction P;
    P.dt = (std::max)(0.0, now - L.tLast);
    P.offX = L.offX; P.offY = L.offY;
    const double s = L.Speed();
    if (s > 1e-6) { P.dirX = L.vX / s; P.dirY = L.vY / s; }
    const double b = k.baseSigmaAs, dt = P.dt;
    double along = b, across = b, go = 0.0;
    if (!L.axesKnown) {
        // Nothing to carry: around where it was seen.
        along = across = 2.0 * b;
    } else switch (L.cause) {
        case ChaseCause::AltFall: {
            const double dMax = s * (std::min)(dt, k.fallMaxSec);
            go = s * k.fallTauSec * (1.0 - std::exp(-dt / k.fallTauSec));
            go = (std::min)(go, dMax);
            along = b + 0.5 * (dMax - go) + 0.3 * go;
            break;
        }
        case ChaseCause::StickSlip:
            go = 0.5 * L.snapAs;
            along = b + L.snapAs;
            break;
        case ChaseCause::HandDrift:
            go = s * dt;
            along = b + 0.2 * s * dt; across = b + 0.1 * s * dt;
            break;
        case ChaseCause::RateError: {
            go = s * (std::min)(dt, k.rateKeepSec);
            along = b + 0.3 * s * dt; across = b + 0.15 * s * dt;
            break;
        }
        case ChaseCause::Gust:
            P.offX = L.medX; P.offY = L.medY;
            along = across = b + 0.5 * std::hypot(L.offX - L.medX, L.offY - L.medY);
            break;
        case ChaseCause::Unknown:
            along = across = 2.0 * b;
            break;
    }
    P.offX += P.dirX * go; P.offY += P.dirY * go;
    P.sigAlongAs = (std::min)(along, k.maxSigmaAs);
    P.sigAcrossAs = (std::min)(across, k.maxSigmaAs);
    return P;
}

// The look points, sky degrees from the predicted centre (dx: azimuth on
// the sky, dy: altitude), nearest to the prediction first in its ellipse.
// Points farther than maxRadiusDeg from the centre on either axis, or more
// than maxFromLastDeg from where the planet was last seen (lastDx, lastDy,
// relative to the centre), are left out: the search stays bounded round
// the planet. ring is the ellipse layer, 0 = the centre; LocateSearch can
// go back to the centre between layers.
inline std::vector<LocatePoint> ChasePattern(const ChasePrediction& p, double stepXDeg, double stepYDeg,
                                             double maxRadiusDeg, double lastDx, double lastDy,
                                             double maxFromLastDeg) {
    std::vector<LocatePoint> out;
    if (stepXDeg <= 0 || stepYDeg <= 0 || maxRadiusDeg < 0) return out;
    const int nx = (int)std::floor(maxRadiusDeg / stepXDeg + 1e-9);
    const int ny = (int)std::floor(maxRadiusDeg / stepYDeg + 1e-9);
    // In step units the field is square; the ellipse is stretched along the
    // path by sigma, floored at one step so a sure prediction still looks
    // round it.
    const double sa = (std::max)(p.sigAlongAs / 3600.0, (std::max)(stepXDeg, stepYDeg));
    const double sc = (std::max)(p.sigAcrossAs / 3600.0, (std::min)(stepXDeg, stepYDeg));
    const double step = (std::min)(stepXDeg, stepYDeg);
    struct Cand { LocatePoint pt; double d2, e2; };
    std::vector<Cand> c;
    for (int j = -ny; j <= ny; ++j) for (int i = -nx; i <= nx; ++i) {
        const double dx = i * stepXDeg, dy = j * stepYDeg;
        if (std::hypot(dx - lastDx, dy - lastDy) > maxFromLastDeg + 1e-9) continue;
        const double al = dx * p.dirX + dy * p.dirY, ac = -dx * p.dirY + dy * p.dirX;
        const double d2 = (al / sa) * (al / sa) + (ac / sc) * (ac / sc);
        c.push_back({{dx, dy, 0}, d2, dx * dx + dy * dy});
    }
    std::stable_sort(c.begin(), c.end(), [](const Cand& a, const Cand& b) {
        if (std::fabs(a.d2 - b.d2) > 1e-9) return a.d2 < b.d2;
        return a.e2 < b.e2;
    });
    // Layers: one per sigma-step outward, in step units of the short axis.
    const double layer = (std::min)(sa, sc) / step;
    for (auto& k : c) {
        k.pt.ring = (int)std::floor(std::sqrt(k.d2) * layer + 0.5);
        out.push_back(k.pt);
    }
    if (!out.empty()) out.front().ring = 0;
    return out;
}

// The last minute of frames, the calibration, and the hand control's
// position near them. main.cpp feeds it every analysed frame while
// PLANET LOCK is on (any stage), and reads a loss from it.
class ChaseRecorder {
public:
    static constexpr double kKeepSec = 60.0;
    static constexpr double kMountKeepSec = 120.0;

    void Add(const ChaseSample& s) {
        m_s.push_back(s);
        while (!m_s.empty() && m_s.front().t < s.t - kKeepSec) m_s.pop_front();
    }
    void NoteAxes(const ChaseAxes& a) { if (a.valid) m_axes = a; }
    const ChaseAxes& Axes() const { return m_axes; }
    void NoteFrame(const ChaseFrame& f) { m_frame = f; }
    const ChaseFrame& Frame() const { return m_frame; }
    void NoteMount(double t, double raH, double decDeg) {
        m_m.push_back({t, raH, decDeg});
        while (!m_m.empty() && m_m.front().t < t - kMountKeepSec) m_m.pop_front();
    }
    // The hand control's position closest in time to t, within tolSec.
    bool MountNear(double t, double tolSec, double& raH, double& decDeg) const {
        const M* best = nullptr;
        for (const auto& m : m_m) if (!best || std::fabs(m.t - t) < std::fabs(best->t - t)) best = &m;
        if (!best || std::fabs(best->t - t) > tolSec) return false;
        raH = best->ra; decDeg = best->dec; return true;
    }
    const std::deque<ChaseSample>& Samples() const { return m_s; }

    // A loss: frames saw the planet, and the newest frames for kChaseMissSec
    // have not. Its time is the last frame that saw it.
    bool Lost(double now, double* tLast = nullptr) const {
        int seen = 0; double lastSeen = -1.0, newest = -1.0;
        for (const auto& s : m_s) { newest = s.t; if (s.valid) { ++seen; lastSeen = s.t; } }
        if (seen < 1 || lastSeen < 0 || newest < lastSeen) return false;
        if (now - lastSeen < kChaseMissSec || newest - lastSeen < 0.5 * kChaseMissSec) return false;
        if (tLast) *tLast = lastSeen;
        return true;
    }
    // Spent: a chase took this loss, or the planet came back.
    void Clear() { m_s.clear(); }

private:
    struct M { double t, ra, dec; };
    std::deque<ChaseSample> m_s;
    std::deque<M> m_m;
    ChaseAxes m_axes;
    ChaseFrame m_frame;
};

// Whether LOCATE should chase a loss rather than search round the GoTo's
// target: a loss on record, fresh enough to predict from.
inline constexpr double kChaseMaxAgeSec = 900.0;   // rig.ini ChaseMaxAgeSec
inline bool ChaseFresh(bool lost, double lossAgeSec, double maxAgeSec = kChaseMaxAgeSec) {
    return lost && lossAgeSec >= 0.0 && lossAgeSec <= maxAgeSec;
}

} // namespace raduk::core
