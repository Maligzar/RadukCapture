#pragma once
// ============================================================
// PixelSamples.h -- phase 196.2: small pixel samples of every run
// ============================================================
//
// Phase 196's plan, section 4 (approved by the owner 2026-12-05):
// telemetry tunes control loops, but it cannot test a stacker. For that
// you need real frames, in sequence, with the night's real seeing. So for
// every SER the app records it keeps, in
// <TelemetryDir>\samples\<UTC night>\<run>\:
//
//   1. <run>_clip300.ser: 300 consecutive frames cropped round the planet
//      (_clipN.ser for a run of N < 300 frames: all of it),
//      centred on the run's best-seeing second. Raw bytes, Bayer phase kept
//      (the crop starts on even pixels), the frames' own timestamps in the
//      trailer: a stacker reads it as it would the whole SER.
//   2. <run>_best1..5.fits and <run>_worst1..5.fits: the sharpest and the
//      softest frames by the run's own scores, same crop size, each centred
//      on its own frame's planet, 16-bit.
//   3. <run>_stack.png: QUICK STACK (183.2) of the clip's best 25%.
//   4. <run>_samples.txt: what was chosen and why, in words.
//
// Which clips stay (the plan's rule): the first clip of a target each
// night always; a later run of that target only when its seeing beat the
// night's best so far. "Seeing" here is the clip's mean frame score, which
// is only comparable between runs at the same exposure and gain, so a run
// at new settings counts as a first. The stills and the thumbnail are kept
// for every run (about 1.3 MB). Nothing is ever deleted: a later, better
// clip is kept beside the earlier one. Each night's decisions are in
// samples\<night>\keep.tsv, so a replay never decides twice.
//
// Where it runs: at the end of a run the app posts one "sample_file"
// pseudo-record (as for frame_file and ser_file, phase 203), and the
// telemetry writer thread does the reading and writing, off the capture and
// UI threads. A missing drive spools the record and the samples are made
// when it is back, if the SER is still there. Each step is idempotent: a
// replay or a retried batch remakes only files that are missing. The
// emulator never gets here (no store, no sink: phase 196).
//
// Every file goes in the sample table with its sha256 (kinds clip,
// best_frame, worst_frame, stack_thumb). The thumbnail is NOT put in the
// stack table: it is a stack of 75 frames of a clip, not of the run, and a
// linked stack is one of the things that lets a SER be listed as safe to
// delete (phase 203).
//
// Pure apart from SqlForSampleFile, which reads the SER and writes files.
// Plan: docs/Phase196-Plan-Telemetry-Database.md, section 4.
// ============================================================

#include "FITSFormat.h"
#include "ObservationRecord.h"
#include "PngWrite.h"
#include "QuickStack.h"
#include "SerReader.h"
#include "SerRecord.h"
#include "Sha256.h"
#include "Telemetry.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

