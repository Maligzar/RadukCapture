#pragma once
// ============================================================
// TierMover.h -- Phase 183.7: recordings from the fast tier to the slow
// tier, verified, with the owner's retention choice
//
// 2026-11-22: a 1280x960 16-bit run at 114 fps (about 280 MB/s) went
// straight to StarMachine's slower S: drive, filled the 9.6 GB write
// buffer and dropped frames. Capture must write to the fast drive. But
// a night of runs is several hundred GB, more than the fast drive holds,
// so the recordings have to move to the big, slow drive afterwards, and
// nothing may be lost on the way.
//
// Two tiers, never two letters: the fast tier is the capture folder,
// the slow tier is a folder the owner names (rig.ini ArchiveFolder). No
// drive letter is written here (phase 149's rule).
//
// The rules, in order of importance:
//
//   1. The source is freed only after the copy is verified: same size,
//      same 64-bit hash read back from both files, and for a SER the
//      same frame count. A file already on the slow tier that differs is
//      a conflict: it is reported and left alone, never overwritten.
//   2. The disk belongs to the recording. `Hooks::paused` is asked
//      between every chunk; true stops the pass at once (the caller
//      answers true while REC is armed or the write buffer is draining).
//      A plain copy resumes from its .part file on the next pass.
//   3. Retention is the owner's (2026-12-05): keep every raw frame, or
//      keep the best N% of a SER plus a 16-bit stack of them. Best N%
//      ranks frames with phase 74's own score (StackReplay.h). A SER it
//      cannot rank (too short, under 80% of frames with a planet found,
//      or no clear disc in the best frame: a cloud-out) is kept whole, and the
//      ledger says why. A trimmed SER is named <stem>_best<N>.ser so it
//      is never mistaken for the whole run.
//   4. Every action is a line in <slow>/RadukCapture-mover-ledger.csv.
//
// Not done here: whether a file is still being written. The caller
// pauses while recording, and files younger than Config::minAgeSec are
// left for a later pass.
//
// Limitation (inferred, not measured): the read-back that verifies the
// copy may be served from the OS file cache rather than the slow drive's
// platters or flash. It proves the bytes the OS accepted; a drive that
// loses data after accepting it would not be caught.
//
// Pure C++20, no Windows: tests/tier_mover.cpp. Also runs as
// RadukCapture.exe --tool tier_move <fast> <slow> [--keep ...] [--dry-run].
// ============================================================

#include "DiskBudget.h"
#include "LiveStack.h"
#include "SerReader.h"
#include "StackReplay.h"

#include <algorithm>
#include <cctype>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace raduk::core::tiermover {

namespace fs = std::filesystem;

// ── Retention ───────────────────────────────────────────────

enum class Keep { All, BestPercent };

struct Policy {
    Keep   keep = Keep::All;       // default until the owner chooses
    double percent = 25.0;         // for BestPercent, 1..90
};

// "all" | "best 25" | "best:25" | "best25%" | "best 12.5%". False (and p
// unchanged) for anything else, so a typo keeps everything.
inline bool ParsePolicy(const std::string& text, Policy& p) {
    std::string s;
    for (char c : text) if (c != ' ' && c != '\t' && c != ':' && c != '%' && c != '=') s += (char)std::tolower((unsigned char)c);
    if (s == "all" || s == "keepall" || s.empty()) { p.keep = Keep::All; return true; }
    if (s.rfind("best", 0) == 0) {
        const std::string n = s.substr(4);
        if (n.empty()) return false;
        char* end = nullptr;
        const double v = std::strtod(n.c_str(), &end);
        if (!end || *end != '\0' || !(v >= 1.0 && v <= 90.0)) return false;
        p.keep = Keep::BestPercent; p.percent = v;
        return true;
    }
    return false;
}

// "25" or "12.5", for file names and text.
inline std::string PercentText(double v) {
    char b[32];
    if (std::fabs(v - std::round(v)) < 1e-9) std::snprintf(b, sizeof b, "%d", (int)std::lround(v));
    else std::snprintf(b, sizeof b, "%.1f", v);
    return b;
}

inline std::string PolicyText(const Policy& p) {
    return p.keep == Keep::All ? std::string("keep every raw frame")
                               : "keep the best " + PercentText(p.percent) + "% plus a stack";
}

// ── Hash: 64-bit, streaming, any chunk sizes ────────────────

