#pragma once
// Phase 176.2: an alt-az pointing model, fitted in the mount's own frame.
//
// Why: a NexStar on Quick Align plus a sync is right at the synced point and
// nowhere else. Its real errors are physical and live in alt/az: the base
// not level, the tube not square to the altitude axis, the axes not square,
// the zero points off. Two hours later the target sits at a different alt/az
// where those errors are different, and the GoTo misses by degrees. The old
// map (sky/PointingModel.h) was keyed by RA/Dec, which is the wrong frame:
// a correction recorded at an RA/Dec is applied two hours later where that
// RA/Dec no longer is.
//
// The terms are the standard alt-az set used by telescope-pointing software
// (TPoint and its descendants), so a handful of well-spread points
// determine them and they extrapolate sensibly:
//
//   IA    azimuth zero point
//   IE    altitude zero point
//   CA    collimation (tube not square to the altitude axis)
//   NPAE  altitude axis not square to the azimuth axis
//   AN    azimuth axis tilted north-south
//   AW    azimuth axis tilted east-west
//
// Correction, true minus mount, all in degrees (h = altitude, A = azimuth):
//   dh            = IE + AN cos A + AW sin A
//   dA cos h      = IA cos h + CA + NPAE sin h + (AN sin A - AW cos A) sin h
//
// Sign conventions differ between packages; these are internally consistent,
// which is all a fit-and-apply model needs.
//
// It never extrapolates terms it cannot determine: under 3 points only the
// two zero points; if the six-term solution is ill-conditioned (points
// bunched together), it falls back to four terms (zero points and tilt),
// then two.
//
// 2026-12-06 (the owner's night): "ill-conditioned" was a pivot test, and
// points a few degrees apart passed it. Five ALIGNs on Saturn, all in one
// patch of sky, fitted tilt terms of up to 13 degrees, and the model then
// sent a GoTo to Uranus 1.4 degrees wide of it, out of a 0.2-degree field.
// So the terms are now chosen by how far the points are SPREAD, which is
// what decides whether a term can be told apart from the zero points:
//   - the tilt terms (AN, AW) vary with azimuth: four terms need the points
//     to cover kAzSpreadDeg of azimuth;
//   - CA and NPAE are told from IA by altitude: six terms also need
//     kAltSpreadDeg of altitude;
// and a fit whose tilt or collimation terms come out larger than
// kMaxShapeTermDeg is not physical, so it falls back a level. The zero
// points are not capped: a Quick Align off true north can be degrees out.
//
// 2026-12-19 (the owner): every ALIGN should stamp a point, so that ALIGN on
// Saturn, then on Uranus, builds up the pointing with no bright star in
// view. That is this model, but its points were trusted on load whenever
// the mount said it was aligned, and the owner Quick Aligns on the hand
// control BEFORE the app starts (phase 199.2): a power cycle and a fresh
// Quick Align then looked like the same alignment, and the last night's
// points would have bent tonight's GoTos. So points loaded from the file
// are now on probation:
//   - newer than kFreshHours (an app restart in the same night): applied
//     at once, as before;
//   - older (another night): fitted and shown, but not applied to GoTos
//     or the map's crosshair until a point taken in this launch agrees;
//   - either way, the first point of this launch is checked against what
//     the loaded points predict there. Within kFrameTolDeg, the old points
//     stand and are applied; further off, they belong to another frame:
//     the caller archives them and the model starts again from the new
//     point. The check is on the outcome (would the old points have
//     pointed here?), so it needs no guess at what the hand control did.
//
// Pure: no I/O, no Windows. tests/altaz_pointing_model.cpp.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace raduk::core {

struct AltAzPoint {
    double mAlt = 0, mAz = 0;   // where the mount said it pointed
    double tAlt = 0, tAz = 0;   // where it really pointed (target centred)
    double t    = 0;            // seconds since 1970, for age
    std::string src;            // "align", "lock", "solve"
};

class AltAzPointingModel {
public:
    enum Term { IA = 0, IE, CA, NPAE, AN, AW, NTERMS };
    static const char* TermName(int i) {
        static const char* n[] = {"IA", "IE", "CA", "NPAE", "AN", "AW"};
        return (i >= 0 && i < NTERMS) ? n[i] : "?";
    }

