#pragma once
// ============================================================
// FocalLengthCalibration.h -- the focal length, set once per train
//
// 2026-12-14, the owner's design (his words): "we are going to set focal
// length and leave it to avoid unintended consequences. The scope
// settings should start based on what it knows (scope size, camera, t
// adapter) and then query SERs from a previous session and then set the
// focal length. From there it should never change until more is added to
// the train like a Barlow or adc."
//
// So:
//   1. The train has a key (RigConfig::TrainKey: telescope, other optics
//      such as the T-adapter, camera and pixel size, reducer or Barlow,
//      ADC). Until a focal length is set for this key, the nominal one
//      (FocalLengthMm x FocalReducer) is used.
//   2. At start-up, if none is set for this key, the newest earlier
//      session's Jupiter runs recorded with this train are found by their
//      observation records, up to three spread through that night, and
//      each SER's disc is measured (DiscFocalLength.h) against Jupiter's
//      equatorial diameter at the run's middle.
//   3. The measured figure is adopted only when it rules nominal out:
//      when nominal lies more than two of its standard uncertainties away
//      (the owner agreed this guard, 2026-12-14). Otherwise nominal is
//      kept, and the line on screen says what was measured and why it
//      was not used. Either way the decision is recorded for this key,
//      and nothing changes it again until the key changes, the owner
//      sets his own figure, or he asks for a new measurement.
//
// Records written before 2026-12-14 have no train key. They are taken as
// this train's when nothing has been set for any train yet, the camera
// and pixel size match, and the train has no reducer, Barlow or ADC --
// which is how the owner's Dec 12 runs were recorded.
//
// Pure apart from the folder scan and the SER reads. Gated by
// tests/focal_length_calibration.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "DiscFocalLength.h"
#include "ObservationRecord.h"
#include "../sky/SkyObject.h"

