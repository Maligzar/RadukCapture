#pragma once
// ============================================================
//  GrsData.h -- phase 225: the Great Red Spot's longitude from a
//  database of published measurements
//
//  One person's own images are too few to say where the Red Spot will be
//  in a month. JUPOS (jupos.org, Hans-Joerg Mettig and the measurers)
//  publishes every measurement of Jupiter's features since 1950s plates,
//  as WinJUPOS measurement files (.mea), one per measurer, in one zip:
//  rPosiData.htm links "PosDataMEA-<date>.zip", about 37 MB. JUPOS
//  states no terms for reuse ("Copyright 1998-2026"), so the archive and
//  the table made from it stay on this PC, under the data folder, and are
//  never committed or sent anywhere (as IMCCE's predictions are kept).
//
//  The .mea record, as read from those files: a Julian date (8-byte
//  little-endian double), a pascal string of 9 characters (type, 2
//  letters; System 1/2/3 as a digit or a space in older records; the
//  feature's name, 6 characters), a pascal string of 2 characters, then
//  the longitudes in Systems I, II and III (4-byte floats). The Red Spot
//  is the feature "RS": type RC its centre (DC in older work for the dark
//  centre), RP and RF its preceding and following ends. A centre is
//  used as measured; where a measurer gave only the two ends at one
//  moment, their midpoint stands in.
//
//  The owner's own WinJUPOS measurements are read by the same parser
//  (rig.ini GrsOwnMeaFolder) and go into the same table, source "own".
//
//  From the table:
//    DailyMedians    one figure per UT day, so a night measured by
//                    twenty people does not outweigh a night measured
//                    by one; the median throws out the odd mislabel.
//    FitDrift        a straight line through the last 240 days, refit
//                    once without points more than 3 robust sigmas off.
//    Backtest        the same fit made from every day in the table's
//                    past, its prediction compared with what was then
//                    measured 30 to 180 days later: the 68% error by
//                    horizon. That is the "+-" shown with a transit.
//    ModelFromFit    a GrsModel at the newest measurement, its drift,
//                    its error table and its source line.
//
//  On the archive of 2026-08-14 (6,259 centre measurements): drift 1.7
//  degrees a month, the 68% error 1.2 deg 30 days out, 1.7 at 90, 2.8 at
//  150, 3.1 at 180 (1 degree is 1.65 minutes of transit time).
//
//  Pure: tests/grs_data.cpp.
// ============================================================

#include "JupiterEvents.h"   // GrsModel, JdFromIsoDate
#include "../core/ZipRead.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace raduk::sky::grs {

struct Measure {
    double jd = 0;          // UT
    double lon2 = 0;        // System II, degrees
    std::string kind;       // "centre" or "ends"
    std::string source;     // "JUPOS", "own", ...
    std::string who;        // the measurer's file, as the source names it
};

inline double Wrap180(double a) {
    a = std::fmod(a + 180.0, 360.0);
    if (a < 0) a += 360.0;
    return a - 180.0;
}
inline double Norm360d(double a) {
    a = std::fmod(a, 360.0);
    return a < 0 ? a + 360.0 : a;
}

