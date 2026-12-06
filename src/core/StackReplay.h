#pragma once
// ============================================================
// StackReplay.h -- Phase 183.0: a recording through the live stacker
//
// Phase 74's quick-look stacker has only ever run on live preview
// frames, and its constants are unverified (checklist item 6): does the best-15%
// stack visibly beat a single frame, is the threshold stable after the
// cold start, and how often does "planet jumped" fire under real
// seeing? A recording answers all three indoors, on any day.
//
// This replays a SER through the same QuickLookStacker, in the same
// order, with the same shifted-copy ring the preview uses
// (PreviewRenderer::RenderFrame), and measures the result with the same
// ScoreWindow. Every score here is the one the HUD would have shown.
//
// Beside the live replay it builds a GLOBAL stack: every frame scored
// first, the best PERCENT of the whole recording registered on the best
// frame's centroid and averaged. That is what a stacker can do once the
// recording is over (183.2's QUICK STACK) and the live one cannot, so
// the two numbers say how much ranking the whole run is worth.
//
// Frames go through the preview's own conversion: a superpixel debayer
// to 8-bit RGB, each 2x2 block four identical values, so the stacker sees
// exactly what it sees at the scope. The pattern comes from the SER
// header here, where the preview assumes RGGB.
//
// Pure, no Windows: tests/stack_replay.cpp. Run as
// RadukCapture.exe --tool stack_replay <file.ser>, or from TOOLS.
// ============================================================

#include "QuickLookStacker.h"
#include "SerReader.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace raduk::core::stackreplay {

struct Options {
    int     depth   = 10;      // the live ring: the preview's STACK 3, 5 or 10
    int64_t maxFrames = 0;     // 0 = the whole recording
    double  percent = 15.0;    // the global stack's share of the best frames
    // Phase 183.7: asked before each frame; true stops the run with
    // error "stopped" (the archive mover yields the disk to a recording).
    std::function<bool()> stop;
};

struct FrameRow {
    int64_t     index = 0;
    bool        found = false;      // a centroid, so a score
    float       score = 0.0f;
    float       cx = 0.0f, cy = 0.0f;
    bool        admitted = false;
    const char* reason = "";
    float       threshold = 0.0f;   // the gate after this frame, 0 while learning
    float       liveStack = 0.0f;   // the live stack's score after this frame, 0 if unchanged
};

struct Result {
    bool        ok = false;
    std::string error;
    int         width = 0, height = 0;
    int64_t     frames = 0, scored = 0, admitted = 0;
    float       bestSingle = 0.0f;   int64_t bestIndex = -1;
    float       medianSingle = 0.0f;
    float       livePeak = 0.0f;     int64_t livePeakAt = -1;
    float       liveFinal = 0.0f;
    float       global = 0.0f;       int globalCount = 0;
    float       thrFirstHalf = 0.0f, thrSecondHalf = 0.0f, thrSpread = 0.0f;
    std::map<std::string, int> reasons;
    std::vector<FrameRow> rows;
    std::vector<uint8_t>  bestRgb, liveRgb, globalRgb;   // width*height*3
};