namespace raduk::core::focalcal {

// The figure is adopted when nominal is more than this many sigma away.
inline constexpr double kRuleOutSigma = 2.0;
inline constexpr size_t kMaxRuns = 3;

struct Run {
    std::string serPath;
    ObservationRecord rec;
};

// What a run must match to count for this train.
struct TrainNow {
    std::string key;           // RigConfig::TrainKey()
    std::string camera;        // CameraName
    double pixelUm = 0;
    bool   plain = true;       // no reducer, Barlow or ADC: legacy records may count
    bool   anySetBefore = false;  // a focal length has been set for some train already
};

inline bool RunFits(const ObservationRecord& r, const TrainNow& t) {
    if (!IsJupiterRun(r)) return false;
    if (r.ended == "recording") return false;            // never finished
    if (r.bin > 1) return false;                         // binned: the pixel is not the sensor's
    if (!r.train.empty()) return r.train == t.key;
    // A record from before the key was written.
    if (t.anySetBefore || !t.plain) return false;
    if (!r.camera.empty() && !t.camera.empty() && r.camera != t.camera) return false;
    if (ObsKnown(r.pixelUm) && t.pixelUm > 0 && std::fabs(r.pixelUm - t.pixelUm) > 0.01) return false;
    return true;
}

// The night a run belongs to: its local solar date at noon-to-noon, from
// the site's longitude where the record has it (UTC otherwise).
inline long long NightOf(const ObservationRecord& r) {
    const double lon = ObsKnown(r.siteLonDeg) ? r.siteLonDeg : 0.0;
    const double local = (double)r.startUnix + lon * 240.0 - 12.0 * 3600.0;
    return (long long)std::floor(local / 86400.0);
}

// The newest night's runs, up to maxRuns spread through it (first, middle,
// last), oldest first.
inline std::vector<Run> PickRuns(std::vector<Run> runs, size_t maxRuns = kMaxRuns) {
    std::vector<Run> out;
    runs.erase(std::remove_if(runs.begin(), runs.end(), [](const Run& r) { return r.rec.startUnix <= 0; }),
               runs.end());
    if (runs.empty() || maxRuns == 0) return out;
    long long newest = NightOf(runs[0].rec);
    for (const Run& r : runs) newest = (std::max)(newest, NightOf(r.rec));
    std::vector<Run> night;
    for (const Run& r : runs) if (NightOf(r.rec) == newest) night.push_back(r);
    std::sort(night.begin(), night.end(), [](const Run& a, const Run& b) { return a.rec.startUnix < b.rec.startUnix; });
    if (night.size() <= maxRuns) return night;
    for (size_t k = 0; k < maxRuns; ++k) {
        const size_t i = maxRuns > 1 ? (size_t)std::llround((double)k * (night.size() - 1) / (maxRuns - 1)) : 0;
        if (out.empty() || out.back().serPath != night[i].serPath) out.push_back(night[i]);
    }
    return out;
}

// Every observation record under `folder` whose SER is beside it and that
// fits this train.
inline std::vector<Run> FindRuns(const std::string& folder, const TrainNow& t) {
    namespace fs = std::filesystem;
    std::vector<Run> out;
    std::error_code ec;
    if (folder.empty() || !fs::is_directory(folder, ec)) return out;
    const std::string suffix = "_observation.txt";
    for (auto it = fs::recursive_directory_iterator(folder, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string p = it->path().string();
        if (p.size() <= suffix.size() || p.compare(p.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
        std::ifstream f(p, std::ios::binary);
        if (!f) continue;
        std::stringstream ss;
        ss << f.rdbuf();
        Run r;
        if (!ParseObservation(ss.str(), r.rec)) continue;
        if (!RunFits(r.rec, t)) continue;
        const std::string ser = p.substr(0, p.size() - suffix.size()) + ".ser";
        if (!fs::is_regular_file(ser, ec)) continue;
        r.serPath = ser;
        out.push_back(std::move(r));
    }
    return out;
}

// One run's measurement.
struct Measured {
    bool   ok = false;
    std::string file;      // the SER's name
    std::string why;       // when !ok
    double mm = 0, sigmaMm = 0;
    double diameterPx = 0, diameterArcsec = 0;
    int64_t midTicks = 0;
};

inline Measured MeasureRun(const Run& r, double pixelUm) {
    Measured m;
    m.file = std::filesystem::path(r.serPath).filename().string();
    const discfl::DiscResult d = discfl::MeasureSer(r.serPath);
    if (!d.ok) { m.why = d.why; return m; }
    int64_t ticks = d.midTicks;
    double jd = ticks > 0 ? discfl::TicksToJd(ticks) : 0.0;
    if (!(jd > 0) && r.rec.startUnix > 0) {
        const double mid = (double)r.rec.startUnix + (r.rec.endUnix > r.rec.startUnix
                                                       ? 0.5 * (r.rec.endUnix - r.rec.startUnix) : 0.0);
        jd = 2440587.5 + mid / 86400.0;
        ticks = (int64_t)((jd - 1721425.5) * 864e9);
    }
    if (!(jd > 0)) { m.why = "no time for the run"; return m; }
    const sky::PlanetApparentSize s = sky::PlanetApparentSizeAt("Jupiter", jd);
    if (!s.valid) { m.why = "no ephemeris for Jupiter"; return m; }
    const double px = (ObsKnown(r.rec.pixelUm) && r.rec.pixelUm > 0) ? r.rec.pixelUm : pixelUm;
    const discfl::Focal f = discfl::FocalFromDisc(d.diameterPx, d.sigmaPx, s.discArcsec, px);
    if (!(f.focalMm > 0)) { m.why = "no pixel size"; return m; }
    m.ok = true;
    m.mm = f.focalMm; m.sigmaMm = f.sigmaMm;
    m.diameterPx = d.diameterPx; m.diameterArcsec = s.discArcsec;
    m.midTicks = ticks;
    return m;
}

// What is set for the train.
struct Decision {
    bool   measured = false;  // at least one run measured
    bool   adopted = false;
    double mm = 0, sigmaMm = 0;
    int    runs = 0;
    std::string when;         // the middle run's time, "2026-12-12 10:36 UTC"
    std::string from;         // "3 Jupiter SERs from 2026-12-12"
    std::string why;          // one sentence for the log and the notice
};

// Combines the runs and applies the guard. The runs share most of their
// error (the limb model), so the combined sigma is never taken below the
// best single run's, and is widened when the runs disagree more than
// their own sigmas say.
inline Decision Decide(const std::vector<Measured>& ms, double nominalMm) {
    Decision d;
    std::vector<const Measured*> ok;
    for (const Measured& m : ms) if (m.ok && m.sigmaMm > 0) ok.push_back(&m);
    if (ok.empty()) {
        d.why = ms.empty() ? "no Jupiter runs with this train were found"
                           : "no Jupiter run could be measured (" + (ms.front().why.empty() ? std::string("unknown") : ms.front().why) + ")";
        return d;
    }
    double sw = 0, swx = 0, best = 1e300;
    for (const Measured* m : ok) {
        const double w = 1.0 / (m->sigmaMm * m->sigmaMm);
        sw += w; swx += w * m->mm;
        best = (std::min)(best, m->sigmaMm);
    }
    const double mean = swx / sw;
    double sigma = 1.0 / std::sqrt(sw);
    if (ok.size() > 1) {
        double chi2 = 0;
        for (const Measured* m : ok) chi2 += (m->mm - mean) * (m->mm - mean) / (m->sigmaMm * m->sigmaMm);
        const double red = chi2 / (ok.size() - 1);
        if (red > 1) sigma *= std::sqrt(red);
    }
    sigma = (std::max)(sigma, best);
    d.measured = true;
    d.mm = mean; d.sigmaMm = sigma; d.runs = (int)ok.size();
    d.when = discfl::TicksToUtc(ok[ok.size() / 2]->midTicks);
    char b[320];
    snprintf(b, sizeof(b), "%d Jupiter SER%s from %s", d.runs, d.runs == 1 ? "" : "s",
             d.when.size() >= 10 ? d.when.substr(0, 10).c_str() : "an earlier session");
    d.from = b;
    const double off = nominalMm > 0 ? std::fabs(mean - nominalMm) : 0.0;
    d.adopted = nominalMm > 0 && off > kRuleOutSigma * sigma;
    if (d.adopted)
        snprintf(b, sizeof(b), "Measured %.0f +/- %.0f mm on %s; nominal %.0f mm is %.1f sigma away, so %.0f mm is set for this train.",
                 mean, sigma, d.from.c_str(), nominalMm, off / sigma, mean);
    else
        snprintf(b, sizeof(b), "Measured %.0f +/- %.0f mm on %s; that does not rule out nominal %.0f mm, so nominal is kept for this train.",
                 mean, sigma, d.from.c_str(), nominalMm);
    d.why = b;
    return d;
}

}  // namespace raduk::core::focalcal