// The Red Spot's measurements in one .mea file's bytes.
inline std::vector<Measure> ParseMea(const uint8_t* d, size_t n, const std::string& source, const std::string& who) {
    std::vector<Measure> out;
    struct End { double jd; double lon2; char which; };
    std::vector<End> ends;
    // "\t" + type(2) + system(1) + "RS    " + "\x02" + 2 characters, then 3 floats.
    for (size_t p = 8; p + 1 + 9 + 1 + 2 + 12 <= n; ++p) {
        if (d[p] != 9) continue;
        const uint8_t* s = d + p + 1;
        if (!(s[0] >= 'A' && s[0] <= 'Z' && s[1] >= 'A' && s[1] <= 'Z')) continue;
        if (!(s[2] == ' ' || (s[2] >= '0' && s[2] <= '9'))) continue;
        if (std::memcmp(s + 3, "RS    ", 6) != 0) continue;
        if (s[9] != 2) continue;
        double jd = 0;
        std::memcpy(&jd, d + p - 8, 8);
        if (!(jd > 2430000.0 && jd < 2480000.0)) continue;
        float l[3];
        std::memcpy(l, s + 12, 12);
        const double lon2 = l[1];
        if (!(lon2 >= 0.0 && lon2 <= 360.0)) continue;
        const char t0 = (char)s[0], t1 = (char)s[1];
        if ((t0 == 'R' || t0 == 'D') && t1 == 'C') {
            out.push_back({ jd, Norm360d(lon2), "centre", source, who });
        } else if (t0 == 'R' && (t1 == 'P' || t1 == 'F')) {
            ends.push_back({ jd, lon2, t1 });
        }
        p += 9 + 12;
    }
    // Ends given at one moment (within a minute) without a centre then.
    for (size_t i = 0; i < ends.size(); ++i) {
        if (ends[i].which != 'P') continue;
        for (size_t j = 0; j < ends.size(); ++j) {
            if (ends[j].which != 'F' || std::fabs(ends[j].jd - ends[i].jd) > 1.0 / 1440.0) continue;
            bool centre = false;
            for (const auto& m : out)
                if (std::fabs(m.jd - ends[i].jd) <= 1.0 / 1440.0) { centre = true; break; }
            if (!centre) {
                const double mid = ends[i].lon2 + Wrap180(ends[j].lon2 - ends[i].lon2) / 2.0;
                out.push_back({ ends[i].jd, Norm360d(mid), "ends", source, who });
            }
            break;
        }
    }
    std::sort(out.begin(), out.end(), [](const Measure& a, const Measure& b) { return a.jd < b.jd; });
    return out;
}

// ── The archive ───────────────────────────────────────────

// ".mea" at the end, any case.
inline bool EndsMea(const std::string& n) {
    if (n.size() < 4) return false;
    std::string e = n.substr(n.size() - 4);
    for (auto& c : e) c = (char)std::tolower((unsigned char)c);
    return e == ".mea";
}

// The newest "etc/PosDataMEA-YYYY-MM-DD.zip" a JUPOS page links; "" if none.
inline std::string NewestArchive(const std::string& html) {
    std::string best;
    for (size_t p = html.find("PosDataMEA-"); p != std::string::npos; p = html.find("PosDataMEA-", p + 1)) {
        const size_t e = html.find(".zip", p);
        if (e == std::string::npos || e - p != 21) continue;   // PosDataMEA-2026-08-14
        const std::string name = html.substr(p, e + 4 - p);
        if (name > best) best = name;   // ISO dates sort as text
    }
    return best;
}

// Every Red Spot measurement in an archive's .mea files.
inline std::vector<Measure> FromArchive(const std::string& zipBytes, const std::string& source,
                                                         int* files = nullptr) {
    std::vector<Measure> out;
    const auto* d = (const uint8_t*)zipBytes.data();
    int n = 0;
    std::vector<uint8_t> body;
    for (const auto& e : raduk::core::zip::List(d, zipBytes.size())) {
        if (e.name.size() < 4 || !EndsMea(e.name)) continue;
        if (!raduk::core::zip::Extract(d, zipBytes.size(), e, body)) continue;
        ++n;
        const size_t slash = e.name.find_last_of("/\\");
        const std::string who = slash == std::string::npos ? e.name : e.name.substr(slash + 1);
        const auto ms = ParseMea(body.data(), body.size(), source, who);
        out.insert(out.end(), ms.begin(), ms.end());
    }
    if (files) *files = n;
    return out;
}

// ── The table on disk ─────────────────────────────────────────
// "jd,date,lon2,kind,source,who", one measurement a line, '#' comments.

inline std::string IsoDate(double jd) {
    int y, m, d;
    raduk::sky::jupiter::UtDate(jd, y, m, d);
    char b[16]; std::snprintf(b, sizeof(b), "%04d-%02d-%02d", y, m, d);
    return b;
}