class Hasher {
public:
    void Add(const uint8_t* p, size_t n) {
        while (n > 0 && m_n > 0) { m_buf[m_n++] = *p++; --n; if (m_n == 8) { Word(Load(m_buf)); m_n = 0; } }
        while (n >= 8) { Word(Load(p)); p += 8; n -= 8; }
        while (n > 0) { m_buf[m_n++] = *p++; --n; }
    }
    void Count(uint64_t n) { m_len += n; }
    uint64_t Final() const {
        uint64_t h = m_h;
        uint64_t t = 0;
        for (int i = 0; i < m_n; ++i) t |= (uint64_t)m_buf[i] << (8 * i);
        h ^= Mix(t ^ (uint64_t)m_n);
        h ^= m_len;
        h ^= h >> 33; h *= 0xff51afd7ed558ccdULL; h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ULL; h ^= h >> 33;
        return h;
    }
private:
    static uint64_t Load(const uint8_t* p) {
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v |= (uint64_t)p[i] << (8 * i);
        return v;
    }
    static uint64_t Mix(uint64_t w) {
        w *= 0x87c37b91114253d5ULL; w = (w << 31) | (w >> 33); w *= 0x4cf5ad432745937fULL;
        return w;
    }
    void Word(uint64_t w) {
        m_h ^= Mix(w);
        m_h = ((m_h << 27) | (m_h >> 37)) * 5 + 0x52dce729;
    }
    uint64_t m_h = 0x9E3779B97F4A7C15ULL;
    uint64_t m_len = 0;
    uint8_t  m_buf[8] = {};
    int      m_n = 0;
};

inline std::string HexOf(uint64_t h) {
    char b[24];
    std::snprintf(b, sizeof b, "%016llx", (unsigned long long)h);
    return b;
}

// ── Configuration and results ───────────────────────────────

struct Config {
    std::string fastRoot;           // the capture folder
    std::string slowRoot;           // the archive folder
    Policy  policy;
    int     minAgeSec = 120;        // younger files wait for a later pass
    size_t  chunkBytes = 8u << 20;  // between pause checks
    bool    dryRun = false;
    double  minRankedShare = 0.80;  // below this share of frames ranked, keep whole
    int64_t minFramesToTrim = 50;
    uint64_t slowReserveBytes = 1ull << 30;   // never fill the slow tier past this
};

struct Hooks {
    std::function<bool()> paused;                       // true = stop now
    std::function<void(const std::string&)> log;
};

enum class Outcome {
    Moved,          // copied, verified, source freed
    Trimmed,        // best N% + stack written, verified, raw freed
    AlreadyThere,   // identical copy was on the slow tier; source freed
    NotFreed,       // copy verified, but the source could not be removed
    Paused,
    Young,
    Conflict,       // a different file is already at the destination
    Failed,
    WouldMove,      // dry run
    WouldTrim,      // dry run
};

inline const char* OutcomeName(Outcome o) {
    switch (o) {
        case Outcome::Moved:        return "moved";
        case Outcome::Trimmed:      return "trimmed";
        case Outcome::AlreadyThere: return "already-there";
        case Outcome::NotFreed:     return "copied-not-freed";
        case Outcome::Paused:       return "paused";
        case Outcome::Young:        return "too-new";
        case Outcome::Conflict:     return "conflict";
        case Outcome::Failed:       return "failed";
        case Outcome::WouldMove:    return "would-move";
        case Outcome::WouldTrim:    return "would-trim";
    }
    return "?";
}

struct FileResult {
    std::string src, dst, stack;
    Outcome  outcome = Outcome::Failed;
    uint64_t bytesIn = 0, bytesOut = 0;
    int64_t  framesIn = 0, framesKept = 0;
    std::string hash;
    std::string note;
};

struct PassResult {
    bool ok = false;                // false: the pass refused to start
    std::string error;
    bool paused = false;
    std::vector<FileResult> files;
    uint64_t freedBytes = 0;
    int moved = 0, trimmed = 0, failed = 0, conflicts = 0, waiting = 0;
};

// ── Helpers ─────────────────────────────────────────────────

namespace detail {

inline std::string Lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

inline bool Inside(const fs::path& child, const fs::path& parent) {
    auto c = child.lexically_normal(), p = parent.lexically_normal();
    auto ci = c.begin(), pi = p.begin();
    for (; pi != p.end(); ++pi, ++ci) {
        if (pi->empty()) continue;                 // trailing separator
        if (ci == c.end() || Lower(ci->string()) != Lower(pi->string())) return false;
    }
    return true;
}

inline std::string UtcNow() {
    std::time_t t = std::time(nullptr);
    std::tm g{};
#ifdef _WIN32
    gmtime_s(&g, &t);
#else
    gmtime_r(&t, &g);
#endif
    char b[32];
    std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%SZ", &g);
    return b;
}

inline std::string Csv(const std::string& s) {
    if (s.find_first_of(",\"\n") == std::string::npos) return s;
    std::string o = "\"";
    for (char c : s) { if (c == '"') o += '"'; o += c; }
    return o + "\"";
}

enum class Io { Ok, Paused, Error };

inline bool Paused(const Hooks& h) { return h.paused && h.paused(); }

// Hash a whole file, pausing between chunks.
inline Io HashFile(const std::string& path, size_t chunk, const Hooks& hk, uint64_t& out, uint64_t& bytes) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return Io::Error;
    std::vector<uint8_t> buf(chunk);
    Hasher h;
    bytes = 0;
    for (;;) {
        if (Paused(hk)) { std::fclose(f); return Io::Paused; }
        const size_t n = std::fread(buf.data(), 1, buf.size(), f);
        if (n > 0) { h.Add(buf.data(), n); h.Count(n); bytes += n; }
        if (n < buf.size()) break;
    }
    const bool err = std::ferror(f) != 0;
    std::fclose(f);
    if (err) return Io::Error;
    out = h.Final();
    return Io::Ok;
}

