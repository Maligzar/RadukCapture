#pragma once
// ============================================================
// MountHome.h — Phase 199.0: where home is, and how far the mount has
// turned since it was there
//
// The owner's request (2026-12-11): a HOME button that returns the mount
// to where Quick Align left it, "while avoiding wrapping wires so it will
// need to reverse steps taken. This way the app and the mount are always
// in alignment and if not the user can fix it."
//
// ── What "reverse the steps" means here ─────────────────────
//
// A cable does not care about the path, only about the net rotation:
// 200 degrees clockwise, 90 back and 30 clockwise again leave it wound
// 140 degrees clockwise, and undoing exactly that 140 anticlockwise
// leaves it slack. Replaying every move would be the same end state,
// much slower, and fragile (a hand-control slew, a dropped poll or a
// restart breaks the history). So this keeps one number per axis: the
// UNWRAPPED angle, which keeps counting past 360 instead of folding
// back to 0. Home is a value of that number. Driving the axis until the
// number equals home undoes the net turn the way it came, never the
// short way across north.
//
// ── Which angle ─────────────────────────────────────────────
//
// The best source is the motor controllers' own position counts
// (NexStar passthrough MC_GET_POSITION, IMount::GetAxisPositions). They
// count motor turns and nothing else: an ALIGN, a sync or a GoTo changes
// what the hand control CALLS a position, never the count for it. The
// hand control's alt/az (GetAltAz) is the fallback for backends that
// cannot give counts. That frame moves with every sync, so a home kept
// in it is off by however much the syncs since moved it; Frame() says
// which one is in use and the persisted record refuses to cross frames.
//
// What neither can see: a slipped clutch, or the tube knocked on its
// mount. The counts still say home while the tube points elsewhere.
// Only an eye can catch that, which is why SET HOME exists (the
// owner's "if not the user can fix it").
//
// ── Continuity ──────────────────────────────────────────────
//
// Between two samples the mount is assumed to have turned the short way.
// That holds while samples arrive every couple of seconds: at the
// mount's 4 deg/s maximum a 2 s poll sees 8 degrees, an 8 s poll 32.
// A step over kMaxStepDeg means the samples were not continuous (the
// app was busy, the link dropped), so the count may be a turn out; the
// keeper goes on, but says so, and HOME asks before it trusts it.
//
// Pure: no Windows, no mount, no clock. tests/mount_home.cpp.
// ============================================================

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace raduk::core {

namespace mounthome {

// Signed shortest turn from one bearing to another, (-180, 180].
inline double ShortTurn(double fromDeg, double toDeg) {
    double d = std::fmod(toDeg - fromDeg, 360.0);
    if (d >  180.0) d -= 360.0;
    if (d <= -180.0) d += 360.0;
    return d;
}

// Fold any angle into (-180, 180].
inline double Fold180(double deg) { return ShortTurn(0.0, deg); }

// Is a hand-control alt/az reading where Quick Align leaves it?
//
// Quick Align is told the tube is level and pointing north, so at the
// moment it finishes the hand control's own frame reads alt 0, az 0 at
// that position, whatever the true bearing was. A reading well away from
// that means the mount moved before the app saw the alignment (or the
// alignment came from somewhere else: the app's ALIGN on a star, a
// two-star align), and taking it as home would be wrong.
// UNVERIFIED(item 85): that the hand control reads alt 0 az 0 at the Quick Align start position
inline constexpr double kQuickAlignTolDeg = 3.0;
inline bool AtQuickAlignPosition(double zAltDeg, double zAzDeg) {
    return std::fabs(Fold180(zAltDeg)) <= kQuickAlignTolDeg &&
           std::fabs(Fold180(zAzDeg))  <= kQuickAlignTolDeg;
}

// Could a HOME move in daylight sweep the tube past the Sun?
//
// The azimuth leg can be most of a turn, so any bearing may be crossed;
// the altitudes it crosses are those between where it starts and home
// (each axis moves monotonically). So the Sun is a risk whenever it is up
// and within the keep-out of that band of altitude. Conservative on
// purpose: the alternative is predicting the bearing of the sweep in a
// frame (motor counts) that has no bearing.
inline bool SunRisk(bool sunUp, double sunAltDeg,
                    double fromAltDeg, double homeAltDeg, double keepOutDeg) {
    if (!sunUp) return false;
    const double lo = (fromAltDeg < homeAltDeg ? fromAltDeg : homeAltDeg) - keepOutDeg;
    const double hi = (fromAltDeg > homeAltDeg ? fromAltDeg : homeAltDeg) + keepOutDeg;
    return sunAltDeg >= lo && sunAltDeg <= hi;
}

// Phase 199.2: home worked out from the hand control's reading, for a
// mount aligned before the app started and already moved off the Quick
// Align position. After Quick Align the hand control's alt/az are
// measured from that position (north and level), so home is where it
// reads alt 0 az 0: from here, -hcAz the short way and -hcAlt, in the
// hand control's degrees. ratioAz / ratioAlt are the hand control's
// change per degree of count on each axis (phase 201 measures them;
// exactly 1 in the hand control's own frame), which turns that into
// counts. False when a ratio is not usable.
//
// Two things it cannot know, which is why such a home is always doubted:
// a sync on the hand control since Quick Align (it moves the hand
// control's reading, not the mount), and any whole turns the mount made
// before the app started (the counts wrap every turn).
inline bool InferHome(double unwrappedAz, double lastAlt, double hcAlt, double hcAz,
                      double ratioAz, double ratioAlt, double& homeAz, double& homeAlt) {
    if (!std::isfinite(ratioAz) || !std::isfinite(ratioAlt) ||
        std::fabs(ratioAz) < 0.5 || std::fabs(ratioAlt) < 0.5 ||
        !std::isfinite(hcAlt) || !std::isfinite(hcAz)) return false;
    homeAz = unwrappedAz + ShortTurn(hcAz, 0.0) / ratioAz;
    homeAlt = lastAlt + (0.0 - Fold180(hcAlt)) / ratioAlt;
    return true;
}

} // namespace mounthome

class HomeKeeper {
public:
    enum class Source { None, QuickAlign, SetByHand, Restored, Inferred };

    // A step bigger than this between samples is not continuous motion.
    static constexpr double kMaxStepDeg = 120.0;
    // On restore, the mount moved less than this while the app was closed:
    // tracking drift, which cannot hide a turn. More and the count is kept
    // but doubted.
    static constexpr double kRestoreTrustDeg = 10.0;
    // On restore, more than this and the record is from another setup
    // (the mount was power-cycled, re-aligned, or carried): dropped.
    static constexpr double kRestoreDropDeg = 45.0;

    // "encoder" for motor counts, "altaz" for the hand control's frame.
    void SetFrame(const std::string& f) {
        if (f != m_frame) { m_frame = f; m_have = false; m_homeSet = false; m_restored = false; }
    }
    const std::string& Frame() const { return m_frame; }

    // Feed every reading. Azimuth is any value (folded here); altitude in
    // degrees. Returns false for a reading that cannot be used.
    bool Sample(double rawAzDeg, double rawAltDeg) {
        if (!std::isfinite(rawAzDeg) || !std::isfinite(rawAltDeg)) return false;
        rawAzDeg = std::fmod(rawAzDeg, 360.0);
        if (rawAzDeg < 0) rawAzDeg += 360.0;
        rawAltDeg = mounthome::Fold180(rawAltDeg);
        if (!m_have) {
            m_have = true;
            m_unwrapped = rawAzDeg;
            m_lastAz = rawAzDeg; m_lastAlt = rawAltDeg;
            return true;
        }
        const double d = mounthome::ShortTurn(m_lastAz, rawAzDeg);
        if (m_restored) {
            // The first reading after the app was closed: how far it moved
            // in the gap decides whether the record still means anything.
            m_restored = false;
            const double a = std::fabs(d);
            if (a > kRestoreDropDeg) {
                char b[200];
                std::snprintf(b, sizeof b,
                    "the mount is %.0f degrees from where the app last saw it, so the "
                    "saved home is from another setup", a);
                ClearHome(b);
            } else if (a > kRestoreTrustDeg) {
                char b[200];
                std::snprintf(b, sizeof b,
                    "the mount turned %.0f degrees while the app was closed", a);
                m_doubt = b;
            }
        } else if (std::fabs(d) > kMaxStepDeg) {
            char b[200];
            std::snprintf(b, sizeof b,
                "the azimuth jumped %.0f degrees between two readings", std::fabs(d));
            m_doubt = b;
            m_jumps++;
        }
        m_unwrapped += d;
        m_lastAz = rawAzDeg;
        m_lastAlt = rawAltDeg;
        return true;
    }

    bool HasSample() const { return m_have; }
    double UnwrappedAz() const { return m_unwrapped; }
    double LastAlt() const { return m_lastAlt; }

    // Home is where the mount is now. The unwrapped count is NOT reset:
    // home is a winding state as well as a direction, and SET HOME after
    // a full turn the long way round records that turn too.
    // zOk/zAlt/zAz: the hand control's own reading here, kept to compare
    // with on arrival.
    bool SetHome(Source s, bool zOk = false, double zAltDeg = 0, double zAzDeg = 0) {
        if (!m_have || s == Source::None || s == Source::Restored) return false;
        m_homeSet = true;
        m_source = s;
        m_homeAz = m_unwrapped;
        m_homeAlt = m_lastAlt;
        m_zOk = zOk; m_zAlt = zAltDeg; m_zAz = zAzDeg;
        m_doubt.clear();
        m_dropped.clear();
        return true;
    }

    // Phase 199.2: home at a given place in the count (InferHome), with
    // why it is doubted. HOME asks before it moves while a doubt stands.
    bool SetHomeAt(Source s, double homeUnwrappedAz, double homeAltDeg, bool zOk, double zAltDeg,
                   double zAzDeg, const std::string& doubt) {
        if (!m_have || s == Source::None || s == Source::Restored ||
            !std::isfinite(homeUnwrappedAz) || !std::isfinite(homeAltDeg)) return false;
        m_homeSet = true;
        m_source = s;
        m_homeAz = homeUnwrappedAz;
        m_homeAlt = homeAltDeg;
        m_zOk = zOk; m_zAlt = zAltDeg; m_zAz = zAzDeg;
        m_doubt = doubt;
        m_dropped.clear();
        return true;
    }

    void ClearHome(const std::string& why) {
        if (m_homeSet) m_dropped = why;
        m_homeSet = false;
        m_source = Source::None;
        m_doubt.clear();
    }

    // The person has looked and says the count is right (HOME pressed
    // through the question, and arrived).
    void ConfirmCount() { m_doubt.clear(); }

    bool HasHome() const { return m_homeSet; }
    Source GetSource() const { return m_source; }
    bool Doubtful() const { return m_homeSet && !m_doubt.empty(); }
    const std::string& Doubt() const { return m_doubt; }
    const std::string& Dropped() const { return m_dropped; }
    int Jumps() const { return m_jumps; }

    // Signed degrees the axis must turn to get home: the net azimuth turn
    // since home, negated. Unwrapped, so it can exceed 360.
    double AzToHomeDeg() const { return m_homeAz - m_unwrapped; }
    double AltToHomeDeg() const { return mounthome::ShortTurn(m_lastAlt, m_homeAlt); }
    double HomeAlt() const { return m_homeAlt; }

    bool HomeZ(double& alt, double& az) const { alt = m_zAlt; az = m_zAz; return m_homeSet && m_zOk; }

    static const char* SourceName(Source s) {
        switch (s) {
        case Source::None:       return "none";
        case Source::QuickAlign: return "quick-align";
        case Source::SetByHand:  return "set-by-hand";
        case Source::Restored:   return "restored";
        case Source::Inferred:   return "inferred";
        }
        return "none";
    }

    // ── Persistence, so a restart keeps home and the count ──────
    //
    // key=value lines; the caller decides where they live.
    std::string Save() const {
        if (!m_have) return {};
        char b[512];
        std::snprintf(b, sizeof b,
            "v=1\nframe=%s\nunwrapped=%.4f\nlastAz=%.4f\nlastAlt=%.4f\n"
            "home=%d\nsource=%s\nhomeAz=%.4f\nhomeAlt=%.4f\n"
            "zOk=%d\nzAlt=%.4f\nzAz=%.4f\ndoubt=%s\n",
            m_frame.c_str(), m_unwrapped, m_lastAz, m_lastAlt,
            m_homeSet ? 1 : 0, SourceName(m_source), m_homeAz, m_homeAlt,
            m_zOk ? 1 : 0, m_zAlt, m_zAz, OneLine(m_doubt).c_str());
        return b;
    }

    // Load a record. The next Sample() judges the gap. False (and why)
    // when the record is unusable; the keeper is then left as it was.
    bool Restore(const std::string& text, std::string& why) {
        auto get = [&](const char* key, std::string& out) {
            const std::string k = std::string(key) + "=";
            size_t p = 0;
            while (p < text.size()) {
                size_t e = text.find('\n', p);
                if (e == std::string::npos) e = text.size();
                if (text.compare(p, k.size(), k) == 0) { out = text.substr(p + k.size(), e - p - k.size()); return true; }
                p = e + 1;
            }
            return false;
        };
        auto num = [&](const char* key, double& out) {
            std::string s;
            if (!get(key, s) || s.empty()) return false;
            char* end = nullptr;
            out = std::strtod(s.c_str(), &end);
            return end && *end == '\0' && std::isfinite(out);
        };
        std::string v, frame, src, doubt, homeS, zOkS;
        if (!get("v", v) || v != "1") { why = "no saved home, or an unknown format"; return false; }
        if (!get("frame", frame) || frame != m_frame) {
            why = "the saved home was counted in another frame (" + frame + ", now " + m_frame + ")";
            return false;
        }
        double unw = 0, lastAz = 0, lastAlt = 0, hAz = 0, hAlt = 0, zAlt = 0, zAz = 0;
        if (!num("unwrapped", unw) || !num("lastAz", lastAz) || !num("lastAlt", lastAlt)) {
            why = "the saved count is unreadable"; return false;
        }
        get("home", homeS);
        if (homeS != "1") { why = "no home was set when the app last ran"; return false; }
        if (!num("homeAz", hAz) || !num("homeAlt", hAlt)) { why = "the saved home is unreadable"; return false; }
        get("zOk", zOkS);
        num("zAlt", zAlt); num("zAz", zAz);
        get("doubt", doubt);
        m_have = true;
        m_unwrapped = unw;
        m_lastAz = lastAz; m_lastAlt = lastAlt;
        m_homeSet = true;
        m_source = Source::Restored;
        m_homeAz = hAz; m_homeAlt = hAlt;
        m_zOk = zOkS == "1"; m_zAlt = zAlt; m_zAz = zAz;
        m_doubt = doubt;
        m_dropped.clear();
        m_restored = true;
        return true;
    }

private:
    static std::string OneLine(const std::string& s) {
        std::string o = s;
        for (char& c : o) if (c == '\n' || c == '\r') c = ' ';
        return o;
    }

    std::string m_frame = "encoder";
    bool   m_have = false;
    double m_unwrapped = 0, m_lastAz = 0, m_lastAlt = 0;
    bool   m_homeSet = false;
    Source m_source = Source::None;
    double m_homeAz = 0, m_homeAlt = 0;
    bool   m_zOk = false;
    double m_zAlt = 0, m_zAz = 0;
    std::string m_doubt, m_dropped;
    bool   m_restored = false;
    int    m_jumps = 0;
};

// ── Phase 199.1: every step after alignment, as a record ─────
//
// The owner, 2026-12-12: "We should log each step after alignment so we
// know exactly where to return." The count above already says where home
// is; this cuts the same readings into moves (a start, an end, how far,
// and what caused it) so each one can be written down as it happens and
// the way back is on record, not only in memory and mount_home.txt.
//
// Moves are found from the readings, not from the commands, so a slew the
// hand control made by itself is logged too. A move starts when the
// position is more than kStartDeg from where it last rested, and ends when
// it has been slower than kStillDegPerS over at least kWindowS. Sidereal
// tracking (0.004 deg/s) is slower than that, so it is never a move; its
// creep is logged as a "tracking" step every kCreepDeg instead.
class MoveLog {
public:
    static constexpr double kStartDeg = 0.05;
    static constexpr double kStillDegPerS = 0.01;   // 36"/s; HOME's slowest is 60"/s
    static constexpr double kWindowS = 1.5;
    static constexpr double kCreepDeg = 0.5;

    struct Move {
        std::string kind;     // "move" or "tracking"
        std::string cause;    // what the app last commanded, or "" (the hand control, or not known)
        double startS = 0, endS = 0;          // the caller's clock, seconds
        double fromAz = 0, toAz = 0;          // unwrapped
        double fromAlt = 0, toAlt = 0;
    };

    // What the app is about to do: "jog", "goto", "home", ... It names
    // the move that starts next (or the one under way) and is cleared
    // when that move ends.
    void SetCause(const std::string& c) { m_cause = c; }
    const std::string& Cause() const { return m_cause; }

    // The count's frame changed, or home was dropped: start afresh, so no
    // move spans two frames.
    void Reset() { m_have = false; m_moving = false; }

    bool Moving() const { return m_moving; }

    // One reading of the count. True when a move or a tracking step has
    // just ended, in out.
    bool Feed(double tS, double unwrappedAz, double alt, Move& out) {
        if (!std::isfinite(tS) || !std::isfinite(unwrappedAz) || !std::isfinite(alt)) return false;
        if (!m_have) {
            m_have = true;
            m_restAz = m_refAz = unwrappedAz; m_restAlt = m_refAlt = alt;
            m_restS = m_refS = tS;
            return false;
        }
        if (!m_moving) {
            if (Dist(unwrappedAz, alt, m_restAz, m_restAlt) > kStartDeg && !Slow(tS, unwrappedAz, alt)) {
                m_moving = true;
                m_startS = m_lastS;
                m_refS = tS; m_refAz = unwrappedAz; m_refAlt = alt;
            } else if (Dist(unwrappedAz, alt, m_restAz, m_restAlt) >= kCreepDeg) {
                out = Make("tracking", "", m_restS, tS, unwrappedAz, alt);
                Rest(tS, unwrappedAz, alt);
                return true;
            }
            Step(tS, unwrappedAz, alt);
            return false;
        }
        // Moving: judged over a window, so a 5 Hz drive at its slowest
        // rate is not taken for a stop.
        if (tS - m_refS < kWindowS) { m_lastS = tS; return false; }
        const bool still = Dist(unwrappedAz, alt, m_refAz, m_refAlt) / (tS - m_refS) < kStillDegPerS;
        m_refS = tS; m_refAz = unwrappedAz; m_refAlt = alt;
        m_lastS = tS;
        if (!still) return false;
        m_moving = false;
        out = Make("move", m_cause, m_startS, tS, unwrappedAz, alt);
        m_cause.clear();
        Rest(tS, unwrappedAz, alt);
        return true;
    }

private:
    static double Dist(double az1, double alt1, double az2, double alt2) {
        const double a = az1 - az2, l = alt1 - alt2;
        return std::sqrt(a * a + l * l);
    }
    // Between two readings close in time, a change this slow is tracking.
    bool Slow(double tS, double az, double alt) const {
        const double dt = tS - m_prevS;
        return dt > 0 && Dist(az, alt, m_prevAz, m_prevAlt) / dt < kStillDegPerS;
    }
    void Step(double tS, double az, double alt) {
        m_prevS = tS; m_prevAz = az; m_prevAlt = alt; m_lastS = tS;
    }
    void Rest(double tS, double az, double alt) {
        m_restS = m_refS = tS; m_restAz = m_refAz = az; m_restAlt = m_refAlt = alt;
        Step(tS, az, alt);
    }
    Move Make(const char* kind, const std::string& cause, double s0, double s1, double az, double alt) const {
        Move m;
        m.kind = kind; m.cause = cause; m.startS = s0; m.endS = s1;
        m.fromAz = m_restAz; m.fromAlt = m_restAlt; m.toAz = az; m.toAlt = alt;
        return m;
    }

    bool m_have = false, m_moving = false;
    std::string m_cause;
    double m_restS = 0, m_restAz = 0, m_restAlt = 0;   // where it last rested
    double m_refS = 0, m_refAz = 0, m_refAlt = 0;      // the window's start while moving
    double m_prevS = 0, m_prevAz = 0, m_prevAlt = 0;   // the reading before, while resting
    double m_lastS = 0, m_startS = 0;
};

} // namespace raduk::core