// One stored frame as the preview's 8-bit superpixel RGB.
inline void ToPreviewRgb(const uint8_t* raw, const ser::Info& in, std::vector<uint8_t>& rgb) {
    const int w = in.width, h = in.height;
    rgb.assign((size_t)w * h * 3, 0);
    if (in.Planes() == 3) {
        const bool bgr = in.colorId == ser::BGR;
        const int shift = in.depth > 8 ? 16 - in.depth : 0;
        for (size_t i = 0; i < (size_t)w * h; ++i)
            for (int c = 0; c < 3; ++c) {
                const size_t s = i * 3 + (size_t)(bgr ? 2 - c : c);
                uint32_t v;
                if (in.BytesPerSample() == 1) v = raw[s];
                else {
                    const uint8_t* p = raw + s * 2;
                    const uint32_t x = in.swap16 ? (uint32_t)(p[1] | (p[0] << 8))
                                                 : (uint32_t)(p[0] | (p[1] << 8));
                    v = ((x << shift) & 0xFFFF) >> 8;
                }
                rgb[i * 3 + (size_t)c] = (uint8_t)v;
            }
        return;
    }
    std::vector<uint16_t> p;
    ser::ToPlane16(raw, in, p);
    if (!in.IsBayer()) {
        for (size_t i = 0; i < (size_t)w * h; ++i)
            rgb[i * 3] = rgb[i * 3 + 1] = rgb[i * 3 + 2] = (uint8_t)(p[i] >> 8);
        return;
    }
    // Where red sits in each 2x2 block; blue is diagonal from it.
    int rx = 0, ry = 0;
    switch (in.colorId) {
        case ser::BAYER_GRBG: rx = 1; ry = 0; break;
        case ser::BAYER_GBRG: rx = 0; ry = 1; break;
        case ser::BAYER_BGGR: rx = 1; ry = 1; break;
        default: break;
    }
    for (int y = 0; y + 1 < h; y += 2)
        for (int x = 0; x + 1 < w; x += 2) {
            auto at = [&](int dx, int dy) { return (uint32_t)p[(size_t)(y + dy) * w + (size_t)(x + dx)]; };
            const uint8_t r = (uint8_t)(at(rx, ry) >> 8);
            const uint8_t b = (uint8_t)(at(1 - rx, 1 - ry) >> 8);
            const uint8_t g = (uint8_t)(((at(1 - rx, ry) + at(rx, 1 - ry)) / 2) >> 8);
            for (int dy = 0; dy < 2; ++dy)
                for (int dx = 0; dx < 2; ++dx) {
                    uint8_t* d = &rgb[((size_t)(y + dy) * w + (size_t)(x + dx)) * 3];
                    d[0] = r; d[1] = g; d[2] = b;
                }
        }
}

// dst(x,y) = src(x-dx, y-dy), zero where nothing shifts in. The same
// rule as PreviewRenderer's ShiftCopyRGB, so the ring stacks alike.
inline void ShiftCopy(uint8_t* dst, const uint8_t* src, int w, int h, int dx, int dy) {
    const size_t rowBytes = (size_t)w * 3;
    std::fill(dst, dst + rowBytes * (size_t)h, (uint8_t)0);
    const int y0 = dy > 0 ? dy : 0, y1 = dy > 0 ? h : h + dy;
    const int x0 = dx > 0 ? dx : 0, x1 = dx > 0 ? w : w + dx;
    if (y1 <= y0 || x1 <= x0) return;
    const size_t span = (size_t)(x1 - x0) * 3;
    for (int y = y0; y < y1; ++y)
        std::copy(src + ((size_t)(y - dy) * w + (size_t)(x0 - dx)) * 3,
                  src + ((size_t)(y - dy) * w + (size_t)(x0 - dx)) * 3 + span,
                  dst + ((size_t)y * w + (size_t)x0) * 3);
}

inline float Median(std::vector<float> v) {
    if (v.empty()) return 0.0f;
    const size_t k = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + (long)k, v.end());
    return v[k];
}