namespace raduk::core::telemetry {

namespace samples {

inline constexpr int64_t kClipFrames  = 300;   // the plan: 300 consecutive frames
inline constexpr int     kStills      = 5;     // best 5 and worst 5
inline constexpr double  kMargin      = 1.6;   // crop side = planet's widest extent x this (as 203.4)
inline constexpr int     kMinSide     = 64;
inline constexpr int     kMaxSide     = 512;   // a Moon or full-field run: the centre 512, not the sensor
inline constexpr double  kThumbPercent = 25.0; // QUICK STACK's default share

// ── Which frames ─────────────────────────────────────────────

struct Choice {
    bool    ok = false;
    std::string why;                 // when !ok
    int64_t clipFirst = 0, clipCount = 0;
    int64_t bestSecondFirst = -1, bestSecondCount = 0;   // -1: no timestamps, the best 300 by index
    double  clipMean = NAN;          // mean score over the clip (the run's "seeing" for the keep rule)
    std::vector<int64_t> best, worst;   // best[0] the sharpest; worst[0] the softest
};

// The clip: kClipFrames consecutive frames centred on the one-second window
// with the highest mean score (the same window ser_record calls the best
// second). With no usable timestamps, the kClipFrames window with the
// highest mean. A run shorter than the clip gives all of it. Scores that
// are not numbers (nan) count as the lowest. stampsMs[i] belongs to
// scores[i]; pass an empty vector when there are none.
inline Choice Choose(const std::vector<double>& scores, const std::vector<long long>& stampsMs) {
    Choice c;
    const int64_t n = (int64_t)scores.size();
    if (n == 0) { c.why = "no frame scores"; return c; }
    auto val = [&](int64_t i) { const double v = scores[(size_t)i]; return std::isfinite(v) ? v : -1e300; };
    const int64_t len = (std::min)(n, kClipFrames);

    bool timed = (int64_t)stampsMs.size() == n;
    for (size_t i = 1; timed && i < stampsMs.size(); ++i) if (stampsMs[i] < stampsMs[i - 1] || stampsMs[i] < 0) timed = false;
    if (timed && n > 0 && stampsMs[0] < 0) timed = false;
    if (timed) {
        int64_t j = 0, bi = 0, bj = 0;
        double total = 0.0, bestMean = -1e301;
        for (int64_t i = 0; i < n; ++i) {
            while (j < n && stampsMs[(size_t)j] - stampsMs[(size_t)i] < 1000) total += val(j++);
            const double mean = total / (double)(j - i);
            if (mean > bestMean) { bestMean = mean; bi = i; bj = j; }
            total -= val(i);
        }
        c.bestSecondFirst = bi;
        c.bestSecondCount = bj - bi;
        const int64_t centre = bi + (bj - bi) / 2;
        c.clipFirst = std::clamp<int64_t>(centre - len / 2, 0, n - len);
    } else {
        double total = 0.0, bestTotal = -1e301;
        for (int64_t i = 0; i < n; ++i) {
            total += val(i);
            if (i >= len) total -= val(i - len);
            if (i >= len - 1 && total > bestTotal) { bestTotal = total; c.clipFirst = i - len + 1; }
        }
    }
    c.clipCount = len;
    double sum = 0.0;
    int64_t counted = 0;
    for (int64_t i = c.clipFirst; i < c.clipFirst + len; ++i)
        if (std::isfinite(scores[(size_t)i])) { sum += scores[(size_t)i]; ++counted; }
    c.clipMean = counted ? sum / (double)counted : NAN;

    // Best and worst: finite scores only, ties to the earlier frame. With
    // fewer than ten frames the two lists share none: best first.
    std::vector<int64_t> idx;
    for (int64_t i = 0; i < n; ++i) if (std::isfinite(scores[(size_t)i])) idx.push_back(i);
    std::stable_sort(idx.begin(), idx.end(), [&](int64_t a, int64_t b) { return scores[(size_t)a] > scores[(size_t)b]; });
    const size_t nb = (std::min)((size_t)kStills, idx.size());
    c.best.assign(idx.begin(), idx.begin() + nb);
    std::vector<int64_t> rest(idx.begin() + nb, idx.end());
    std::stable_sort(rest.begin(), rest.end(), [&](int64_t a, int64_t b) { return scores[(size_t)a] < scores[(size_t)b]; });
    const size_t nw = (std::min)((size_t)kStills, rest.size());
    c.worst.assign(rest.begin(), rest.begin() + nw);
    c.ok = true;
    return c;
}

// ── Where the planet is ──────────────────────────────────────

struct Box { int cx = 0, cy = 0, extent = 0; };

// Centre and widest extent of the bright disc in one frame: the pixels
// (every step-th, each way) above half way between the frame's median and
// its maximum. The same rule as tools/ser_record.py planet_box (203.4).
inline Box PlanetBox(const std::vector<uint16_t>& p16, int w, int h, int step = 4) {
    Box b{ w / 2, h / 2, 0 };
    if (w <= 0 || h <= 0 || p16.size() < (size_t)w * h) return b;
    std::vector<uint16_t> vals;
    for (int y = 0; y < h; y += step)
        for (int x = 0; x < w; x += step) vals.push_back(p16[(size_t)y * w + x]);
    if (vals.empty()) return b;
    std::vector<uint16_t> sorted = vals;
    std::sort(sorted.begin(), sorted.end());
    const double lo = sorted[sorted.size() / 2], hi = sorted.back();
    if (hi <= lo) return b;
    const double cut = lo + 0.5 * (hi - lo);
    long long sx = 0, sy = 0, n = 0;
    int x0 = w, x1 = -1, y0 = h, y1 = -1;
    for (int y = 0; y < h; y += step)
        for (int x = 0; x < w; x += step)
            if (p16[(size_t)y * w + x] > cut) {
                sx += x; sy += y; ++n;
                x0 = (std::min)(x0, x); x1 = (std::max)(x1, x);
                y0 = (std::min)(y0, y); y1 = (std::max)(y1, y);
            }
    if (n == 0) return b;
    b.cx = (int)(sx / n); b.cy = (int)(sy / n);
    b.extent = (std::max)(x1 - x0, y1 - y0) + step;
    return b;
}

struct Crop { int x0 = 0, y0 = 0, side = 0; };

// The square side for a planet of `extent` pixels whose centre wanders by
// `drift` pixels over the frames: extent x kMargin plus the drift, at least
// kMinSide, at most kMaxSide and the frame's shorter side, even.
inline int SideFor(int extent, int drift, int w, int h) {
    int side = (std::max)(kMinSide, (int)std::lround(extent * kMargin) + (std::max)(0, drift));
    side = (std::min)({ side, kMaxSide, w, h });
    return side - side % 2;
}

// A side x side square centred on (cx, cy), inside the frame, starting on
// even pixels so a Bayer frame keeps its pattern.
inline Crop CropAt(int cx, int cy, int side, int w, int h) {
    Crop c;
    c.side = side;
    c.x0 = std::clamp(cx - side / 2, 0, (std::max)(0, w - side));
    c.y0 = std::clamp(cy - side / 2, 0, (std::max)(0, h - side));
    c.x0 -= c.x0 % 2;
    c.y0 -= c.y0 % 2;
    return c;
}

inline std::vector<uint16_t> CropPlane(const std::vector<uint16_t>& p16, int w, const Crop& c) {
    std::vector<uint16_t> o((size_t)c.side * c.side);
    for (int y = 0; y < c.side; ++y)
        std::copy_n(p16.begin() + (size_t)(c.y0 + y) * w + c.x0, c.side, o.begin() + (size_t)y * c.side);
    return o;
}

// ── The keep rule ────────────────────────────────────────────

struct KeepLine {
    std::string run, target;
    double exposureMs = NAN, gain = NAN, clipMean = NAN;
    bool   clipKept = false;
};

inline std::string Lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

inline std::string Num(double v) {
    if (!std::isfinite(v)) return "nan";
    char b[48];
    std::snprintf(b, sizeof b, "%.6g", v);
    return b;
}

// One line of keep.tsv: run, target, exposure, gain, clip mean, kept (1/0).
inline std::string KeepLineText(const KeepLine& k) {
    std::string t = k.target;
    for (char& c : t) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return k.run + "\t" + t + "\t" + Num(k.exposureMs) + "\t" + Num(k.gain) + "\t" + Num(k.clipMean) + "\t" +
           (k.clipKept ? "1" : "0") + "\n";
}

inline std::vector<KeepLine> ParseKeep(const std::string& text) {
    std::vector<KeepLine> out;
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(p, e - p);
        p = e + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> f;
        size_t q = 0;
        for (;;) {
            const size_t t = line.find('\t', q);
            f.push_back(line.substr(q, t == std::string::npos ? std::string::npos : t - q));
            if (t == std::string::npos) break;
            q = t + 1;
        }
        if (f.size() != 6) continue;   // a torn last line after a power cut
        auto num = [](const std::string& s) { char* end = nullptr; const double d = std::strtod(s.c_str(), &end);
                                              return (end && end != s.c_str()) ? d : NAN; };
        KeepLine k;
        k.run = f[0]; k.target = f[1];
        k.exposureMs = num(f[2]); k.gain = num(f[3]); k.clipMean = num(f[4]);
        k.clipKept = f[5] == "1";
        out.push_back(k);
    }
    return out;
}

inline bool SameSetting(double a, double b) {
    if (std::isnan(a) || std::isnan(b)) return std::isnan(a) && std::isnan(b);
    return std::fabs(a - b) <= 1e-6 * (std::max)(1.0, std::fabs(a));
}

// Whether this run's clip stays, given tonight's earlier decisions. why
// says it in words, for the samples.txt beside it.
inline bool DecideClip(const std::vector<KeepLine>& tonight, const std::string& target, double exposureMs,
                       double gain, double clipMean, std::string& why) {
    const std::string t = Lower(target);
    const std::string name = target.empty() ? std::string("this target") : target;
    bool anyKept = false, comparable = false;
    double best = -1e301;
    for (const KeepLine& k : tonight) {
        if (!k.clipKept || Lower(k.target) != t) continue;
        anyKept = true;
        if (SameSetting(k.exposureMs, exposureMs) && SameSetting(k.gain, gain) && std::isfinite(k.clipMean)) {
            comparable = true;
            best = (std::max)(best, k.clipMean);
        }
    }
    if (!anyKept) { why = "the first clip of " + name + " tonight"; return true; }
    if (!comparable) { why = "the first clip of " + name + " tonight at this exposure and gain"; return true; }
    if (std::isfinite(clipMean) && clipMean > best) {
        why = "its seeing (mean score " + Num(clipMean) + ") beat tonight's best clip of " + name + " (" + Num(best) + ")";
        return true;
    }
    why = "tonight's best clip of " + name + " (mean score " + Num(best) + ") is better than this one (" +
          Num(clipMean) + "); only the stills and the stack are kept";
    return false;
}

// ── Files ────────────────────────────────────────────────────

// "2026-12-17" from UTC ms (the same night folder rule as 203.4's clips: in
// Arizona a whole night falls on one UTC date).
inline std::string NightOf(long long utcMs) {
    const std::time_t t = (std::time_t)(utcMs / 1000);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char b[48];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    return b;
}

// The file name without its folder (either slash, whatever the host) or ".ser".
inline std::string StemOf(const std::string& runFile) {
    const size_t cut = runFile.find_last_of("\\/");
    std::string s = cut == std::string::npos ? runFile : runFile.substr(cut + 1);
    if (s.size() > 4 && Lower(s.substr(s.size() - 4)) == ".ser") s.resize(s.size() - 4);
    return s;
}

// A 2-D 16-bit FITS of one cropped frame. Rows top first, as the app's own
// FITS (ROWORDER TOP-DOWN); a Bayer crop keeps the sensor's pattern.
inline std::vector<uint8_t> StillFits(const std::vector<uint16_t>& px, int side, const ser::Info& in,
                                      int64_t frame, double score, int64_t ticks, const std::string& runFile,
                                      const std::string& kind, const Crop& at) {
    namespace fx = raduk::core::fits;
    std::string h;
    h += fx::CardBool("SIMPLE", true, "conforms to FITS");
    h += fx::CardInt("BITPIX", 16, "16-bit samples");
    h += fx::CardInt("NAXIS", 2);
    h += fx::CardInt("NAXIS1", side);
    h += fx::CardInt("NAXIS2", side);
    h += fx::CardInt("BZERO", 32768, "unsigned 16-bit");
    h += fx::CardInt("BSCALE", 1);
    if (in.IsBayer()) h += fx::CardString("BAYERPAT", ser::ColorName(in.colorId));
    h += fx::CardString("ROWORDER", "TOP-DOWN", "first row is the sensor's top");
    if (ticks > 0) h += fx::CardString("DATE-OBS", fx::IsoFromTicks(ticks), "the frame's SER timestamp, UTC");
    h += fx::CardString("RUNFILE", runFile, "the recording this frame came from");
    h += fx::CardInt("FRAMENO", frame, "frame index in the recording, from 0");
    h += fx::CardReal("SHARPNES", std::isfinite(score) ? score : 0.0, 4, "the run's own frame score");
    h += fx::CardString("SAMPLE", kind, "phase 196.2 pixel sample");
    h += fx::CardInt("CROPX", at.x0, "crop origin on the frame, px");
    h += fx::CardInt("CROPY", at.y0);
    h += fx::CardInt("SRCDEPTH", in.depth, "bits per sample in the recording");
    h += fx::CardString("CREATOR", "RadukCapture", "phase 196.2");
    h += fx::CardEnd();
    h.append(fx::PaddingFor(h.size()), ' ');
    std::vector<uint8_t> out(h.begin(), h.end());
    const size_t at0 = out.size();
    out.resize(at0 + px.size() * 2);
    for (size_t i = 0; i < px.size(); ++i) {
        const uint16_t v = (uint16_t)(px[i] ^ 0x8000);   // minus BZERO
        out[at0 + i * 2] = (uint8_t)(v >> 8);
        out[at0 + i * 2 + 1] = (uint8_t)(v & 0xFF);
    }
    out.resize(out.size() + fx::PaddingFor(out.size() - at0), 0);
    return out;
}

inline bool WriteBytes(const std::string& path, const std::vector<uint8_t>& b) {
    const std::string tmp = path + ".part";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f.write((const char*)b.data(), (std::streamsize)b.size())) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) { std::filesystem::remove(tmp, ec); return false; }
    return true;
}