// Append src's bytes from `part`'s current length to its end.
inline Io CopyResume(const std::string& src, const std::string& part, size_t chunk, const Hooks& hk) {
    std::error_code ec;
    uint64_t have = fs::exists(part, ec) ? (uint64_t)fs::file_size(part, ec) : 0;
    const uint64_t total = (uint64_t)fs::file_size(src, ec);
    if (ec) return Io::Error;
    if (have > total) { fs::remove(part, ec); have = 0; }
    FILE* in = std::fopen(src.c_str(), "rb");
    if (!in) return Io::Error;
    FILE* out = std::fopen(part.c_str(), have ? "ab" : "wb");
    if (!out) { std::fclose(in); return Io::Error; }
    if (ser::detail::Seek(in, (int64_t)have) != 0) { std::fclose(in); std::fclose(out); return Io::Error; }
    std::vector<uint8_t> buf(chunk);
    Io r = Io::Ok;
    for (;;) {
        if (Paused(hk)) { r = Io::Paused; break; }
        const size_t n = std::fread(buf.data(), 1, buf.size(), in);
        if (n > 0 && std::fwrite(buf.data(), 1, n, out) != n) { r = Io::Error; break; }
        if (n < buf.size()) { if (std::ferror(in)) r = Io::Error; break; }
    }
    std::fclose(in);
    if (std::fclose(out) != 0 && r == Io::Ok) r = Io::Error;
    return r;
}

inline bool SerFrames(const std::string& path, int64_t& frames, bool& stamps) {
    ser::Reader rd;
    if (!rd.Open(path)) return false;
    frames = rd.GetInfo().frames;
    stamps = rd.GetInfo().hasTimestamps;
    return true;
}

inline void PutI32(uint8_t* p, int32_t v) { for (int i = 0; i < 4; ++i) p[i] = (uint8_t)((uint32_t)v >> (8 * i)); }
inline void PutI64(uint8_t* p, int64_t v) { for (int i = 0; i < 8; ++i) p[i] = (uint8_t)((uint64_t)v >> (8 * i)); }

// One raw frame as float RGB for the archive stack: the superpixel grid
// for Bayer (as the live stack), full size grey for mono and RGB.
inline void ToStackRgb(const uint8_t* raw, const ser::Info& in, std::vector<uint16_t>& tmp,
                       std::vector<float>& out, int& sw, int& sh, float& scale) {
    ser::ToPlane16(raw, in, tmp);
    if (in.IsBayer()) {
        int rx = 0, ry = 0;
        switch (in.colorId) {
            case ser::BAYER_GRBG: rx = 1; ry = 0; break;
            case ser::BAYER_GBRG: rx = 0; ry = 1; break;
            case ser::BAYER_BGGR: rx = 1; ry = 1; break;
            default: break;
        }
        livestack::SuperFromBayer16(tmp.data(), in.width, in.height, rx, ry, out);
        sw = in.width / 2; sh = in.height / 2; scale = 0.5f;
        return;
    }
    sw = in.width; sh = in.height; scale = 1.0f;
    out.resize((size_t)sw * sh * 3);
    for (size_t i = 0; i < (size_t)sw * sh; ++i) out[i * 3] = out[i * 3 + 1] = out[i * 3 + 2] = (float)tmp[i];
}

// Is there a target at all? Phase 74's centroid finds a "planet" in pure
// noise (its peak test is a fixed level), so a cloud-out would be ranked
// and trimmed. This asks the best frame for a real disc: the bright end
// (99.5th percentile of green) must stand 8 noise sigmas above the sky
// (10th percentile). Noise sigma from the median absolute difference of
// neighbouring superpixels, which a small disc barely moves. Pure noise
// reaches about 4 sigma; the synthetic planet about 30.
inline bool HasTarget(const std::vector<uint8_t>& rgb, int w, int h, double* sigmasOut = nullptr) {
    const int sw = w / 2, sh = h / 2;
    if (rgb.size() != (size_t)w * h * 3 || sw < 8 || sh < 8) return false;
    auto G = [&](int i, int j) { return (int)rgb[((size_t)(2 * j) * w + (size_t)(2 * i)) * 3 + 1]; };
    uint32_t hist[256] = {}, dh[256] = {};
    uint32_t n = 0, nd = 0;
    for (int j = 0; j < sh; ++j)
        for (int i = 0; i < sw; ++i) {
            const int g = G(i, j);
            ++hist[g]; ++n;
            if (i + 1 < sw) { ++dh[std::abs(G(i + 1, j) - g)]; ++nd; }
        }
    auto pct = [](const uint32_t* hh, uint32_t total, double f) {
        const uint32_t want = (uint32_t)(f * total);
        uint32_t acc = 0;
        for (int b = 0; b < 256; ++b) { acc += hh[b]; if (acc >= want) return b; }
        return 255;
    };
    const double bg = pct(hist, n, 0.10), pk = pct(hist, n, 0.995);
    // Median |difference| of two normal samples is 0.954 sigma.
    const double sigma = (std::max)(0.5, pct(dh, nd, 0.5) / 0.954);
    const double sig = (pk - bg) / sigma;
    if (sigmasOut) *sigmasOut = sig;
    return sig >= 8.0 && pk - bg >= 16.0;
}