inline std::string CsvLine(const Measure& m) {
    char b[64];
    std::snprintf(b, sizeof(b), "%.5f,%s,%.2f,", m.jd, IsoDate(m.jd).c_str(), m.lon2);
    return std::string(b) + m.kind + "," + m.source + "," + m.who;
}
inline bool ParseCsvLine(const std::string& l, Measure& m) {
    if (l.empty() || l[0] == '#' || l.rfind("jd,", 0) == 0) return false;
    std::vector<std::string> f;
    size_t a = 0;
    for (;;) {
        const size_t c = l.find(',', a);
        f.push_back(l.substr(a, c == std::string::npos ? std::string::npos : c - a));
        if (c == std::string::npos) break;
        a = c + 1;
    }
    if (f.size() < 5) return false;
    m.jd = std::atof(f[0].c_str());
    m.lon2 = std::atof(f[2].c_str());
    if (!(m.jd > 2430000.0 && m.jd < 2480000.0) || !(m.lon2 >= 0 && m.lon2 <= 360)) return false;
    m.kind = f[3]; m.source = f[4];
    m.who = f.size() > 5 ? f[5] : "";
    while (!m.who.empty() && (m.who.back() == '\r' || m.who.back() == '\n')) m.who.pop_back();
    return true;
}
inline std::string CsvHeader() {
    return "# Great Red Spot System II longitudes (phase 225). Kept on this PC only: JUPOS's\n"
           "# measurements carry no terms for reuse. Rows of other sources are kept as they are.\n"
           "jd,date,lon2,kind,source,who\n";
}

// ── The fit ───────────────────────────────────────────────────

struct Day { double jd; double lon2; int n; };   // jd: the UT day's noon

// One median per UT day, oldest first. The day's longitudes are taken
// about their first, so a spot near 0/360 does not split.
inline std::vector<Day> DailyMedians(const std::vector<Measure>& ms) {
    std::map<long, std::vector<double>> by;
    for (const auto& m : ms) by[(long)std::floor(m.jd + 0.5)].push_back(m.lon2);
    std::vector<Day> out;
    for (auto& [k, v] : by) {
        const double base = v.front();
        for (auto& x : v) x = base + Wrap180(x - base);
        std::sort(v.begin(), v.end());
        const size_t h = v.size() / 2;
        const double med = (v.size() % 2) ? v[h] : 0.5 * (v[h - 1] + v[h]);
        out.push_back({ (double)k, Norm360d(med), (int)v.size() });
    }
    return out;
}

struct Fit {
    bool ok = false;
    double x0 = 0;            // the newest day used; lon = a + b * (jd - x0)
    double a = 0, b = 0;      // degrees, degrees a day
    double sd = 0;            // residual, degrees
    int days = 0, kept = 0, measurements = 0;
    double newestJd = 0;      // the newest measurement
    std::string why;          // when !ok
};

namespace detail {
struct Line { double a, b, sd; };
inline Line LeastSquares(const std::vector<double>& x, const std::vector<double>& y) {
    const size_t n = x.size();
    double mx = 0, my = 0;
    for (size_t i = 0; i < n; ++i) { mx += x[i]; my += y[i]; }
    mx /= (double)n; my /= (double)n;
    double sxx = 0, sxy = 0;
    for (size_t i = 0; i < n; ++i) { sxx += (x[i] - mx) * (x[i] - mx); sxy += (x[i] - mx) * (y[i] - my); }
    Line l{};
    l.b = sxx > 0 ? sxy / sxx : 0.0;
    l.a = my - l.b * mx;
    double ss = 0;
    for (size_t i = 0; i < n; ++i) { const double r = y[i] - (l.a + l.b * x[i]); ss += r * r; }
    l.sd = n > 2 ? std::sqrt(ss / (double)(n - 2)) : 0.0;
    return l;
}
// Days in (asOf - window, asOf]; fit, reject past 3 robust sigmas (+0.5 deg
// so a tight run does not throw out honest scatter), fit again.
inline bool FitWindow(const std::vector<Day>& days, double asOf, double window, Fit& f) {
    std::vector<const Day*> in;
    for (const auto& d : days)
        if (d.jd > asOf - window && d.jd <= asOf) in.push_back(&d);
    f.days = (int)in.size();
    if (in.size() < 15) { f.why = "fewer than 15 measured days in the last " + std::to_string((int)window) + " days"; return false; }
    if (in.back()->jd - in.front()->jd < window * 0.4) { f.why = "the measured days span too little time"; return false; }
    f.x0 = in.back()->jd;
    const double base = in.back()->lon2;
    std::vector<double> x, y;
    for (const Day* d : in) { x.push_back(d->jd - f.x0); y.push_back(base + Wrap180(d->lon2 - base)); }
    Line l = LeastSquares(x, y);
    std::vector<double> r;
    for (size_t i = 0; i < x.size(); ++i) r.push_back(std::fabs(y[i] - (l.a + l.b * x[i])));
    std::vector<double> s = r;
    std::nth_element(s.begin(), s.begin() + s.size() / 2, s.end());
    const double lim = 3.0 * 1.4826 * s[s.size() / 2] + 0.5;
    std::vector<double> x2, y2;
    for (size_t i = 0; i < x.size(); ++i)
        if (r[i] <= lim) { x2.push_back(x[i]); y2.push_back(y[i]); }
    if (x2.size() < 10) { f.why = "too few measured days agree with each other"; return false; }
    l = LeastSquares(x2, y2);
    f.a = l.a; f.b = l.b; f.sd = l.sd; f.kept = (int)x2.size();
    f.ok = true;
    return true;
}
}  // namespace detail