    void Clear() { m_pts.clear(); m_p.fill(0); m_nTerms = 0; m_rms = 0; m_confirmed = true; m_checkPending = false; }
    void Add(const AltAzPoint& p) { m_pts.push_back(p); }
    // Phase 176.6: a new point within minSepDeg of one already held (on
    // the sky, true positions) replaces it instead of joining it. Repeated
    // locks on one target would otherwise stack near-duplicates there: they
    // crowd the map and outweigh the rest of the sky in the fit. Returns
    // true when a point was replaced.
    bool AddMerging(const AltAzPoint& p, double minSepDeg = 1.0) {
        for (size_t i = 0; i < m_pts.size(); ++i) {
            if (SepDeg(p.tAlt, p.tAz, m_pts[i].tAlt, m_pts[i].tAz) < minSepDeg) {
                m_pts.erase(m_pts.begin() + i);
                m_pts.push_back(p);   // newest last, so Trim keeps it
                return true;
            }
        }
        m_pts.push_back(p);
        return false;
    }
    static double SepDeg(double alt1, double az1, double alt2, double az2) {
        const double c = std::sin(alt1 * D2R) * std::sin(alt2 * D2R)
                       + std::cos(alt1 * D2R) * std::cos(alt2 * D2R) * std::cos((az1 - az2) * D2R);
        return std::acos(c > 1 ? 1 : (c < -1 ? -1 : c)) / D2R;
    }
    // Keep the newest maxPoints.
    void Trim(size_t maxPoints) {
        if (m_pts.size() > maxPoints) m_pts.erase(m_pts.begin(), m_pts.begin() + (m_pts.size() - maxPoints));
    }
    const std::vector<AltAzPoint>& Points() const { return m_pts; }
    int    TermsUsed() const { return m_nTerms; }
    double Param(int i) const { return m_p[i]; }
    double RmsArcmin() const { return m_rms * 60.0; }
    // Applied to GoTos and the crosshair: fitted, not on probation, and
    // fitting its own points. Phase 218.0: on 2026-12-20 the model held 10
    // points at an rms of 158.6' (2.6 deg): points measured either side of
    // clutch slips (fast jogs) disagree, and a fit through them corrects
    // nothing. Two GoTos it aimed missed Jupiter by 1.7 deg. Over
    // kMaxRmsArcmin it is held back and GoTos go where the hand control
    // says; the next ALIGN starts the model again from that one point
    // (main.cpp), so its points are in one frame again.
    // UNVERIFIED(item 169): GoTos with the model held back, then restarted by an ALIGN, land in the frame
    static constexpr double kMaxRmsArcmin = 10.0;
    void   SetMaxRmsArcmin(double a) { m_maxRmsArcmin = a > 0.0 ? a : kMaxRmsArcmin; }
    double MaxRmsArcmin() const { return m_maxRmsArcmin; }
    bool   HeldByRms() const { return m_nTerms > 0 && m_confirmed && RmsArcmin() > m_maxRmsArcmin; }
    bool   Active() const { return m_nTerms > 0 && m_confirmed && RmsArcmin() <= m_maxRmsArcmin; }
    bool   Fitted() const { return m_nTerms > 0; }

    // ── Probation for points loaded from the file (2026-12-19) ──
    // UNVERIFIED(item 138): how far a fresh Quick Align lands from the last night's (if under this, old points are kept)
    static constexpr double kFrameTolDeg = 0.5;   // the first new point may miss by this much
    static constexpr double kFreshHours  = 6.0;   // newer: the same night

    // Call once after FromCsv + Fit. nowSec: seconds since 1970.
    void MarkLoaded(double nowSec) {
        m_checkPending = !m_pts.empty();
        m_confirmed = m_pts.empty() || (nowSec - NewestT()) < kFreshHours * 3600.0;
    }
    bool Confirmed() const    { return m_confirmed; }
    bool CheckPending() const { return m_checkPending; }

