#pragma once
// ============================================================
// SerRecord.h -- phase 203 (A.0, A.1): what a SER held, kept after the file
// ============================================================
//
// The owner, 2026-12-05: "keep a database of the telemetry so that I don't
// have to keep the files". Phase 196 keeps each run's settings (run) and
// every frame's sharpness (frame). What only the SER itself knew -- its
// header, its timestamp trailer, its size -- went with the file. This is
// one ser_record row per run that keeps it.
//
// The app's half: at the end of a run, one "ser_file" pseudo-record names
// the SER and its _quality.txt, and the telemetry writer thread reads the
// header and the trailer (never the pixels) and writes the row, as it does
// for frame_file. Nothing here runs on the capture or UI thread. The app
// does not hash the file: reading 20 GB back right after a run would
// compete with the next one. tools/ser_record.py (run by
// telemetry_import.py) adds the sha256 later, and fills rows for SERs the
// app never summarised. The two compute the same numbers, by the same
// rules: a gap is an interval over 1.5x the median (core/DropLedger.h), and
// the best second is the one-second window of frames with the highest mean
// score.
//
// The emulator never writes here: the store is not opened for it (196).
//
// Pure apart from SqlForSerFile, which reads the file. Plan:
// docs/Phase203-Plan-SER-Record.md.
// ============================================================

#include "ObservationRecord.h"
#include "SerReader.h"
#include "Telemetry.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace raduk::core::telemetry {

// SER times are 100 ns ticks since 0001-01-01.
inline constexpr long long kSerTicksAtUnixEpoch = 621355968000000000LL;
inline constexpr double kSerGapFactor = 1.5;

// UTC ms from SER ticks, or -1 when the tick count is not a date in
// 2000-2099 (a zero stamp, garbage).
inline long long SerTicksToUtcMs(long long ticks) {
    if (ticks <= kSerTicksAtUnixEpoch) return -1;
    const long long ms = (ticks - kSerTicksAtUnixEpoch) / 10000;
    const long long lo = 946684800000LL, hi = 4102444800000LL;   // 2000-01-01, 2100-01-01
    return (ms >= lo && ms < hi) ? ms : -1;
}

struct SerSummary {
    bool        read = false;          // the header was a SER we could read
    std::string error;
    long long   sizeBytes = -1;
    std::string colour;
    int         width = 0, height = 0, bitDepth = 0;
    long long   framesHeader = -1, frames = -1;
    bool        recovered = false;     // unclosed: counted from the size
    std::string observer, instrument, telescope;
    long long   headerUtcMs = -1;
    bool        trailer = false;
    long long   firstUtcMs = -1, lastUtcMs = -1;
    double      medianIntervalMs = NAN, fps = NAN, maxGapMs = NAN;
    long long   gaps = -1;
    long long   scores = 0;
    double      p10 = NAN, p50 = NAN, p90 = NAN;
    long long   bestSecondUtcMs = -1;
    double      bestSecondSharp = NAN;
    bool Complete() const { return read && !recovered && trailer; }
};

// The p-th fraction of sorted values, interpolated (as ser_record.py).
inline double Percentile(const std::vector<double>& sorted, double p) {
    if (sorted.empty()) return NAN;
    const double k = (sorted.size() - 1) * p;
    const size_t lo = (size_t)k;
    const size_t hi = (std::min)(lo + 1, sorted.size() - 1);
    return sorted[lo] + (sorted[hi] - sorted[lo]) * (k - (double)lo);
}

// Timing from the trailer's ticks. Leaves the timing fields unset if any
// stamp is not a date.
inline void SummariseTiming(const std::vector<int64_t>& ticks, SerSummary& s) {
    if (ticks.empty()) return;
    for (int64_t t : ticks) if (SerTicksToUtcMs(t) < 0) return;
    s.firstUtcMs = SerTicksToUtcMs(ticks.front());
    s.lastUtcMs = SerTicksToUtcMs(ticks.back());
    std::vector<long long> d, pos;
    d.reserve(ticks.size());
    for (size_t i = 1; i < ticks.size(); ++i) d.push_back(ticks[i] - ticks[i - 1]);
    for (long long x : d) if (x > 0) pos.push_back(x);
    if (pos.empty()) return;
    std::sort(pos.begin(), pos.end());
    const long long med = pos[pos.size() / 2];   // the upper median, as the tool takes it
    s.medianIntervalMs = med / 1e4;
    s.fps = 1e7 / (double)med;
    s.gaps = 0;
    long long maxGap = 0;
    for (long long x : d)
        if ((double)x > kSerGapFactor * (double)med) { ++s.gaps; maxGap = (std::max)(maxGap, x); }
    s.maxGapMs = s.gaps ? maxGap / 1e4 : 0.0;
}