inline bool WriteAll(const std::string& path, const std::vector<uint8_t>& bytes) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    return std::fclose(f) == 0 && ok;
}

inline bool ReadAll(const std::string& path, std::vector<uint8_t>& bytes) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    bytes.clear();
    uint8_t buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) bytes.insert(bytes.end(), buf, buf + n);
    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

} // namespace detail

// ── The ledger ──────────────────────────────────────────────

inline std::string LedgerPath(const std::string& slowRoot) {
    return (fs::path(slowRoot) / "RadukCapture-mover-ledger.csv").string();
}

inline void AppendLedger(const std::string& slowRoot, const FileResult& r) {
    const std::string path = LedgerPath(slowRoot);
    std::error_code ec;
    const bool fresh = !fs::exists(path, ec);
    FILE* f = std::fopen(path.c_str(), "ab");
    if (!f) return;
    if (fresh) std::fputs("time_utc,action,source,destination,stack,bytes_in,bytes_out,frames_in,frames_kept,hash,note\n", f);
    std::fprintf(f, "%s,%s,%s,%s,%s,%llu,%llu,%lld,%lld,%s,%s\n", detail::UtcNow().c_str(), OutcomeName(r.outcome),
                 detail::Csv(r.src).c_str(), detail::Csv(r.dst).c_str(), detail::Csv(r.stack).c_str(),
                 (unsigned long long)r.bytesIn, (unsigned long long)r.bytesOut,
                 (long long)r.framesIn, (long long)r.framesKept, r.hash.c_str(), detail::Csv(r.note).c_str());
    std::fclose(f);
}

// ── One file, kept whole ────────────────────────────────────

inline FileResult MoveWhole(const Config& cfg, const Hooks& hk, const std::string& src, const std::string& dst,
                            const std::string& why = "") {
    FileResult r;
    r.src = src; r.dst = dst; r.note = why;
    std::error_code ec;
    r.bytesIn = (uint64_t)fs::file_size(src, ec);
    if (ec) { r.outcome = Outcome::Failed; r.note = "cannot read the source size"; return r; }
    const bool isSer = detail::Lower(fs::path(src).extension().string()) == ".ser";
    if (cfg.dryRun) { r.outcome = Outcome::WouldMove; return r; }

    if (fs::exists(dst, ec)) {
        uint64_t hs = 0, hd = 0, bs = 0, bd = 0;
        const auto a = detail::HashFile(src, cfg.chunkBytes, hk, hs, bs);
        if (a == detail::Io::Paused) { r.outcome = Outcome::Paused; return r; }
        const auto b = a == detail::Io::Ok ? detail::HashFile(dst, cfg.chunkBytes, hk, hd, bd) : detail::Io::Error;
        if (b == detail::Io::Paused) { r.outcome = Outcome::Paused; return r; }
        if (a == detail::Io::Ok && b == detail::Io::Ok && bs == bd && hs == hd) {
            r.hash = HexOf(hs);
            r.bytesOut = bd;
            if (fs::remove(src, ec) && !ec) { r.outcome = Outcome::AlreadyThere; }
            else { r.outcome = Outcome::NotFreed; r.note = "an identical copy is on the slow tier; the original could not be removed"; }
            return r;
        }
        r.outcome = Outcome::Conflict;
        r.note = "a different file already has this name on the slow tier; both left alone";
        return r;
    }

    const auto space = fs::space(fs::path(cfg.slowRoot), ec);
    if (!ec && space.available < r.bytesIn + cfg.slowReserveBytes) {
        r.outcome = Outcome::Failed; r.note = "the slow tier is too full for this file"; return r;
    }
    fs::create_directories(fs::path(dst).parent_path(), ec);
    const std::string part = dst + ".part";
    const auto c = detail::CopyResume(src, part, cfg.chunkBytes, hk);
    if (c == detail::Io::Paused) { r.outcome = Outcome::Paused; r.note = "copy paused; resumes from the .part file"; return r; }
    if (c == detail::Io::Error) { r.outcome = Outcome::Failed; r.note = "copy failed"; return r; }

    uint64_t hs = 0, hd = 0, bs = 0, bd = 0;
    const auto a = detail::HashFile(src, cfg.chunkBytes, hk, hs, bs);
    if (a == detail::Io::Paused) { r.outcome = Outcome::Paused; r.note = "verify paused"; return r; }
    const auto b = a == detail::Io::Ok ? detail::HashFile(part, cfg.chunkBytes, hk, hd, bd) : detail::Io::Error;
    if (b == detail::Io::Paused) { r.outcome = Outcome::Paused; r.note = "verify paused"; return r; }
    if (a != detail::Io::Ok || b != detail::Io::Ok || bs != bd || hs != hd) {
        fs::remove(part, ec);
        r.outcome = Outcome::Failed; r.note = "verify failed: the copy differs; copy removed, original kept";
        return r;
    }
    if (isSer) {
        int64_t fa = 0, fb = 0; bool sa = false, sb = false;
        const bool oka = detail::SerFrames(src, fa, sa), okb = detail::SerFrames(part, fb, sb);
        if (oka != okb || (oka && (fa != fb || sa != sb))) {
            fs::remove(part, ec);
            r.outcome = Outcome::Failed; r.note = "verify failed: SER frame count or trailer differs";
            return r;
        }
        r.framesIn = r.framesKept = fa;
    }
    fs::rename(part, dst, ec);
    if (ec) { r.outcome = Outcome::Failed; r.note = "could not rename the verified copy"; return r; }
    r.hash = HexOf(hs);
    r.bytesOut = bd;
    if (fs::remove(src, ec) && !ec) r.outcome = Outcome::Moved;
    else { r.outcome = Outcome::NotFreed; r.note = "copy verified; the original could not be removed (in use?)"; }
    return r;
}