inline constexpr double kWindowDays = 240.0;

// The fit through the newest kWindowDays of the table (as of asOfJd when
// given, so a backtest or a test can stand in the past).
inline Fit FitDrift(const std::vector<Measure>& ms, double asOfJd = 0.0, double window = kWindowDays) {
    Fit f;
    std::vector<Measure> use;
    for (const auto& m : ms)
        if (asOfJd <= 0.0 || m.jd <= asOfJd) use.push_back(m);
    f.measurements = (int)use.size();
    if (use.empty()) { f.why = "no measurements"; return f; }
    for (const auto& m : use) f.newestJd = (std::max)(f.newestJd, m.jd);
    const auto days = DailyMedians(use);
    detail::FitWindow(days, std::floor(f.newestJd + 0.5), window, f);
    return f;
}
inline double FitLongitude(const Fit& f, double jd) { return Norm360d(f.a + f.b * (jd - f.x0)); }

// The 68% error of the fit's prediction by days ahead, from standing on
// every measured day of the table's past (every `stride`th) and comparing
// with the median measured within 2 days of the horizon. Rising days.
inline std::vector<std::pair<double, double>> Backtest(const std::vector<Measure>& ms, int stride = 3,
                                                       double window = kWindowDays) {
    static const double kAhead[] = { 30, 60, 90, 120, 150, 180 };
    const auto days = DailyMedians(ms);
    std::map<long, double> at;
    for (const auto& d : days) at[(long)d.jd] = d.lon2;
    std::vector<std::vector<double>> errs(6);
    for (size_t i = 0; i < days.size(); i += (size_t)(std::max)(1, stride)) {
        Fit f;
        if (!detail::FitWindow(days, days[i].jd, window, f)) continue;
        for (int k = 0; k < 6; ++k) {
            const long t = (long)(days[i].jd + kAhead[k]);
            auto it = at.lower_bound(t - 2);
            if (it == at.end() || it->first > t + 2) continue;
            errs[k].push_back(std::fabs(Wrap180(f.a + f.b * ((double)it->first - f.x0) - it->second)));
        }
    }
    std::vector<std::pair<double, double>> out;
    for (int k = 0; k < 6; ++k) {
        auto& e = errs[k];
        if (e.size() < 20) continue;
        std::sort(e.begin(), e.end());
        out.push_back({ kAhead[k], e[(size_t)(0.68 * (double)(e.size() - 1))] });
    }
    return out;
}

// A GrsModel from the fit: at the newest measured day, its drift a month,
// the backtest's error table (the fit's own scatter at 0 days) and where
// it all came from.
inline raduk::sky::jupiter::GrsModel ModelFromFit(const Fit& f, const std::vector<std::pair<double, double>>& err68,
                                                  const std::string& source) {
    raduk::sky::jupiter::GrsModel g;
    g.epochJd = f.x0;
    g.lonSysII = Norm360d(f.a);
    g.driftDegPerMonth = f.b * raduk::sky::jupiter::GrsModel::kMonthDays;
    g.source = source;
    g.measurements = f.measurements;
    if (!err68.empty()) {
        g.err68.push_back({ 0.0, (std::min)(f.sd, err68.front().second) });
        g.err68.insert(g.err68.end(), err68.begin(), err68.end());
    }
    return g;
}

// "JUPOS, 6,259 measurements, newest 2026-07-30" for the panel and the log.
inline std::string SourceLine(const raduk::sky::jupiter::GrsModel& g) {
    if (g.source.empty()) return "rig.ini GrsLonSys2 (set by hand)";
    std::string n = std::to_string(g.measurements);
    for (int i = (int)n.size() - 3; i > 0; i -= 3) n.insert((size_t)i, ",");
    return g.source + ", " + n + " measurements, newest " + IsoDate(g.epochJd);
}

}  // namespace raduk::sky::grs