// The one-second window with the highest mean score. stampsMs[i] belongs
// to scores[i]; nothing when the lengths differ.
inline void BestSecond(const std::vector<long long>& stampsMs, const std::vector<double>& scores, SerSummary& s) {
    const size_t n = scores.size();
    if (n == 0 || stampsMs.size() != n) return;
    size_t j = 0;
    double total = 0.0;
    for (size_t i = 0; i < n; ++i) {
        while (j < n && stampsMs[j] - stampsMs[i] < 1000) total += scores[j++];
        const double mean = total / (double)(j - i);
        if (std::isnan(s.bestSecondSharp) || mean > s.bestSecondSharp) {
            s.bestSecondSharp = mean;
            s.bestSecondUtcMs = stampsMs[i];
        }
        total -= scores[i];
    }
}

// Header, trailer and scores into one summary. ticks: the trailer (empty if
// none); scores: the run's per-frame scores in frame order.
inline SerSummary Summarise(const ser::Info& in, const std::vector<int64_t>& ticks, const std::vector<double>& scores) {
    SerSummary s;
    s.sizeBytes = in.fileBytes;
    if (!in.ok) { s.error = in.error; return s; }
    s.read = true;
    s.colour = ser::ColorName(in.colorId);
    s.width = in.width; s.height = in.height; s.bitDepth = in.depth;
    s.framesHeader = in.headerFrames; s.frames = in.frames;
    s.recovered = in.recovered;
    s.observer = in.observer; s.instrument = in.instrument; s.telescope = in.telescope;
    s.headerUtcMs = SerTicksToUtcMs(in.dateTimeUtc);
    s.trailer = !ticks.empty() && (long long)ticks.size() == in.frames;
    if (s.trailer) SummariseTiming(ticks, s);
    s.scores = (long long)scores.size();
    std::vector<double> sorted = scores;
    std::sort(sorted.begin(), sorted.end());
    s.p10 = Percentile(sorted, 0.1); s.p50 = Percentile(sorted, 0.5); s.p90 = Percentile(sorted, 0.9);
    if (s.firstUtcMs >= 0 && (long long)scores.size() == s.frames) {
        std::vector<long long> ms;
        ms.reserve(ticks.size());
        for (int64_t t : ticks) ms.push_back(SerTicksToUtcMs(t));
        BestSecond(ms, scores, s);
    }
    return s;
}

// Reads a SER's header and trailer, not its pixels. False if the file
// cannot be opened; a file that is not a SER comes back with !in.ok.
inline bool ReadSerHeaderAndTrailer(const std::string& path, ser::Info& in, std::vector<int64_t>& ticks) {
    ticks.clear();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { in = {}; in.error = "cannot open the file"; return false; }
    const int64_t size = ser::detail::SizeOf(f);
    uint8_t h[ser::kHeaderBytes] = {};
    if (size < ser::kHeaderBytes || fread(h, 1, (size_t)ser::kHeaderBytes, f) != (size_t)ser::kHeaderBytes) {
        in = {}; in.fileBytes = size; in.error = "too short for a SER header";
        fclose(f);
        return true;
    }
    in = ser::ParseHeader(h, size);
    if (in.ok && in.hasTimestamps) {
        ticks.resize((size_t)in.frames);
        if (ser::detail::Seek(f, ser::kHeaderBytes + in.frames * in.frameBytes) != 0 ||
            fread(ticks.data(), 8, ticks.size(), f) != ticks.size())
            ticks.clear();
    }
    fclose(f);
    return true;
}

// The end-of-run record: names the SER and its quality file; the writer
// thread expands it (SqlForSerFile). The central meridians come from the
// observation record (NaN: not known).
inline Record SerFile(const std::string& runFile, const std::string& serPath, const std::string& qualityPath,
                      const std::string& machine, double cm1 = NAN, double cm2 = NAN, double cm3 = NAN) {
    Record r;
    r.table = "ser_file";   // pseudo-table, expanded by the store
    r.Set("run_file", Value::T(runFile)).Set("path", Value::T(serPath)).Set("quality", Value::T(qualityPath))
     .Set("machine", Value::T(machine))
     .Set("cm_sys1_deg", Value::R(cm1)).Set("cm_sys2_deg", Value::R(cm2)).Set("cm_sys3_deg", Value::R(cm3));
    return r;
}

// The same, from the run's observation record: what the end-of-run hook
// (A.1, after the writer fixes) posts beside FrameFile.
inline Record SerFileFor(const ObservationRecord& o, const std::string& serPath, const std::string& qualityPath,
                         const std::string& machine) {
    auto cm = [](double v) { return ObsKnown(v) ? v : NAN; };
    return SerFile(o.file, serPath, qualityPath, machine, cm(o.cmSysIDeg), cm(o.cmSysIIDeg), cm(o.cmSysIIIDeg));
}