inline Result Run(const std::string& path, const Options& opt = {}) {
    Result r;
    ser::Reader rd;
    if (!rd.Open(path)) { r.error = rd.GetInfo().error.empty() ? "cannot open " + path : rd.GetInfo().error; return r; }
    const ser::Info& in = rd.GetInfo();
    if (in.width < 16 || in.height < 16) { r.error = "frames too small to stack"; return r; }
    r.width = in.width; r.height = in.height;
    const int w = in.width, h = in.height;
    const size_t n3 = (size_t)w * h * 3;
    const int depth = std::clamp(opt.depth, 1, 64);
    r.frames = in.frames;
    if (opt.maxFrames > 0 && opt.maxFrames < r.frames) r.frames = opt.maxFrames;

    QuickLookStacker ql;
    std::vector<std::vector<uint8_t>> ring((size_t)depth, std::vector<uint8_t>(n3, 0));
    std::vector<uint32_t> accum(n3, 0);
    std::vector<uint8_t> raw, rgb, stack(n3, 0);
    int head = 0, filled = 0;
    std::vector<float> scores, thr;

    for (int64_t i = 0; i < r.frames; ++i) {
        if (opt.stop && opt.stop()) { r.error = "stopped"; return r; }
        if (!rd.ReadFrame(i, raw)) { r.error = "read failed at frame " + std::to_string(i); return r; }
        ToPreviewRgb(raw.data(), in, rgb);
        const QuickLookVerdict v = ql.Offer(rgb.data(), w, h);
        FrameRow row;
        row.index = i;
        row.found = ql.LastFound();
        row.cx = ql.LastCX(); row.cy = ql.LastCY();
        row.score = row.found ? v.score : 0.0f;
        row.admitted = v.admit;
        row.reason = v.reason;
        if (!ql.Learning()) { row.threshold = ql.Threshold(); thr.push_back(row.threshold); }
        if (row.found) {
            ++r.scored; scores.push_back(row.score);
            if (row.score > r.bestSingle) { r.bestSingle = row.score; r.bestIndex = i; r.bestRgb = rgb; }
        }
        if (!v.admit) {
            ++r.reasons[v.reason[0] ? v.reason : "not admitted"];
        } else {
            ++r.admitted;
            std::vector<uint8_t>& slot = ring[(size_t)head];
            if (filled >= depth) for (size_t k = 0; k < n3; ++k) accum[k] -= slot[k];
            ShiftCopy(slot.data(), rgb.data(), w, h, v.dx, v.dy);
            for (size_t k = 0; k < n3; ++k) accum[k] += slot[k];
            head = (head + 1) % depth;
            if (filled < depth) ++filled;
            for (size_t k = 0; k < n3; ++k) stack[k] = (uint8_t)(accum[k] / (uint32_t)filled);
            row.liveStack = QuickLookStacker::ScoreWindow(stack.data(), w, h, ql.RefX(), ql.RefY());
            r.liveFinal = row.liveStack;
            if (row.liveStack > r.livePeak) { r.livePeak = row.liveStack; r.livePeakAt = i; r.liveRgb = stack; }
        }
        r.rows.push_back(row);
    }
    r.medianSingle = Median(scores);
    if (!thr.empty()) {
        const size_t half = thr.size() / 2;
        r.thrFirstHalf  = Median(std::vector<float>(thr.begin(), thr.begin() + (long)half));
        r.thrSecondHalf = Median(std::vector<float>(thr.begin() + (long)half, thr.end()));
        std::vector<float> s = thr;
        std::sort(s.begin(), s.end());
        const float p10 = s[s.size() / 10], p90 = s[(s.size() * 9) / 10];
        const float mid = Median(thr);
        r.thrSpread = mid > 0.0f ? (p90 - p10) / mid : 0.0f;
    }

    // The global stack: the best PERCENT of every scored frame, each
    // registered on the best frame's centroid. Even shifts, as live, so
    // the two differ only in which frames went in.
    if (r.bestIndex >= 0) {
        std::vector<const FrameRow*> cand;
        for (const auto& row : r.rows) if (row.found) cand.push_back(&row);
        std::sort(cand.begin(), cand.end(), [](const FrameRow* a, const FrameRow* b) { return a->score > b->score; });
        const double pct = std::clamp(opt.percent, 0.1, 100.0);
        const size_t want = std::max<size_t>(1, (size_t)std::lround(pct / 100.0 * (double)cand.size()));
        const FrameRow& best = r.rows[(size_t)r.bestIndex];
        std::vector<uint32_t> acc(n3, 0);
        std::vector<uint8_t> shifted(n3);
        int used = 0;
        for (size_t k = 0; k < cand.size() && (size_t)used < want; ++k) {
            if (opt.stop && opt.stop()) { r.error = "stopped"; return r; }
            const int dx = (int)std::lround(best.cx - cand[k]->cx) & ~1;
            const int dy = (int)std::lround(best.cy - cand[k]->cy) & ~1;
            // A centroid a quarter of the frame away is a moon or a
            // failed find, not seeing or drift.
            if (std::abs(dx) > w / 4 || std::abs(dy) > h / 4) continue;
            if (!rd.ReadFrame(cand[k]->index, raw)) continue;
            ToPreviewRgb(raw.data(), in, rgb);
            ShiftCopy(shifted.data(), rgb.data(), w, h, dx, dy);
            for (size_t q = 0; q < n3; ++q) acc[q] += shifted[q];
            ++used;
        }
        if (used > 0) {
            r.globalRgb.resize(n3);
            for (size_t q = 0; q < n3; ++q) r.globalRgb[q] = (uint8_t)(acc[q] / (uint32_t)used);
            r.globalCount = used;
            r.global = QuickLookStacker::ScoreWindow(r.globalRgb.data(), w, h, (int)best.cx, (int)best.cy);
        }
    }
    r.ok = true;
    return r;
}

