#pragma once
// ============================================================
// ApparitionLedger.h -- phase 193.0: a season of nights, and what
// predicted the good ones at this site
//
// Every imager has beliefs about their site: the jet stream ruins it,
// the first hour is always soft, a cold night is a good night. A season
// of the app's own figures can test them. One row per run: the Detail
// meter (185, arcseconds, smaller is finer), seeing in arcseconds (188),
// the jet stream over the site (phase 160 weather), the mirror's lag
// behind the air (189), the collimation offset (187), and the planet's
// altitude.
//
// The ledger keeps the best run per target per night, because a night
// is as good as its best moment, and ranks each factor against the
// detail with Spearman's rank correlation: rank-based, so a factor that
// matters in a curve rather than a line still shows, and one outlier
// night cannot carry it. With fewer than 8 nights for a target it says
// so and ranks nothing: a correlation over five nights is noise
// (INFERRED threshold; the significance figure below is the honest one).
//
// Stored as CSV, one row per run, so the owner can open it in anything.
// tests/apparition_ledger.cpp builds a season where the jet stream
// drives the detail and altitude does not.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace raduk::core {

struct LedgerRow {
    std::string night;        // yyyy-mm-dd of the evening
    std::string target;
    std::string runFile;
    double detailArcsec = 0;  // 0 = not measured
    double seeingArcsec = 0;  // 0 = not measured
    double jetMs = -1;        // < 0 = unknown
    double mirrorDeltaC = -99;// -99 = unknown
    double collimFrac = -1;   // < 0 = unknown
    double altDeg = -99;      // -99 = unknown
};

struct LedgerFactor {
    std::string name;
    int    nights = 0;
    double rho = 0;           // Spearman: + means a bigger factor, a coarser detail
    double pApprox = 1;       // two-sided, from the t approximation
    std::string reading;
};

struct LedgerReport {
    std::string target;
    int nights = 0;
    double bestArcsec = 0;
    std::string bestNight;
    std::vector<LedgerFactor> factors;
    std::string summary;
};

namespace ledger_detail {

inline std::vector<double> Ranks(const std::vector<double>& v) {
    std::vector<size_t> idx(v.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
    std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) { return v[a] < v[b]; });
    std::vector<double> r(v.size());
    for (size_t i = 0; i < idx.size();) {
        size_t j = i;
        while (j + 1 < idx.size() && v[idx[j + 1]] == v[idx[i]]) ++j;
        const double avg = 0.5 * (double)(i + j) + 1.0;
        for (size_t k = i; k <= j; ++k) r[idx[k]] = avg;
        i = j + 1;
    }
    return r;
}

inline double Pearson(const std::vector<double>& a, const std::vector<double>& b) {
    const size_t n = a.size();
    double ma = 0, mb = 0;
    for (size_t i = 0; i < n; ++i) { ma += a[i]; mb += b[i]; }
    ma /= n; mb /= n;
    double sab = 0, saa = 0, sbb = 0;
    for (size_t i = 0; i < n; ++i) { sab += (a[i] - ma) * (b[i] - mb); saa += (a[i] - ma) * (a[i] - ma); sbb += (b[i] - mb) * (b[i] - mb); }
    return (saa > 0 && sbb > 0) ? sab / std::sqrt(saa * sbb) : 0.0;
}

// Two-sided p for a correlation via t with n-2 degrees of freedom; the
// t tail from the regularised incomplete beta by continued fraction.
inline double BetaCf(double a, double b, double x) {
    double c = 1, d = 1 - (a + b) * x / (a + 1);
    if (std::fabs(d) < 1e-300) d = 1e-300;
    d = 1 / d;
    double h = d;
    for (int m = 1; m < 200; ++m) {
        const int m2 = 2 * m;
        double aa = m * (b - m) * x / ((a + m2 - 1) * (a + m2));
        d = 1 + aa * d; if (std::fabs(d) < 1e-300) d = 1e-300;
        c = 1 + aa / c; if (std::fabs(c) < 1e-300) c = 1e-300;
        d = 1 / d; h *= d * c;
        aa = -(a + m) * (a + b + m) * x / ((a + m2) * (a + m2 + 1));
        d = 1 + aa * d; if (std::fabs(d) < 1e-300) d = 1e-300;
        c = 1 + aa / c; if (std::fabs(c) < 1e-300) c = 1e-300;
        d = 1 / d;
        const double del = d * c;
        h *= del;
        if (std::fabs(del - 1) < 1e-12) break;
    }
    return h;
}
inline double IncBeta(double a, double b, double x) {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    const double lb = std::lgamma(a + b) - std::lgamma(a) - std::lgamma(b) + a * std::log(x) + b * std::log(1 - x);
    if (x < (a + 1) / (a + b + 2)) return std::exp(lb) * BetaCf(a, b, x) / a;
    return 1 - std::exp(lb) * BetaCf(b, a, 1 - x) / b;
}
inline double CorrP(double r, int n) {
    if (n < 3) return 1;
    const double df = n - 2;
    const double rr = (std::min)(0.999999, std::fabs(r));
    const double t = rr * std::sqrt(df / (1 - rr * rr));
    return IncBeta(df / 2, 0.5, df / (df + t * t));
}

inline std::string Field(const std::string& s) {
    if (s.find_first_of(",\"\n") == std::string::npos) return s;
    std::string o = "\"";
    for (char c : s) { if (c == '"') o += '"'; o += c; }
    return o + "\"";
}

} // namespace ledger_detail

