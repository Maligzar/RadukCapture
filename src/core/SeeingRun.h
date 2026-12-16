#pragma once
// ============================================================
// SeeingRun.h -- phase 188.1b: the seeing figure beyond the HUD
//
// 188.1a put the figure (core/SeeingFeed.h) on the HUD and in the log.
// This carries it to the places the plan named: the status window's
// SEEING row, Dash, the observation record and the REPORT state. The words
// are written here, once, so each place says the same thing and a bench
// test can read them.
//
//   SeeingRun        a recording's figures, kept while it records; the
//                    stop writes the median into the observation record.
//                    The median, not the best: one quiet five seconds is
//                    not the night, and the record is read to compare
//                    runs, not to flatter one.
//   ShakeWarning     the shake detector's finding in words, naming the
//                    frequency ("6.3 Hz: the tube or tripod is ringing").
//   SeeingStatusFor  the status window's row.
//   SeeingReportLine the REPORT state's "seeing" line.
//
// The cause named for each frequency band is INFERRED from how telescope
// mounts usually ring (a slow sway of the whole mount below about 2 Hz, the
// tube and tripod a few Hz to about 20, a fan or motor above); the
// frequency itself is measured. The bar's scale (0.5" full, 4" empty) is a
// display choice, not a judgement of the night.
// ============================================================

#include "SeeingArcsec.h"   // SeeingMode, SeeingModeName

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core {

inline std::string ShakeWarning(double hz) {
    if (!(hz > 0)) return std::string();
    const char* cause = hz < 2.0  ? "the mount or tripod is swaying"
                      : hz < 20.0 ? "the tube or tripod is ringing"
                                  : "a fan or motor is shaking the camera";
    char b[96];
    std::snprintf(b, sizeof b, "%.1f Hz: %s", hz, cause);
    return b;
}

class SeeingRun {
public:
    void Begin() { m_fig.clear(); m_rough = false; m_shakeHz = 0; m_shakeN = 0; m_mode.clear(); }

    // One figure from the feed while the run records. shakeHz 0 = none.
    void Offer(double arcsec, bool rough, double shakeHz, SeeingMode mode) {
        if (!(arcsec > 0) || !std::isfinite(arcsec)) return;
        m_fig.push_back(arcsec);
        m_rough = m_rough || rough;
        m_mode = SeeingModeName(mode);
        if (shakeHz > 0) { ++m_shakeN; m_shakeHz = shakeHz; }
    }

    bool   Has() const { return !m_fig.empty(); }
    int    Figures() const { return (int)m_fig.size(); }
    bool   Rough() const { return m_rough; }
    const std::string& Mode() const { return m_mode; }
    // The latest shake frequency seen, and in how many of the figures.
    double ShakeHz() const { return m_shakeHz; }
    int    ShakeFigures() const { return m_shakeN; }
    double MedianArcsec() const {
        if (m_fig.empty()) return 0.0;
        std::vector<double> v(m_fig);
        std::sort(v.begin(), v.end());
        const size_t n = v.size();
        return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
    }
    double BestArcsec() const { return m_fig.empty() ? 0.0 : *std::min_element(m_fig.begin(), m_fig.end()); }
    double WorstArcsec() const { return m_fig.empty() ? 0.0 : *std::max_element(m_fig.begin(), m_fig.end()); }

    // The [SEEING] run line in the log at the stop.
    std::string LogLine() const {
        if (m_fig.empty()) return "run: no seeing figure (under a minute of steady frames, or none worked out)";
        char b[200];
        std::snprintf(b, sizeof b, "run: median %s%.2f\" over %d figure(s) (best %.2f\", worst %.2f\"), %s",
                      m_rough ? "about " : "", MedianArcsec(), Figures(), BestArcsec(), WorstArcsec(),
                      m_mode.c_str());
        std::string s = b;
        if (m_shakeN > 0) {
            std::snprintf(b, sizeof b, "; shake in %d of them, last %s", m_shakeN, ShakeWarning(m_shakeHz).c_str());
            s += b;
        }
        return s;
    }

private:
    std::vector<double> m_fig;
    bool m_rough = false;
    double m_shakeHz = 0;
    int m_shakeN = 0;
    std::string m_mode;
};

// What the feed holds now, in plain fields (core/SeeingFeed.h's getters).
struct SeeingNow {
    bool ok = false;
    double arcsec = 0;
    bool rough = false;
    double shakeHz = 0;
    SeeingMode mode = SeeingMode::PlanetOnly;
    std::string text;      // the feed's summary, or why there is no figure
};

struct SeeingStatus {
    bool show = true;
    float pct = 0.0f;      // the bar, 0..100: 0.5" full, 4" empty
    int tone = 0;          // 0 good (under 1.5"), 1 fair (under 2.5"), 2 poor or a shake
    std::string bar;       // the words on the bar
    std::string right;     // the figure
};

inline SeeingStatus SeeingStatusFor(const SeeingNow& s) {
    SeeingStatus r;
    const char* mode = s.mode == SeeingMode::DimmMask ? "DIMM" : "planet";
    if (!s.ok) {
        r.pct = 0.0f; r.tone = 0;
        r.bar = std::string(mode) + ": " + (s.text.empty() ? std::string("collecting frames") : s.text);
        r.right = "--";
        return r;
    }
    r.pct = (float)(100.0 * std::clamp((4.0 - s.arcsec) / 3.5, 0.0, 1.0));
    r.tone = s.shakeHz > 0 ? 2 : s.arcsec < 1.5 ? 0 : s.arcsec < 2.5 ? 1 : 2;
    char b[40];
    std::snprintf(b, sizeof b, "%s%.2f\"", s.rough ? "~" : "", s.arcsec);
    r.right = b;
    r.bar = mode;
    if (s.rough) r.bar += s.mode == SeeingMode::PlanetOnly ? ", rough (disc)" : ", rough (exposure)";
    if (s.shakeHz > 0) {   // the cause is in the notice and the log; the bar is short
        std::snprintf(b, sizeof b, ", shake %.1f Hz left out", s.shakeHz);
        r.bar += b;
    }
    return r;
}

inline std::string SeeingReportLine(const SeeingNow& s, const SeeingRun* run = nullptr) {
    std::string r = std::string(SeeingModeName(s.mode)) + ": " +
                    (s.text.empty() ? std::string("collecting frames") : s.text);
    if (run && run->Has()) {
        char b[96];
        std::snprintf(b, sizeof b, "; this run's median %.2f\" over %d figure(s)",
                      run->MedianArcsec(), run->Figures());
        r += b;
    }
    return r;
}

} // namespace raduk::core