// The ser_record row for a summary. source "app"; no sha256 (see the top).
inline Record SerRecordRow(const std::string& runFile, const std::string& path, const std::string& machine,
                           const SerSummary& s, long long mtimeUtcMs, double cm1, double cm2, double cm3,
                           long long nowUtcMs) {
    Record r;
    r.table = "ser_record";
    r.conflict = OnConflict::Replace;
    auto known = [](long long v) { return v < 0 ? Value::N() : Value::I(v); };
    auto txt = [](const std::string& v) { return v.empty() ? Value::N() : Value::T(v); };
    r.Set("run_file", Value::T(runFile)).Set("path", Value::T(path)).Set("machine", txt(machine))
     .Set("size_bytes", known(s.sizeBytes)).Set("mtime_utc_ms", known(mtimeUtcMs)).Set("sha256", Value::N());
    if (s.read) {
        r.Set("colour", Value::T(s.colour)).Set("width", Value::I(s.width)).Set("height", Value::I(s.height))
         .Set("bit_depth", Value::I(s.bitDepth)).Set("frames_header", known(s.framesHeader))
         .Set("frames", known(s.frames)).Set("recovered", Value::I(s.recovered ? 1 : 0))
         .Set("observer", txt(s.observer)).Set("instrument", txt(s.instrument)).Set("telescope", txt(s.telescope))
         .Set("header_utc_ms", known(s.headerUtcMs)).Set("trailer", Value::I(s.trailer ? 1 : 0))
         .Set("first_utc_ms", known(s.firstUtcMs)).Set("last_utc_ms", known(s.lastUtcMs))
         .Set("median_interval_ms", Value::R(s.medianIntervalMs)).Set("fps", Value::R(s.fps))
         .Set("gaps", known(s.gaps)).Set("max_gap_ms", Value::R(s.maxGapMs))
         .Set("time_source", s.firstUtcMs >= 0 ? Value::T("trailer") : s.headerUtcMs >= 0 ? Value::T("header") : Value::N());
    }
    r.Set("scores", Value::I(s.scores))
     .Set("sharp_p10", Value::R(s.p10)).Set("sharp_p50", Value::R(s.p50)).Set("sharp_p90", Value::R(s.p90))
     .Set("best_second_utc_ms", known(s.bestSecondUtcMs)).Set("best_second_sharp", Value::R(s.bestSecondSharp))
     .Set("cm_sys1_deg", Value::R(cm1)).Set("cm_sys2_deg", Value::R(cm2)).Set("cm_sys3_deg", Value::R(cm3))
     .Set("complete", Value::I(s.Complete() ? 1 : 0)).Set("read_utc_ms", Value::I(nowUtcMs))
     .Set("source", Value::T("app"));
    return r;
}

// On the writer thread: a ser_file record into its INSERT. A SER that is
// gone is nothing to write ("SELECT 1;"), as a gone quality file is for
// frame_file; one that cannot be read as a SER still gets a row with its
// size, so the run shows it was looked at.
// The file's time is left to the tool (it fills it with the hash).
inline std::string SqlForSerFile(const Record& rec) {
    const long long mtimeUtcMs = -1;
    std::string run, path, quality, machine;
    double cm[3] = { NAN, NAN, NAN };
    for (auto& c : rec.cols) {
        if (c.first == "run_file") run = c.second.s;
        else if (c.first == "path") path = c.second.s;
        else if (c.first == "quality") quality = c.second.s;
        else if (c.first == "machine") machine = c.second.s;
        else if (c.first == "cm_sys1_deg" && c.second.kind == Value::Real) cm[0] = c.second.r;
        else if (c.first == "cm_sys2_deg" && c.second.kind == Value::Real) cm[1] = c.second.r;
        else if (c.first == "cm_sys3_deg" && c.second.kind == Value::Real) cm[2] = c.second.r;
    }
    if (run.empty() || path.empty()) return "";
    ser::Info in;
    std::vector<int64_t> ticks;
    if (!ReadSerHeaderAndTrailer(path, in, ticks)) return "SELECT 1;";
    std::vector<double> scores;
    if (!quality.empty()) {
        std::ifstream q(quality, std::ios::binary);
        if (q) scores = ParseQualityScores(std::string((std::istreambuf_iterator<char>(q)), {}));
    }
    const SerSummary s = Summarise(in, ticks, scores);
    const std::string sql = InsertSql(SerRecordRow(run, path, machine, s, mtimeUtcMs, cm[0], cm[1], cm[2], UtcMsNow()));
    return sql.empty() ? "SELECT 1;" : sql;
}

// A SER by its name (".ser", any case). The end-of-run hook posts a
// ser_file only for these: a FITS run has no SER header or trailer.
inline bool IsSerPath(const std::string& p) {
    if (p.size() < 4) return false;
    std::string e = p.substr(p.size() - 4);
    for (char& c : e) c = (char)std::tolower((unsigned char)c);
    return e == ".ser";
}

// This PC's name, for the machine column ("" if not known).
inline std::string MachineName() {
    const char* n = std::getenv("COMPUTERNAME");
    if (!n || !*n) n = std::getenv("HOSTNAME");
    return n ? std::string(n) : std::string();
}

} // namespace raduk::core::telemetry