inline constexpr int kLedgerMinNights = 8;

inline std::string LedgerHeader() {
    return "night,target,run,detail_arcsec,seeing_arcsec,jet_ms,mirror_delta_c,collim_frac,alt_deg";
}

inline std::string LedgerLine(const LedgerRow& r) {
    using ledger_detail::Field;
    char b[200];
    std::snprintf(b, sizeof b, ",%.3f,%.3f,%.1f,%.2f,%.3f,%.1f", r.detailArcsec, r.seeingArcsec, r.jetMs,
                  r.mirrorDeltaC, r.collimFrac, r.altDeg);
    return Field(r.night) + "," + Field(r.target) + "," + Field(r.runFile) + b;
}

inline bool ParseLedgerLine(const std::string& line, LedgerRow& r) {
    std::vector<std::string> f;
    std::string cur;
    bool q = false;
    for (size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (q) {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; ++i; }
            else if (c == '"') q = false;
            else cur += c;
        } else if (c == '"') q = true;
        else if (c == ',') { f.push_back(cur); cur.clear(); }
        else if (c != '\r') cur += c;
    }
    f.push_back(cur);
    if (f.size() != 9 || f[0] == "night") return false;
    try {
        r.night = f[0]; r.target = f[1]; r.runFile = f[2];
        r.detailArcsec = std::stod(f[3]); r.seeingArcsec = std::stod(f[4]); r.jetMs = std::stod(f[5]);
        r.mirrorDeltaC = std::stod(f[6]); r.collimFrac = std::stod(f[7]); r.altDeg = std::stod(f[8]);
    } catch (...) { return false; }
    return true;
}

// The best measured run per night for one target.
inline std::vector<LedgerRow> BestPerNight(const std::vector<LedgerRow>& rows, const std::string& target) {
    std::map<std::string, LedgerRow> best;
    for (const auto& r : rows) {
        if (r.target != target || r.detailArcsec <= 0) continue;
        auto it = best.find(r.night);
        if (it == best.end() || r.detailArcsec < it->second.detailArcsec) best[r.night] = r;
    }
    std::vector<LedgerRow> out;
    for (auto& kv : best) out.push_back(kv.second);
    return out;
}

inline LedgerReport AnalyseLedger(const std::vector<LedgerRow>& rows, const std::string& target) {
    using namespace ledger_detail;
    LedgerReport rep;
    rep.target = target;
    const auto nights = BestPerNight(rows, target);
    rep.nights = (int)nights.size();
    for (const auto& n : nights)
        if (rep.bestArcsec == 0 || n.detailArcsec < rep.bestArcsec) { rep.bestArcsec = n.detailArcsec; rep.bestNight = n.night; }

    char b[256];
    if (rep.nights < kLedgerMinNights) {
        std::snprintf(b, sizeof b, "%s: %d night(s) measured; %d are needed before any factor is ranked", target.c_str(),
                      rep.nights, kLedgerMinNights);
        rep.summary = b;
        return rep;
    }
    struct Def { const char* name; double LedgerRow::*m; bool (*known)(double); const char* unit; };
    const Def defs[] = {
        {"seeing", &LedgerRow::seeingArcsec, [](double v) { return v > 0; }, "arcsec"},
        {"jet stream", &LedgerRow::jetMs, [](double v) { return v >= 0; }, "m/s"},
        {"mirror lag", &LedgerRow::mirrorDeltaC, [](double v) { return v > -98; }, "C"},
        {"collimation", &LedgerRow::collimFrac, [](double v) { return v >= 0; }, "of radius"},
        {"altitude", &LedgerRow::altDeg, [](double v) { return v > -98; }, "deg"},
    };
    for (const auto& d : defs) {
        std::vector<double> x, y;
        for (const auto& n : nights)
            if (d.known(n.*d.m)) { x.push_back(n.*d.m); y.push_back(n.detailArcsec); }
        LedgerFactor f;
        f.name = d.name;
        f.nights = (int)x.size();
        if (f.nights < kLedgerMinNights) {
            f.reading = "not enough nights with this measured";
        } else {
            f.rho = Pearson(Ranks(x), Ranks(y));
            f.pApprox = CorrP(f.rho, f.nights);
            const char* dir = f.rho > 0 ? "more of it, coarser detail" : "more of it, finer detail";
            if (f.pApprox < 0.05)
                std::snprintf(b, sizeof b, "matters here: rho %+.2f over %d nights (p %.3f), %s", f.rho, f.nights, f.pApprox, dir);
            else
                std::snprintf(b, sizeof b, "no clear effect yet: rho %+.2f over %d nights (p %.2f)", f.rho, f.nights, f.pApprox);
            f.reading = b;
        }
        rep.factors.push_back(f);
    }
    std::sort(rep.factors.begin(), rep.factors.end(), [](const LedgerFactor& a, const LedgerFactor& b) {
        return std::fabs(a.rho) > std::fabs(b.rho);
    });
    std::snprintf(b, sizeof b, "%s: %d nights, best %.2f\" on %s", target.c_str(), rep.nights, rep.bestArcsec,
                  rep.bestNight.c_str());
    rep.summary = b;
    for (const auto& f : rep.factors)
        if (f.nights >= kLedgerMinNights && f.pApprox < 0.05) rep.summary += "; " + f.name + " " + f.reading;
    return rep;
}

} // namespace raduk::core