    enum class Frame { NoCheck, Agrees, Disagrees };
    // Before Add: whether a new point fits the loaded points. missDeg is
    // how far (on the sky) the loaded model's prediction lands from where
    // the tube really pointed; with no fitted terms the raw offsets are
    // compared (true minus mount, here against the loaded points' mean).
    Frame CheckFrame(const AltAzPoint& p, double& missDeg) const {
        missDeg = 0;
        if (!m_checkPending || m_pts.empty()) return Frame::NoCheck;
        double dh = 0, dA = 0;
        if (m_nTerms > 0) Correction(p.mAlt, p.mAz, dh, dA);
        const double ph = p.mAlt + dh, pA = Wrap360(p.mAz + dA);
        missDeg = SepDeg(ph, pA, p.tAlt, p.tAz);
        return missDeg <= kFrameTolDeg ? Frame::Agrees : Frame::Disagrees;
    }
    // 2026-12-23 (the owner, 2026-12-21: AltAzModel=1 "would not pick up",
    // so he set it back to 0): every point was refused as over 10 deg from
    // where the hand control said it pointed (20.0, 12.9 and 12.7 deg), a
    // hand control never synced that night. That is a zero-point offset,
    // which this model takes (IA, IE, uncapped). So a point is judged
    // against the model's own prediction once confirmed terms are fitted
    // (more than kWrongTargetDeg off it: the wrong target); before that,
    // the first point of an alignment may be up to kFirstPointMaxDeg from
    // the hand control's position, and the next point is judged against it.
    static constexpr double kWrongTargetDeg   = 10.0;
    static constexpr double kFirstPointMaxDeg = 40.0;
    struct Plausible { bool ok = false; double deg = 0; bool againstModel = false; double limitDeg = 0; };
    Plausible CheckPlausible(const AltAzPoint& p) const {
        Plausible r;
        if (m_nTerms > 0 && m_confirmed && !m_pts.empty()) {
            double dh = 0, dA = 0;
            Correction(p.mAlt, p.mAz, dh, dA);
            r.deg = SepDeg(p.mAlt + dh, Wrap360(p.mAz + dA), p.tAlt, p.tAz);
            r.againstModel = true;
            r.limitDeg = kWrongTargetDeg;
        } else {
            r.deg = SepDeg(p.mAlt, p.mAz, p.tAlt, p.tAz);
            r.limitDeg = kFirstPointMaxDeg;
        }
        r.ok = std::isfinite(r.deg) && r.deg <= r.limitDeg;
        return r;
    }

    // The first new point agreed: the loaded points stand and apply.
    void Confirm() { m_confirmed = true; m_checkPending = false; }
    double NewestAgeHours(double nowSec) const {
        return m_pts.empty() ? 0 : (nowSec - NewestT()) / 3600.0;
    }

    static constexpr double kAzSpreadDeg     = 60.0;   // four terms and up
    static constexpr double kAltSpreadDeg    = 20.0;   // six terms
    static constexpr double kMaxShapeTermDeg = 3.0;    // CA, NPAE, AN, AW

    // Fit as many terms as the points support. Returns the number used.
    int Fit() {
        m_p.fill(0); m_nTerms = 0; m_rms = 0; m_limit.clear();
        const int n = (int)m_pts.size();
        if (n == 0) return 0;
        static const int set6[] = {IA, IE, CA, NPAE, AN, AW};
        static const int set4[] = {IA, IE, AN, AW};
        static const int set2[] = {IA, IE};
        const double azS = AzSpreadDeg(), altS = AltSpreadDeg();
        char b[160];
        if (n >= 3 && azS >= kAzSpreadDeg && altS >= kAltSpreadDeg) {
            if (Solve(set6, 6) && ShapePlausible()) { m_nTerms = 6; }
            else m_limit = "six terms not separable or not physical";
        } else if (n >= 3 && azS >= kAzSpreadDeg) {
            std::snprintf(b, sizeof b, "collimation terms need %.0f deg of altitude, points span %.0f",
                          kAltSpreadDeg, altS);
            m_limit = b;
        }
        if (!m_nTerms && n >= 2 && azS >= kAzSpreadDeg) {
            if (Solve(set4, 4) && ShapePlausible()) m_nTerms = 4;
            else if (m_limit.empty()) m_limit = "tilt terms not separable or not physical";
        } else if (!m_nTerms && n >= 2) {
            std::snprintf(b, sizeof b, "tilt terms need %.0f deg of azimuth, points span %.0f",
                          kAzSpreadDeg, azS);
            m_limit = b;
        }
        if (!m_nTerms && Solve(set2, 2)) m_nTerms = 2;
        if (m_nTerms) m_rms = ComputeRms();
        return m_nTerms;
    }