// frames [first, first + count) of src, each cropped to `c`, as a SER at
// `out`: the source's header with the new size and count, the crops' raw
// bytes, and the frames' own timestamps when the source has a trailer.
// Reads only the crop's rows of each frame.
inline bool WriteClip(const std::string& src, const ser::Info& in, const std::vector<int64_t>& ticks,
                      int64_t first, int64_t count, const Crop& c, const std::string& out, std::string& why) {
    FILE* f = std::fopen(src.c_str(), "rb");
    if (!f) { why = "cannot open the recording"; return false; }
    uint8_t hdr[ser::kHeaderBytes];
    if (std::fread(hdr, 1, sizeof hdr, f) != sizeof hdr) { std::fclose(f); why = "cannot read the header"; return false; }
    const int32_t side = c.side, frames = (int32_t)count;
    memcpy(hdr + 26, &side, 4);
    memcpy(hdr + 30, &side, 4);
    memcpy(hdr + 38, &frames, 4);
    FILE* o = std::fopen(out.c_str(), "wb");
    if (!o) { std::fclose(f); why = "cannot write " + out; return false; }
    bool ok = std::fwrite(hdr, 1, sizeof hdr, o) == sizeof hdr;
    const int64_t px = (int64_t)in.Planes() * in.BytesPerSample();
    const int64_t row = (int64_t)in.width * px;
    std::vector<uint8_t> band((size_t)(row * c.side));
    for (int64_t i = first; ok && i < first + count; ++i) {
        const int64_t at = ser::kHeaderBytes + i * in.frameBytes + (int64_t)c.y0 * row;
        if (ser::detail::Seek(f, at) != 0 || std::fread(band.data(), 1, band.size(), f) != band.size()) {
            ok = false; why = "the recording ended early"; break;
        }
        for (int y = 0; ok && y < c.side; ++y)
            ok = std::fwrite(band.data() + y * row + c.x0 * px, 1, (size_t)(c.side * px), o) == (size_t)(c.side * px);
    }
    if (ok && (int64_t)ticks.size() == in.frames)
        ok = std::fwrite(ticks.data() + first, 8, (size_t)count, o) == (size_t)count;
    std::fclose(f);
    if (std::fclose(o) != 0) ok = false;
    if (!ok && why.empty()) why = "the write failed";
    return ok;
}