// ── One SER, best N% plus a stack ───────────────────────────

inline FileResult TrimSer(const Config& cfg, const Hooks& hk, const std::string& src, const std::string& dstWhole) {
    namespace sr = stackreplay;
    std::error_code ec;
    ser::Reader rd;
    if (!rd.Open(src)) return MoveWhole(cfg, hk, src, dstWhole, "not a readable SER, kept whole");
    const ser::Info in = rd.GetInfo();
    if (in.frames < cfg.minFramesToTrim) {
        rd.Close();   // Windows will not delete a file that is open
        return MoveWhole(cfg, hk, src, dstWhole, "too few frames to rank, kept whole");
    }

    const std::string pct = PercentText(cfg.policy.percent);
    fs::path base = fs::path(dstWhole);
    const std::string stem = base.stem().string();
    const std::string dst   = (base.parent_path() / (stem + "_best" + pct + ".ser")).string();
    const std::string stack = (base.parent_path() / (stem + "_best" + pct + "_stack.fits")).string();

    FileResult r;
    r.src = src; r.dst = dst; r.stack = stack;
    r.bytesIn = (uint64_t)in.fileBytes;
    r.framesIn = in.frames;
    if (cfg.dryRun) { r.outcome = Outcome::WouldTrim; return r; }
    if (fs::exists(dst, ec) || fs::exists(stack, ec)) {
        r.outcome = Outcome::Conflict; r.note = "a trimmed copy already has this name on the slow tier; both left alone";
        return r;
    }

    // Rank with phase 74's score.
    sr::Options so;
    so.depth = 1;
    so.percent = cfg.policy.percent;
    so.stop = [&] { return detail::Paused(hk); };
    const sr::Result ranked = sr::Run(src, so);
    if (!ranked.ok && ranked.error == "stopped") { r.outcome = Outcome::Paused; r.note = "ranking paused"; return r; }
    if (!ranked.ok) { rd.Close(); return MoveWhole(cfg, hk, src, dstWhole, "could not rank (" + ranked.error + "), kept whole"); }
    const double share = in.frames > 0 ? (double)ranked.scored / (double)in.frames : 0.0;
    if (share < cfg.minRankedShare) {
        char b[160];
        std::snprintf(b, sizeof b, "only %.0f%% of frames had a planet to rank, kept whole", share * 100.0);
        rd.Close();
        return MoveWhole(cfg, hk, src, dstWhole, b);
    }
    double sig = 0.0;
    if (!detail::HasTarget(ranked.bestRgb, ranked.width, ranked.height, &sig)) {
        char b[160];
        std::snprintf(b, sizeof b, "no clear target in the best frame (%.1f noise sigmas), kept whole", sig);
        rd.Close();
        return MoveWhole(cfg, hk, src, dstWhole, b);
    }
    std::vector<const sr::FrameRow*> cand;
    for (const auto& row : ranked.rows) if (row.found) cand.push_back(&row);
    std::stable_sort(cand.begin(), cand.end(), [](const sr::FrameRow* a, const sr::FrameRow* b) { return a->score > b->score; });
    const size_t want = (std::max)((size_t)1, (size_t)std::lround(cfg.policy.percent / 100.0 * (double)cand.size()));
    cand.resize((std::min)(want, cand.size()));
    const sr::FrameRow best = *cand.front();
    std::vector<const sr::FrameRow*> keep = cand;
    std::sort(keep.begin(), keep.end(), [](const sr::FrameRow* a, const sr::FrameRow* b) { return a->index < b->index; });

    const uint64_t outBytes = (uint64_t)ser::kHeaderBytes + keep.size() * (uint64_t)in.frameBytes +
                              (in.hasTimestamps ? keep.size() * 8ull : 0ull);
    const auto space = fs::space(fs::path(cfg.slowRoot), ec);
    if (!ec && space.available < outBytes + cfg.slowReserveBytes) {
        r.outcome = Outcome::Failed; r.note = "the slow tier is too full for this file"; return r;
    }
    fs::create_directories(fs::path(dst).parent_path(), ec);
    const std::string part = dst + ".part", stackPart = stack + ".part";
    auto abandon = [&](Outcome o, const std::string& why) {
        std::error_code e2;
        fs::remove(part, e2); fs::remove(stackPart, e2);
        r.outcome = o; r.note = why;
        return r;
    };

    // The trimmed SER: the source header with the new count, the kept
    // frames in recording order, their own timestamps.
    std::vector<uint8_t> hdr((size_t)ser::kHeaderBytes);
    {
        FILE* f = std::fopen(src.c_str(), "rb");
        if (!f || std::fread(hdr.data(), 1, hdr.size(), f) != hdr.size()) { if (f) std::fclose(f); return abandon(Outcome::Failed, "cannot read the SER header"); }
        std::fclose(f);
    }
    detail::PutI32(&hdr[38], (int32_t)keep.size());
    FILE* out = std::fopen(part.c_str(), "wb");
    if (!out) return abandon(Outcome::Failed, "cannot create the trimmed SER");
    Hasher hh;
    auto put = [&](const uint8_t* p, size_t n) { hh.Add(p, n); hh.Count(n); return std::fwrite(p, 1, n, out) == n; };
    bool okw = put(hdr.data(), hdr.size());
    std::vector<uint8_t> raw;
    for (size_t k = 0; okw && k < keep.size(); ++k) {
        if (detail::Paused(hk)) { std::fclose(out); return abandon(Outcome::Paused, "trim paused; starts again next pass"); }
        okw = rd.ReadFrame(keep[k]->index, raw) && put(raw.data(), raw.size());
    }
    if (okw && in.hasTimestamps) {
        uint8_t t[8];
        for (size_t k = 0; okw && k < keep.size(); ++k) { detail::PutI64(t, rd.Timestamp(keep[k]->index)); okw = put(t, 8); }
    }
    if (std::fclose(out) != 0) okw = false;
    if (!okw) return abandon(Outcome::Failed, "writing the trimmed SER failed");

    // The stack: the kept frames, registered on the best frame's centroid
    // with a sub-pixel cubic shift, averaged at 16 bits. Unsharpened, so
    // it is data, not a picture somebody already processed.
    std::vector<uint16_t> tmp;
    std::vector<float> img, shifted, scratch;
    std::vector<double> sum;
    int sw = 0, sh = 0, used = 0;
    float scale = 1.0f;
    for (const sr::FrameRow* row : cand) {
        if (detail::Paused(hk)) return abandon(Outcome::Paused, "stack paused; starts again next pass");
        const float dx = best.cx - row->cx, dy = best.cy - row->cy;
        if (std::fabs(dx) > in.width / 4.0f || std::fabs(dy) > in.height / 4.0f) continue;   // a failed find
        if (!rd.ReadFrame(row->index, raw)) continue;
        detail::ToStackRgb(raw.data(), rd.GetInfo(), tmp, img, sw, sh, scale);
        shifted.resize(img.size()); scratch.resize(img.size());
        livestack::ShiftCubic(img.data(), shifted.data(), scratch.data(), sw, sh, dx * scale, dy * scale);
        if (sum.empty()) sum.assign(img.size(), 0.0);
        for (size_t q = 0; q < img.size(); ++q) sum[q] += shifted[q];
        ++used;
    }
    std::vector<uint8_t> fits;
    if (used > 0) {
        std::vector<float> mean(sum.size());
        for (size_t q = 0; q < sum.size(); ++q) mean[q] = (float)(sum[q] / used);
        std::vector<uint16_t> m16;
        livestack::To16(mean, m16);
        const std::string type = "best-" + pct + "%";
        fits = livestack::RgbFits16(m16, sw, sh, used, false, type.c_str());
        if (!detail::WriteAll(stackPart, fits)) return abandon(Outcome::Failed, "writing the stack failed");
    }

    // Verify: the trimmed SER read back frame by frame against the source,
    // and the stack read back byte for byte.
    {
        ser::Reader chk;
        if (!chk.Open(part)) return abandon(Outcome::Failed, "verify failed: the trimmed SER does not open");
        const ser::Info& ci = chk.GetInfo();
        if (ci.frames != (int64_t)keep.size() || ci.hasTimestamps != in.hasTimestamps || ci.frameBytes != in.frameBytes)
            return abandon(Outcome::Failed, "verify failed: trimmed SER frame count or trailer");
        std::vector<uint8_t> a, b;
        for (size_t k = 0; k < keep.size(); ++k) {
            if (detail::Paused(hk)) { chk.Close(); return abandon(Outcome::Paused, "verify paused; starts again next pass"); }
            if (!rd.ReadFrame(keep[k]->index, a) || !chk.ReadFrame((int64_t)k, b) || a != b ||
                (in.hasTimestamps && chk.Timestamp((int64_t)k) != rd.Timestamp(keep[k]->index))) {
                chk.Close();
                return abandon(Outcome::Failed, "verify failed: a kept frame differs");
            }
        }
        chk.Close();
        uint64_t hd = 0, bd = 0;
        const auto v = detail::HashFile(part, cfg.chunkBytes, hk, hd, bd);
        if (v == detail::Io::Paused) return abandon(Outcome::Paused, "verify paused; starts again next pass");
        if (v != detail::Io::Ok || hd != hh.Final() || bd != outBytes)
            return abandon(Outcome::Failed, "verify failed: trimmed SER bytes");
        r.hash = HexOf(hd);
        r.bytesOut = bd;
    }
    if (!fits.empty()) {
        std::vector<uint8_t> back;
        if (!detail::ReadAll(stackPart, back) || back != fits) return abandon(Outcome::Failed, "verify failed: stack bytes");
    } else {
        r.stack.clear();
    }
    rd.Close();

    fs::rename(part, dst, ec);
    if (ec) return abandon(Outcome::Failed, "could not rename the verified trimmed SER");
    if (!fits.empty()) {
        fs::rename(stackPart, stack, ec);
        if (ec) { fs::remove(dst, ec); return abandon(Outcome::Failed, "could not rename the verified stack"); }
    }
    r.framesKept = (int64_t)keep.size();
    char b[160];
    std::snprintf(b, sizeof b, "best %s%% of %lld ranked frames; stack of %d", pct.c_str(), (long long)ranked.scored, used);
    r.note = b;
    if (fs::remove(src, ec) && !ec) r.outcome = Outcome::Trimmed;
    else { r.outcome = Outcome::NotFreed; r.note += "; the original could not be removed (in use?)"; }
    return r;
}