inline std::string Report(const Result& r, const std::string& path, const Options& opt = {}) {
    std::string s;
    char b[512];
    auto put = [&](const char* fmt, auto... a) { std::snprintf(b, sizeof b, fmt, a...); s += b; };
    put("stack_replay %s\n", path.c_str());
    if (!r.ok) { put("  failed: %s\n", r.error.c_str()); return s; }
    put("  %dx%d, %lld frames replayed, %lld with a planet, %lld admitted (%.1f%%), live ring %d\n",
        r.width, r.height, (long long)r.frames, (long long)r.scored, (long long)r.admitted,
        r.scored ? 100.0 * (double)r.admitted / (double)r.scored : 0.0, opt.depth);
    s += "\n  Scores (ScoreWindow, noise floor removed, so a stack and a frame compare):\n";
    put("    median single frame   %.4f\n", r.medianSingle);
    put("    best single frame     %.4f  (frame %lld)\n", r.bestSingle, (long long)r.bestIndex);
    put("    live stack, peak      %.4f  (after frame %lld)\n", r.livePeak, (long long)r.livePeakAt);
    put("    live stack, at end    %.4f\n", r.liveFinal);
    put("    global best %.0f%%      %.4f  (%d frames)\n", opt.percent, r.global, r.globalCount);
    s += "\n  Item 6, answered for this recording:\n";
    if (r.bestSingle > 0.0f && r.livePeak > 0.0f)
        put("    best-15%% live stack against the best single frame: %+.1f%%\n",
            100.0 * (r.livePeak - r.bestSingle) / r.bestSingle);
    if (r.medianSingle > 0.0f && r.livePeak > 0.0f)
        put("    against a typical frame: %+.1f%%\n", 100.0 * (r.livePeak - r.medianSingle) / r.medianSingle);
    if (r.thrFirstHalf > 0.0f)
        put("    threshold: median %.4f in the first half, %.4f in the second; spread (p90-p10)/median %.2f\n",
            r.thrFirstHalf, r.thrSecondHalf, r.thrSpread);
    auto count = [&](const char* k) { auto it = r.reasons.find(k); return it == r.reasons.end() ? 0 : it->second; };
    put("    'planet jumped' %d, re-anchored %d, too faint %d, below threshold %d\n",
        count("planet jumped - ignoring one outlier"), count("planet moved - re-anchored"),
        count("planet too faint to register"), count("below the recent quality threshold"));
    return s;
}

// Per-frame rows for a spreadsheet.
inline std::string Csv(const Result& r) {
    std::string s = "frame,found,score,cx,cy,admitted,threshold,live_stack,reason\n";
    char b[256];
    for (const auto& x : r.rows) {
        std::snprintf(b, sizeof b, "%lld,%d,%.5f,%.1f,%.1f,%d,%.5f,%.5f,%s\n", (long long)x.index,
                      x.found ? 1 : 0, x.score, x.cx, x.cy, x.admitted ? 1 : 0, x.threshold,
                      x.liveStack, x.reason);
        s += b;
    }
    return s;
}

// Binary PPM: any viewer, GIMP, Siril or PIPP opens it, and it needs no codec.
inline bool WritePpm(const std::string& path, const std::vector<uint8_t>& rgb, int w, int h) {
    if (rgb.size() != (size_t)w * h * 3) return false;
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    const bool ok = std::fwrite(rgb.data(), 1, rgb.size(), f) == rgb.size();
    return std::fclose(f) == 0 && ok;
}

} // namespace raduk::core::stackreplay