inline std::string ReadText(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return f ? std::string((std::istreambuf_iterator<char>(f)), {}) : std::string();
}

inline bool Exists(const std::string& p) {
    std::error_code ec;
    return std::filesystem::is_regular_file(p, ec);
}

// What one run's samples came to; the SQL is built from it.
struct Made {
    bool ran = false;            // the recording was read
    std::string dir, why;        // why: when !ran
    std::string clipPath;        // empty when the clip was not kept
    std::string clipWhy;         // the keep rule, in words
    std::vector<std::pair<std::string, std::string>> files;   // (kind, path) of each file on disk
    Choice choice;
    Crop crop;
};

// Reads the recording and writes the run's samples under root. Never
// changes the recording; remakes only what is missing.
inline Made MakeSamples(const std::string& runFile, const std::string& serPath, const std::vector<double>& scores,
                        const std::string& target, double exposureMs, double gain, const std::string& root) {
    namespace fs = std::filesystem;
    Made m;
    ser::Reader rd;
    if (!rd.Open(serPath)) { m.why = rd.GetInfo().error.empty() ? "cannot open the recording" : rd.GetInfo().error; return m; }
    const ser::Info in = rd.GetInfo();
    if ((int64_t)scores.size() != in.frames) {
        m.why = "frame scores (" + std::to_string(scores.size()) + ") do not match the frames (" +
                std::to_string(in.frames) + ")";
        return m;
    }
    if (in.width < 16 || in.height < 16) { m.why = "frames too small"; return m; }
    std::vector<int64_t> ticks;
    std::vector<long long> ms;
    for (int64_t i = 0; i < in.frames; ++i) {
        const int64_t t = rd.Timestamp(i);
        ticks.push_back(t);
        ms.push_back(SerTicksToUtcMs(t));
    }
    bool stamped = in.hasTimestamps;
    for (long long v : ms) if (v < 0) { stamped = false; break; }
    if (!stamped) { ms.clear(); ticks.clear(); }

    m.choice = Choose(scores, ms);
    if (!m.choice.ok) { m.why = m.choice.why; return m; }
    const Choice& c = m.choice;

    long long nightMs = stamped ? ms.front() : SerTicksToUtcMs(in.dateTimeUtc);
    if (nightMs < 0) nightMs = UtcMsNow();
    const std::string night = NightOf(nightMs);
    const std::string stem = StemOf(runFile.empty() ? serPath : runFile);
    const fs::path nightDir = fs::path(root) / night;
    const fs::path dir = nightDir / stem;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (!fs::is_directory(dir, ec)) { m.why = "cannot make " + dir.string(); return m; }
    m.dir = dir.string();
    m.ran = true;

    // The keep decision: once per run, kept in keep.tsv.
    const std::string keepPath = (nightDir / "keep.tsv").string();
    const std::vector<KeepLine> tonight = ParseKeep(ReadText(keepPath));
    bool keepClip = false, decided = false;
    for (const KeepLine& k : tonight)
        if (k.run == stem) { keepClip = k.clipKept; decided = true; }
    if (decided) {
        m.clipWhy = keepClip ? "kept (decided when the run was first sampled)"
                             : "not kept (decided when the run was first sampled)";
    } else {
        keepClip = DecideClip(tonight, target, exposureMs, gain, c.clipMean, m.clipWhy);
        KeepLine k{ stem, target, exposureMs, gain, c.clipMean, keepClip };
        std::ofstream kf(keepPath, std::ios::binary | std::ios::app);
        if (tonight.empty() && !Exists(keepPath)) kf << "# run\ttarget\texposure_ms\tgain\tclip_mean\tclip_kept\n";
        kf << KeepLineText(k);
    }

    // The crop: the planet in the clip's first, middle and last frames; the
    // square is its median extent x kMargin plus how far it wandered.
    std::vector<uint8_t> raw;
    std::vector<uint16_t> p16;
    std::vector<Box> boxes;
    for (int64_t i : { c.clipFirst, c.clipFirst + c.clipCount / 2, c.clipFirst + c.clipCount - 1 }) {
        if (!rd.ReadFrame(i, raw)) continue;
        ser::ToPlane16(raw.data(), in, p16);
        boxes.push_back(PlanetBox(p16, in.width, in.height));
    }
    if (boxes.empty()) { m.ran = false; m.why = "cannot read the clip's frames"; return m; }
    std::vector<int> ext;
    int minX = in.width, maxX = 0, minY = in.height, maxY = 0;
    long long sx = 0, sy = 0;
    for (const Box& b : boxes) {
        ext.push_back(b.extent);
        minX = (std::min)(minX, b.cx); maxX = (std::max)(maxX, b.cx);
        minY = (std::min)(minY, b.cy); maxY = (std::max)(maxY, b.cy);
        sx += b.cx; sy += b.cy;
    }
    std::sort(ext.begin(), ext.end());
    const int drift = (std::max)(maxX - minX, maxY - minY);
    const int side = SideFor(ext[ext.size() / 2], drift, in.width, in.height);
    m.crop = CropAt((int)(sx / (long long)boxes.size()), (int)(sy / (long long)boxes.size()), side, in.width, in.height);

    // The clip, and the thumbnail stacked from it.
    char name[64];
    std::snprintf(name, sizeof name, "_clip%lld.ser", (long long)c.clipCount);
    const std::string clip = (dir / (stem + name)).string();
    const std::string thumb = (dir / (stem + "_stack.png")).string();
    const bool needClip = keepClip && !Exists(clip);
    const bool needThumb = !Exists(thumb);
    if (needClip || needThumb) {
        const std::string part = clip + ".part";
        std::string why;
        if (WriteClip(serPath, in, ticks, c.clipFirst, c.clipCount, m.crop, part, why)) {
            if (needThumb) {
                quickstack::Options opt;
                opt.percent = kThumbPercent;
                const quickstack::Result r = quickstack::Run(part, opt);
                if (r.ok) png::Write(thumb, quickstack::Preview8(r), r.sw, r.sh, 3);
            }
            if (needClip) fs::rename(part, clip, ec);
            fs::remove(part, ec);   // our own scratch copy, when the clip is not kept
        } else {
            fs::remove(part, ec);
            m.clipWhy += "; the clip could not be written: " + why;
        }
    }
    if (keepClip && Exists(clip)) { m.clipPath = clip; m.files.emplace_back("clip", clip); }

    // The stills, each centred on its own frame's planet, the clip's side.
    auto still = [&](const std::vector<int64_t>& which, const char* word, const char* kind) {
        for (size_t k = 0; k < which.size(); ++k) {
            const std::string p = (dir / (stem + "_" + word + std::to_string(k + 1) + ".fits")).string();
            if (!Exists(p)) {
                if (!rd.ReadFrame(which[k], raw)) continue;
                ser::ToPlane16(raw.data(), in, p16);
                const Box b = PlanetBox(p16, in.width, in.height);
                const Crop at = CropAt(b.cx, b.cy, side, in.width, in.height);
                const int64_t t = ticks.empty() ? 0 : ticks[(size_t)which[k]];
                const std::string label = std::string(word) + " " + std::to_string(k + 1);
                if (!WriteBytes(p, StillFits(CropPlane(p16, in.width, at), side, in, which[k],
                                             scores[(size_t)which[k]], t, runFile, label, at)))
                    continue;
            }
            m.files.emplace_back(kind, p);
        }
    };
    still(c.best, "best", "best_frame");
    still(c.worst, "worst", "worst_frame");
    if (Exists(thumb)) m.files.emplace_back("stack_thumb", thumb);

    // In words, for whoever opens the folder.
    const std::string about = (dir / (stem + "_samples.txt")).string();
    if (!Exists(about)) {
        std::string s = "# RadukCapture phase 196.2 pixel samples\n";
        auto line = [&](const std::string& k, const std::string& v) { s += k + " = " + v + "\n"; };
        auto list = [&](const std::vector<int64_t>& v) {
            std::string o;
            for (int64_t i : v) { if (!o.empty()) o += ", "; o += std::to_string(i) + " (" + Num(scores[(size_t)i]) + ")"; }
            return o;
        };
        line("run", runFile);
        line("recording", serPath);
        line("target", target.empty() ? "(not known)" : target);
        line("exposure_ms", Num(exposureMs));
        line("gain", Num(gain));
        line("frames", std::to_string(in.frames));
        line("clip_frames", std::to_string(c.clipFirst) + " to " + std::to_string(c.clipFirst + c.clipCount - 1));
        line("clip_centred_on", c.bestSecondFirst >= 0
             ? "the best second, frames " + std::to_string(c.bestSecondFirst) + " to " +
               std::to_string(c.bestSecondFirst + c.bestSecondCount - 1)
             : std::string("the best 300 frames in a row (no timestamps)"));
        line("clip_mean_score", Num(c.clipMean));
        line("clip", m.clipPath.empty() ? "not kept" : "kept");
        line("clip_why", m.clipWhy);
        line("crop", std::to_string(side) + " x " + std::to_string(side) + " at " + std::to_string(m.crop.x0) +
             ", " + std::to_string(m.crop.y0));
        line("best", list(c.best));
        line("worst", list(c.worst));
        std::ofstream(about, std::ios::binary) << s;
    }
    return m;
}

} // namespace samples