    // Why the last Fit used fewer terms than the point count allows; empty
    // when it did not hold back.
    const std::string& Limit() const { return m_limit; }

    // How much of the sky the points cover: azimuth as the smallest arc
    // holding every point (so 350 and 10 are 20 apart), altitude as its range.
    double AzSpreadDeg() const {
        if (m_pts.size() < 2) return 0;
        std::vector<double> a;
        for (const auto& p : m_pts) if (std::isfinite(p.tAz)) a.push_back(Wrap360(p.tAz));
        if (a.size() < 2) return 0;
        std::sort(a.begin(), a.end());
        double gap = 360.0 - (a.back() - a.front());   // across north
        for (size_t i = 1; i < a.size(); ++i) gap = std::fmax(gap, a[i] - a[i - 1]);
        return 360.0 - gap;
    }
    double AltSpreadDeg() const {
        bool any = false; double lo = 0, hi = 0;
        for (const auto& p : m_pts) {
            if (!std::isfinite(p.tAlt)) continue;
            if (!any) { lo = hi = p.tAlt; any = true; }
            lo = std::fmin(lo, p.tAlt); hi = std::fmax(hi, p.tAlt);
        }
        return any ? hi - lo : 0;
    }

    // Correction (true minus mount) at a mount position, degrees.
    void Correction(double mAlt, double mAz, double& dAlt, double& dAz) const {
        double r[2][NTERMS];
        Rows(mAlt, mAz, r);
        double dh = 0, dAc = 0;
        for (int i = 0; i < NTERMS; ++i) { dh += r[0][i] * m_p[i]; dAc += r[1][i] * m_p[i]; }
        dAlt = dh;
        const double c = std::cos(mAlt * D2R);
        dAz = dAc / (c > 0.05 ? c : 0.05);
    }

    // 2026-12-19 (the owner's yes): PLANET LOCK's base rates come from the
    // sky model at the mount's alt/az (SkyRates.h AxisRatesAt). With the
    // model on, ALIGN no longer syncs the hand control, so its alt/az keeps
    // Quick Align's error, and near the zenith the azimuth rate moves about
    // 1.3 "/s per degree of altitude (at 66 deg). This turns the mount's
    // claim into where the tube really points. Only while the model is
    // applied (Active), and never by more than maxDeg on the sky: a larger
    // correction means the model is wrong, as MountForTrue's caller judges.
    // Returns true when it changed alt/az.
    bool CorrectedPosition(double& alt, double& az, double maxDeg = 5.0) const {
        if (!Active() || !std::isfinite(alt) || !std::isfinite(az)) return false;
        double dh = 0, dA = 0;
        Correction(alt, az, dh, dA);
        const double sky = std::hypot(dh, dA * std::cos((alt + dh) * D2R));
        if (!(sky <= maxDeg)) return false;
        alt += dh;
        az = Wrap360(az + dA);
        return true;
    }

    // Where the mount must be told to go so that it really points at
    // (tAlt, tAz). The correction is evaluated at the mount position, so
    // this iterates; three passes converge to far under an arcsecond for
    // corrections of a few degrees.
    void MountForTrue(double tAlt, double tAz, double& mAlt, double& mAz) const {
        mAlt = tAlt; mAz = tAz;
        for (int k = 0; k < 8; ++k) {
            double dh, dA;
            Correction(mAlt, mAz, dh, dA);
            mAlt = tAlt - dh;
            mAz  = Wrap360(tAz - dA);
        }
    }

    // Residual of point i after the fit, on-sky arcminutes.
    double ResidualArcmin(size_t i) const {
        const auto& p = m_pts[i];
        double dh, dA; Correction(p.mAlt, p.mAz, dh, dA);
        const double eh = (p.tAlt - p.mAlt) - dh;
        const double eA = (Wrap180(p.tAz - p.mAz) - dA) * std::cos(p.tAlt * D2R);
        return std::sqrt(eh * eh + eA * eA) * 60.0;
    }