// ── A pass over the fast tier ───────────────────────────────

// What a capture writes: recordings and pictures.
inline bool IsRecordingFile(const std::string& name) {
    const std::string ext = detail::Lower(fs::path(name).extension().string());
    static const char* kExt[] = {".ser", ".fit", ".fits", ".fts", ".avi", ".tif", ".tiff",
                                 ".png", ".jpg", ".jpeg", ".ppm"};
    for (const char* e : kExt) if (ext == e) return true;
    return false;
}

// Folders another part of the app manages as a whole: the moon map keeps
// its project file and section pictures in MoonMap_<name>, and moving
// half of one would break it.
inline bool IsOwnedFolder(const std::string& lowerName) {
    return lowerName.rfind("moonmap_", 0) == 0;
}


// Both folders on one drive letter: moving gains no space. The app and
// the tool refuse this before starting; RunPass itself does not, so the
// tests can run in one temporary folder (CI has one drive).
inline bool SameDrive(const std::string& fast, const std::string& slow) {
    const std::string vf = VolumeOf(fast), vs = VolumeOf(slow);
    return !vf.empty() && vf == vs;
}

inline PassResult RunPass(const Config& cfg, const Hooks& hk) {
    PassResult pr;
    std::error_code ec;
    if (cfg.fastRoot.empty() || cfg.slowRoot.empty()) { pr.error = "no archive folder set"; return pr; }
    const fs::path fast(cfg.fastRoot), slow(cfg.slowRoot);
    if (!fs::is_directory(fast, ec)) { pr.error = "the capture folder does not exist"; return pr; }
    if (!fs::is_directory(slow, ec)) { pr.error = "the archive folder does not exist"; return pr; }
    if (detail::Inside(slow, fast) || detail::Inside(fast, slow)) {
        pr.error = "the archive folder and the capture folder must not contain each other";
        return pr;
    }
    pr.ok = true;

    struct Entry { fs::path p; fs::file_time_type t; };
    std::vector<Entry> all, list;
    for (auto it = fs::recursive_directory_iterator(fast, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        const std::string name = detail::Lower(it->path().filename().string());
        if (it->is_directory(e2)) {
            if (IsOwnedFolder(name)) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(e2)) continue;
        if (name.size() > 5 && name.compare(name.size() - 5, 5, ".part") == 0) continue;
        all.push_back({it->path(), it->last_write_time(e2)});
    }
    // Recordings and pictures move; so do files named after one in the
    // same folder (its _quality.txt, .replay.csv, _stack.png). Anything
    // else (autorun logs, daily detection logs) stays where the app
    // keeps appending to it.
    std::vector<std::string> stems;
    for (const Entry& e : all)
        if (IsRecordingFile(e.p.filename().string()))
            stems.push_back(detail::Lower((e.p.parent_path() / e.p.stem()).string()));
    for (const Entry& e : all) {
        bool take = IsRecordingFile(e.p.filename().string());
        if (!take) {
            const std::string full = detail::Lower(e.p.string());
            for (const std::string& st : stems)
                if (full.size() > st.size() && full.compare(0, st.size(), st) == 0 &&
                    (full[st.size()] == '_' || full[st.size()] == '.' || full[st.size()] == '-')) { take = true; break; }
        }
        if (take) list.push_back(e);
    }
    std::sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) { return a.t < b.t; });   // oldest first

    const auto now = fs::file_time_type::clock::now();
    for (const Entry& e : list) {
        if (detail::Paused(hk)) { pr.paused = true; break; }
        const fs::path rel = e.p.lexically_relative(fast);
        const std::string src = e.p.string(), dst = (slow / rel).string();
        FileResult r;
        if (now - e.t < std::chrono::seconds(cfg.minAgeSec)) {
            r.src = src; r.dst = dst; r.outcome = Outcome::Young;
        } else if (cfg.policy.keep == Keep::BestPercent && detail::Lower(e.p.extension().string()) == ".ser") {
            r = TrimSer(cfg, hk, src, dst);
        } else {
            r = MoveWhole(cfg, hk, src, dst);
        }
        switch (r.outcome) {
            case Outcome::Moved: case Outcome::AlreadyThere: ++pr.moved; pr.freedBytes += r.bytesIn; break;
            case Outcome::Trimmed: ++pr.trimmed; pr.freedBytes += r.bytesIn; break;
            case Outcome::Conflict: ++pr.conflicts; break;
            case Outcome::Failed: case Outcome::NotFreed: ++pr.failed; break;
            case Outcome::Young: ++pr.waiting; break;
            default: break;
        }
        const bool logIt = r.outcome != Outcome::Young && r.outcome != Outcome::Paused;
        if (logIt && !cfg.dryRun) AppendLedger(cfg.slowRoot, r);
        if (hk.log && r.outcome != Outcome::Young) {
            std::string line = std::string(OutcomeName(r.outcome)) + ": " + src;
            if (!r.note.empty()) line += " (" + r.note + ")";
            hk.log(line);
        }
        pr.files.push_back(std::move(r));
        if (pr.files.back().outcome == Outcome::Paused) { pr.paused = true; break; }
        if (pr.files.back().outcome == Outcome::Failed &&
            pr.files.back().note.find("too full") != std::string::npos) break;   // nothing else fits either
    }
    return pr;
}