// ── The record and the writer thread ─────────────────────────

// Where samples go: <TelemetryDir>\samples. main.cpp sets it when it opens
// the store (never for the emulator); empty means no samples are made.
inline std::string& SamplesRootRef() { static std::string r; return r; }
inline std::string SamplesRoot() { return SamplesRootRef(); }

inline Record SampleFile(const std::string& runFile, const std::string& serPath, const std::string& qualityPath,
                         const std::string& target, double exposureMs, double gain, const std::string& root) {
    Record r;
    r.table = "sample_file";   // pseudo-table, expanded by the store
    r.Set("run_file", Value::T(runFile)).Set("path", Value::T(serPath)).Set("quality", Value::T(qualityPath))
     .Set("target", Value::T(target)).Set("exposure_ms", Value::R(exposureMs)).Set("gain", Value::R(gain))
     .Set("root", Value::T(root));
    return r;
}

// The end-of-run record, from the run's observation record.
inline Record SampleFileFor(const ObservationRecord& o, const std::string& serPath, const std::string& qualityPath,
                            const std::string& root) {
    return SampleFile(o.file, serPath, qualityPath, o.target, ObsKnown(o.exposureMs) ? o.exposureMs : NAN,
                      ObsKnown(o.gain) ? o.gain : NAN, root);
}