    // Phase 176.4: how far (degrees on the sky) a position is from the
    // nearest point the model was fitted from; -1 with no points. A target
    // far from every point is where the model is extrapolating.
    double NearestPointDeg(double alt, double az) const {
        double best = -1;
        for (const auto& p : m_pts) {
            const double d = SepDeg(alt, az, p.tAlt, p.tAz);
            if (best < 0 || d < best) best = d;
        }
        return best;
    }
    double NewestT() const { double t = 0; for (const auto& p : m_pts) t = std::fmax(t, p.t); return t; }

    std::string Summary() const {
        std::ostringstream o;
        char b[64];
        o << "[POINT] model: " << m_pts.size() << " point(s), " << m_nTerms << " terms";
        for (int i = 0; i < NTERMS; ++i)
            if (m_p[i] != 0) { std::snprintf(b, sizeof b, " %s=%+.1f'", TermName(i), m_p[i] * 60.0); o << b; }
        std::snprintf(b, sizeof b, ", rms %.1f'", RmsArcmin());
        o << b;
        if (!m_limit.empty()) o << " (held back: " << m_limit << ")";
        if (!m_confirmed) o << " [loaded from an earlier night: not applied until a new point agrees]";
        return o.str();
    }

    // Persistence: one CSV line per point. Holds alt/az only (no site).
    static std::string CsvHeader() { return "t,src,mount_alt,mount_az,true_alt,true_az\n"; }
    std::string ToCsv() const {
        std::string s = CsvHeader();
        char b[160];
        for (const auto& p : m_pts) {
            std::snprintf(b, sizeof b, "%.0f,%s,%.5f,%.5f,%.5f,%.5f\n",
                          p.t, p.src.empty() ? "-" : p.src.c_str(), p.mAlt, p.mAz, p.tAlt, p.tAz);
            s += b;
        }
        return s;
    }
    // Replaces the points with those in the text; bad lines are skipped.
    int FromCsv(const std::string& text) {
        m_pts.clear();
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == 't') continue;
            AltAzPoint p; char src[32] = {};
            if (std::sscanf(line.c_str(), "%lf,%31[^,],%lf,%lf,%lf,%lf",
                            &p.t, src, &p.mAlt, &p.mAz, &p.tAlt, &p.tAz) == 6) {
                p.src = src; m_pts.push_back(p);
            }
        }
        return (int)m_pts.size();
    }

    static double Wrap360(double d) { d = std::fmod(d, 360.0); return d < 0 ? d + 360.0 : d; }
    static double Wrap180(double d) { d = Wrap360(d); return d > 180.0 ? d - 360.0 : d; }