inline std::string Summary(const PassResult& pr) {
    if (!pr.ok) return "archive mover: " + pr.error;
    char b[256];
    std::snprintf(b, sizeof b, "archive mover: %d moved, %d trimmed, %.1f GB freed, %d waiting, %d conflicts, %d failed%s",
                  pr.moved, pr.trimmed, (double)pr.freedBytes / 1e9, pr.waiting, pr.conflicts, pr.failed,
                  pr.paused ? " (paused for a recording)" : "");
    return b;
}

// ── The background worker the app runs ─────────────────────
//
// One thread. Every `periodSec` (or at Kick) it runs a pass unless the
// app has said it is busy; SetBusy(true) also stops a pass in progress
// within one chunk. Notes come back through DrainNotes for the UI
// thread to log, because the app's Log is main-thread only.
class Worker {
public:
    ~Worker() { Stop(); }

    void Start(const Config& base, int periodSec = 60) {
        Stop();
        {
            std::lock_guard<std::mutex> l(m_mx);
            m_cfg = base;
            m_period = (std::max)(1, periodSec);
            m_quit = false;
        }
        m_thread = std::thread([this] { Loop(); });
    }
    void Stop() {
        {
            std::lock_guard<std::mutex> l(m_mx);
            m_quit = true;
        }
        m_cv.notify_all();
        if (m_thread.joinable()) m_thread.join();
    }
    bool Running() const { return m_thread.joinable(); }