// The sample rows for what MakeSamples left on disk, each with its sha256.
inline std::string SampleRowsSql(const std::string& runFile, const samples::Made& m) {
    std::string sql;
    for (const auto& kv : m.files) {
        Record r;
        r.table = "sample";
        r.conflict = OnConflict::Replace;
        const std::string h = sha256::OfFile(kv.second);
        r.Set("run_file", Value::T(runFile)).Set("kind", Value::T(kv.first)).Set("path", Value::T(kv.second))
         .Set("sha256", h.empty() ? Value::N() : Value::T(h));
        const std::string s = InsertSql(r);
        if (!s.empty()) { sql += s; sql += '\n'; }
    }
    return sql;
}

// On the writer thread: a sample_file record into its samples and their
// rows. A recording that is gone, has no scores yet, or cannot be read is
// nothing to write ("SELECT 1;"), as a gone quality file is for frame_file.
inline std::string SqlForSampleFile(const Record& rec) {
    std::string run, path, quality, target, root;
    double exposure = NAN, gain = NAN;
    for (auto& c : rec.cols) {
        if (c.first == "run_file") run = c.second.s;
        else if (c.first == "path") path = c.second.s;
        else if (c.first == "quality") quality = c.second.s;
        else if (c.first == "target") target = c.second.s;
        else if (c.first == "root") root = c.second.s;
        else if (c.first == "exposure_ms" && c.second.kind == Value::Real) exposure = c.second.r;
        else if (c.first == "gain" && c.second.kind == Value::Real) gain = c.second.r;
    }
    if (run.empty() || path.empty() || root.empty()) return "";
    std::vector<double> scores;
    if (!quality.empty()) scores = ParseQualityScores(samples::ReadText(quality));
    if (scores.empty()) return "SELECT 1;";
    const samples::Made m = samples::MakeSamples(run, path, scores, target, exposure, gain, root);
    if (!m.ran) return "SELECT 1;";
    const std::string sql = SampleRowsSql(run, m);
    return sql.empty() ? "SELECT 1;" : sql;
}

} // namespace raduk::core::telemetry