private:
    static constexpr double D2R = 3.14159265358979323846 / 180.0;

    // Design rows: r[0] for dh, r[1] for dA*cos(h).
    static void Rows(double alt, double az, double r[2][NTERMS]) {
        const double sh = std::sin(alt * D2R), ch = std::cos(alt * D2R);
        const double sA = std::sin(az * D2R),  cA = std::cos(az * D2R);
        r[0][IA] = 0;  r[0][IE] = 1; r[0][CA] = 0; r[0][NPAE] = 0; r[0][AN] = cA;      r[0][AW] = sA;
        r[1][IA] = ch; r[1][IE] = 0; r[1][CA] = 1; r[1][NPAE] = sh; r[1][AN] = sA * sh; r[1][AW] = -cA * sh;
    }

    // Least squares over the chosen terms; false if ill-conditioned.
    bool Solve(const int* terms, int k) {
        double A[6][7] = {};
        for (const auto& p : m_pts) {
            double r[2][NTERMS];
            Rows(p.mAlt, p.mAz, r);
            const double y[2] = {p.tAlt - p.mAlt, Wrap180(p.tAz - p.mAz) * std::cos(p.mAlt * D2R)};
            for (int e = 0; e < 2; ++e)
                for (int i = 0; i < k; ++i) {
                    for (int j = 0; j < k; ++j) A[i][j] += r[e][terms[i]] * r[e][terms[j]];
                    A[i][k] += r[e][terms[i]] * y[e];
                }
        }
        // Gaussian elimination with partial pivoting; a pivot far below the
        // matrix's scale means the points cannot separate these terms.
        double scale = 0;
        for (int i = 0; i < k; ++i) scale = std::fmax(scale, std::fabs(A[i][i]));
        if (scale <= 0) return false;
        for (int c = 0; c < k; ++c) {
            int piv = c;
            for (int r = c + 1; r < k; ++r) if (std::fabs(A[r][c]) > std::fabs(A[piv][c])) piv = r;
            if (std::fabs(A[piv][c]) < 1e-6 * scale) return false;
            for (int j = 0; j <= k; ++j) std::swap(A[c][j], A[piv][j]);
            for (int r = 0; r < k; ++r) {
                if (r == c) continue;
                const double f = A[r][c] / A[c][c];
                for (int j = c; j <= k; ++j) A[r][j] -= f * A[c][j];
            }
        }
        m_p.fill(0);
        for (int i = 0; i < k; ++i) m_p[terms[i]] = A[i][k] / A[i][i];
        return true;
    }

    bool ShapePlausible() const {
        for (int t : {CA, NPAE, AN, AW})
            if (std::fabs(m_p[t]) > kMaxShapeTermDeg) return false;
        return true;
    }

    double ComputeRms() const {
        double s = 0;
        for (size_t i = 0; i < m_pts.size(); ++i) { const double r = ResidualArcmin(i) / 60.0; s += r * r; }
        return m_pts.empty() ? 0 : std::sqrt(s / m_pts.size());
    }

    std::vector<AltAzPoint>   m_pts;
    std::array<double, NTERMS> m_p{};
    int    m_nTerms = 0;
    double m_rms = 0;   // degrees
    double m_maxRmsArcmin = kMaxRmsArcmin;   // phase 218.0
    std::string m_limit;
    bool m_confirmed = true;      // points taken in this launch are
    bool m_checkPending = false;  // the first new point tests the loaded ones
};

// ── 2026-12-23: the lock's rates at the GoTo target's true position ──
//
// 2026-12-21 18:37 and 18:46: PLANET LOCK worked out its base rates where
// the hand control said the tube pointed, 13-20 deg from the truth (never
// synced), and drove altitude at 6.82"/s where 2.61 was right. The
// model's correction did not help: it had no points, and over 5 deg it is
// not applied at all. The GoTo's arrival knows both where the target truly
// is and where the hand control says it is; while the hand control keeps
// that same offset from the target (the tube still on it: tracked, nudged,
// LOCATE'd), the target's true alt/az is where the tube points. Once the
// offset has changed by more than maxMoveDeg the tube has gone elsewhere
// and the reference is not used.
struct LockTargetRef {
    bool   valid = false;
    double raJ = 0, decJ = 0;            // J2000, hours and degrees
    double offAlt = 0, offAz = 0;        // hand control minus true, at the arrival
    static constexpr double kMaxMoveDeg  = 3.0;
    static constexpr double kMaxOffDeg   = 40.0;   // further than this is not the same target
    void Arrive(double ra, double dec, double trueAlt, double trueAz, double hcAlt, double hcAz) {
        offAlt = hcAlt - trueAlt;
        offAz  = AltAzPointingModel::Wrap180(hcAz - trueAz);
        raJ = ra; decJ = dec;
        valid = std::isfinite(offAlt) && std::isfinite(offAz) &&
                std::fabs(offAlt) <= kMaxOffDeg && std::fabs(offAz) * std::cos(trueAlt * 0.017453292519943295) <= kMaxOffDeg;
    }
    // hcAlt/hcAz: the hand control now; trueAlt/trueAz: the target now.
    // How far the offset has moved since the arrival, in degrees on the sky.
    double OffsetMovedDeg(double hcAlt, double hcAz, double trueAlt, double trueAz) const {
        const double dAlt = (hcAlt - trueAlt) - offAlt;
        const double dAz  = AltAzPointingModel::Wrap180(AltAzPointingModel::Wrap180(hcAz - trueAz) - offAz);
        const double c = std::cos(trueAlt * 0.017453292519943295);
        return std::sqrt(dAlt * dAlt + dAz * c * dAz * c);
    }
    bool StillOnTarget(double hcAlt, double hcAz, double trueAlt, double trueAz) const {
        return valid && OffsetMovedDeg(hcAlt, hcAz, trueAlt, trueAz) <= kMaxMoveDeg;
    }
};

} // namespace raduk::core