    // The capture folder can change while the app runs.
    void SetFastRoot(const std::string& p) {
        std::lock_guard<std::mutex> l(m_mx);
        m_cfg.fastRoot = p;
    }
    void SetBusy(bool b) {
        const bool was = m_busy.exchange(b);
        if (was && !b) Kick();   // free again: look now
    }
    bool Busy() const { return m_busy.load(); }
    void Kick() { { std::lock_guard<std::mutex> l(m_mx); m_kick = true; } m_cv.notify_all(); }

    void DrainNotes(std::vector<std::string>& out) {
        std::lock_guard<std::mutex> l(m_mx);
        out.insert(out.end(), m_notes.begin(), m_notes.end());
        m_notes.clear();
    }
    int Passes() const { return m_passes.load(); }
    bool Moving() const { return m_inPass.load(); }

private:
    void Note(const std::string& s) {
        std::lock_guard<std::mutex> l(m_mx);
        if (m_notes.size() < 500) m_notes.push_back(s);
    }
    void Loop() {
        std::string lastSummary;
        for (;;) {
            Config cfg;
            {
                std::unique_lock<std::mutex> l(m_mx);
                m_cv.wait_for(l, std::chrono::seconds(m_period), [this] { return m_quit || m_kick; });
                if (m_quit) return;
                m_kick = false;
                cfg = m_cfg;
            }
            if (m_busy.load()) continue;
            Hooks hk;
            hk.paused = [this] { return m_busy.load() || m_quit.load(); };
            hk.log = [this](const std::string& s) { Note(s); };
            m_inPass = true;
            const PassResult r = RunPass(cfg, hk);
            m_inPass = false;
            ++m_passes;
            // Say the summary when something happened or it changed, not
            // every minute of an idle night.
            const std::string sum = Summary(r);
            const bool acted = r.moved || r.trimmed || r.failed || r.conflicts || r.paused;
            if (acted || sum != lastSummary) Note(sum);
            lastSummary = sum;
        }
    }

    std::thread m_thread;
    std::mutex m_mx;
    std::condition_variable m_cv;
    Config m_cfg;
    int  m_period = 60;
    bool m_kick = false;
    std::atomic<bool> m_quit{false};
    std::atomic<bool> m_busy{false}, m_inPass{false};
    std::atomic<int>  m_passes{0};
    std::vector<std::string> m_notes;
};

} // namespace raduk::core::tiermover
