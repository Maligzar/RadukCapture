#pragma once
// ============================================================
//  A still picture, written as a baseline TIFF
//
//  Phase 148 (redesigned 2026-12-15 by the owner): TIFF is not a
//  recording format. A TAKE TIFF button in its own STILL IMAGE (TIFF)
//  part of the panel takes one picture, the first frame the camera
//  delivers after the press, and writes it here. It cannot be taken
//  while a video records.
//
//  What the file holds, by choice in the panel:
//
//    RAW    the frame as the camera sent it: one grey channel, the
//           Bayer mosaic untouched (8-bit stays 8-bit, 16-bit stays
//           16-bit, nothing stretched), so a raw processor can
//           debayer it its own way. The pattern is in the description.
//    RGB    a colour camera's mosaic debayered here by plain bilinear
//           interpolation, the same depth, still linear and unstretched.
//           Quick to look at, not a replacement for a stacker's debayer.
//
//  Baseline TIFF 6.0, little-endian, one uncompressed strip, so any
//  program reads it: Photoshop, GIMP, Siril, PixInsight, Windows
//  Photos. ImageDescription carries what was captured (target,
//  exposure, gain, Bayer pattern, UTC time), Software and DateTime
//  are set.
//
//  The file is written to "<name>.part" and renamed when whole, so a
//  half-written picture never carries the .tif name.
//
//  Pure: no Windows, no camera. tests/tiff_writer.cpp reads every
//  file back with core/ImageRead.h, which was written for opening
//  other programs' TIFFs and knows nothing of this writer.
// ============================================================

#include "ICamera.h"

#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace raduk::core::tiff {

enum class StillMode { Raw = 0, Rgb = 1 };

inline const char* StillModeName(StillMode m) { return m == StillMode::Rgb ? "RGB" : "RAW"; }

// One picture in memory: 8 or 16 bits a sample, 1 (grey) or 3 (RGB)
// samples a pixel, interleaved, 16-bit samples little-endian.
struct Picture {
    int width = 0, height = 0;
    int bits = 8;
    int channels = 1;
    std::vector<uint8_t> data;
    size_t Bytes() const { return (size_t)width * height * channels * (bits == 16 ? 2 : 1); }
    bool Valid() const {
        return width > 0 && height > 0 && (bits == 8 || bits == 16) &&
               (channels == 1 || channels == 3) && data.size() == Bytes() &&
               Bytes() < 0xFFFF0000ull;
    }
};

// What the description records.
struct StillInfo {
    std::string target;              // empty when not known
    double      exposureMs = -1.0;   // < 0: not known
    double      gain = -1.0;
    std::string bayer = "MONO";      // RGGB, BGGR, GRBG, GBRG or MONO
    StillMode   mode = StillMode::Raw;
    std::string camera;
    std::string software = "RadukCapture";
    std::time_t utc = 0;             // when the frame was taken; 0: not known
    double      sensorTempC = -1000.0;
};

inline std::string UtcIso(std::time_t t) {
    std::tm g{};
#ifdef _WIN32
    gmtime_s(&g, &t);
#else
    gmtime_r(&t, &g);
#endif
    char b[64];
    std::snprintf(b, sizeof(b), "%04d-%02d-%02dT%02d:%02d:%02dZ", g.tm_year + 1900, g.tm_mon + 1,
                  g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec);
    return b;
}

// TIFF DateTime: "YYYY:MM:DD HH:MM:SS", here in UTC (the description says so).
inline std::string TiffDateTime(std::time_t t) {
    std::tm g{};
#ifdef _WIN32
    gmtime_s(&g, &t);
#else
    gmtime_r(&t, &g);
#endif
    char b[64];
    std::snprintf(b, sizeof(b), "%04d:%02d:%02d %02d:%02d:%02d", g.tm_year + 1900, g.tm_mon + 1,
                  g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec);
    return b;
}

inline std::string Describe(const StillInfo& s, const Picture& p) {
    std::string d = "RadukCapture still";
    if (!s.target.empty()) d += "; target=" + s.target;
    char b[96];
    if (s.exposureMs >= 0) { std::snprintf(b, sizeof(b), "; exposure_ms=%.3f", s.exposureMs); d += b; }
    if (s.gain >= 0)       { std::snprintf(b, sizeof(b), "; gain=%.0f", s.gain); d += b; }
    std::snprintf(b, sizeof(b), "; %dx%d; %d-bit; data=%s", p.width, p.height, p.bits, StillModeName(s.mode));
    d += b;
    d += "; bayer=" + s.bayer;
    if (s.mode == StillMode::Rgb) d += " (debayered bilinear, linear)";
    if (!s.camera.empty()) d += "; camera=" + s.camera;
    if (s.sensorTempC > -999.0) { std::snprintf(b, sizeof(b), "; sensor_c=%.1f", s.sensorTempC); d += b; }
    if (s.utc) d += "; utc=" + UtcIso(s.utc);
    // ASCII only: TIFF's ASCII type is 7-bit.
    for (char& c : d) if ((unsigned char)c > 126 || ((unsigned char)c < 32)) c = '?';
    return d;
}

// ── Bilinear debayer ───────────────────────────────────────

// Which colour the mosaic has at (x, y): 0 red, 1 green, 2 blue.
inline int CfaColour(BayerPattern p, int x, int y) {
    const int ox = x & 1, oy = y & 1;
    // where red sits in the 2x2 cell
    int rx = 0, ry = 0;
    switch (p) {
        case BayerPattern::RG: rx = 0; ry = 0; break;
        case BayerPattern::BG: rx = 1; ry = 1; break;
        case BayerPattern::GR: rx = 1; ry = 0; break;
        case BayerPattern::GB: rx = 0; ry = 1; break;
        default: return 1;
    }
    if (ox == rx && oy == ry) return 0;
    if (ox != rx && oy != ry) return 2;
    return 1;
}

// The mosaic (one channel, 8 or 16 bits) to interleaved RGB of the same
// depth. Each missing colour is the mean of the same colour among the
// 3x3 neighbours inside the frame; a present one is kept exactly.
// Returns an invalid picture for a mono pattern or bad input.
inline Picture DebayerBilinear(const Picture& raw, BayerPattern pattern) {
    Picture out;
    if (!raw.Valid() || raw.channels != 1 || pattern == BayerPattern::None) return out;
    const int w = raw.width, h = raw.height;
    const bool wide = raw.bits == 16;
    auto at = [&](int x, int y) -> uint32_t {
        const size_t i = (size_t)y * w + x;
        return wide ? (uint32_t)raw.data[i * 2] | (uint32_t)raw.data[i * 2 + 1] << 8 : raw.data[i];
    };
    out.width = w; out.height = h; out.bits = raw.bits; out.channels = 3;
    out.data.resize(out.Bytes());
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint32_t sum[3] = { 0, 0, 0 }, cnt[3] = { 0, 0, 0 };
            const int here = CfaColour(pattern, x, y);
            for (int dy = -1; dy <= 1; ++dy) {
                const int yy = y + dy;
                if (yy < 0 || yy >= h) continue;
                for (int dx = -1; dx <= 1; ++dx) {
                    const int xx = x + dx;
                    if (xx < 0 || xx >= w) continue;
                    const int c = CfaColour(pattern, xx, yy);
                    sum[c] += at(xx, yy); cnt[c]++;
                }
            }
            for (int c = 0; c < 3; ++c) {
                uint32_t v = 0;
                if (c == here) v = at(x, y);
                else if (cnt[c]) v = (sum[c] + cnt[c] / 2) / cnt[c];
                const size_t o = ((size_t)y * w + x) * 3 + c;
                if (wide) { out.data[o * 2] = (uint8_t)(v & 0xFF); out.data[o * 2 + 1] = (uint8_t)(v >> 8); }
                else out.data[o] = (uint8_t)v;
            }
        }
    }
    return out;
}

// ── The file ───────────────────────────────────────────────

namespace detail {
inline void P16(std::vector<uint8_t>& b, uint16_t v) { b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }
inline void P32(std::vector<uint8_t>& b, uint32_t v) { P16(b, (uint16_t)v); P16(b, (uint16_t)(v >> 16)); }
inline void Set32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
    b[at] = (uint8_t)v; b[at + 1] = (uint8_t)(v >> 8); b[at + 2] = (uint8_t)(v >> 16); b[at + 3] = (uint8_t)(v >> 24);
}
}   // namespace detail

// The whole TIFF file in memory, or empty when the picture is not valid.
// Layout: 8-byte header, the pixels, then the extra values (strings,
// rationals, BitsPerSample for RGB), then the one IFD.
inline std::vector<uint8_t> Build(const Picture& p, const StillInfo& info) {
    using namespace detail;
    std::vector<uint8_t> b;
    if (!p.Valid()) return b;
    const std::string desc = Describe(info, p);
    const std::string soft = info.software.empty() ? std::string("RadukCapture") : info.software;
    const std::string when = TiffDateTime(info.utc ? info.utc : std::time(nullptr));

    b.reserve(p.data.size() + 1024 + desc.size());
    b.push_back('I'); b.push_back('I'); P16(b, 42); P32(b, 0);   // IFD offset patched below
    const uint32_t pixelsAt = (uint32_t)b.size();
    b.insert(b.end(), p.data.begin(), p.data.end());
    if (b.size() & 1) b.push_back(0);

    // Out-of-line values, each word-aligned.
    auto place = [&](const void* src, size_t n) -> uint32_t {
        const uint32_t at = (uint32_t)b.size();
        const uint8_t* s = (const uint8_t*)src;
        b.insert(b.end(), s, s + n);
        if (b.size() & 1) b.push_back(0);
        return at;
    };
    const uint32_t descAt = place(desc.c_str(), desc.size() + 1);
    const uint32_t softAt = place(soft.c_str(), soft.size() + 1);
    const uint32_t whenAt = place(when.c_str(), when.size() + 1);   // 20 bytes with the NUL
    std::vector<uint8_t> rat; P32(rat, 72); P32(rat, 1);
    const uint32_t xresAt = place(rat.data(), rat.size());
    const uint32_t yresAt = place(rat.data(), rat.size());
    uint32_t bpsAt = 0;
    if (p.channels == 3) {
        std::vector<uint8_t> bps; P16(bps, (uint16_t)p.bits); P16(bps, (uint16_t)p.bits); P16(bps, (uint16_t)p.bits);
        bpsAt = place(bps.data(), bps.size());
    }

    const uint32_t ifdAt = (uint32_t)b.size();
    Set32(b, 4, ifdAt);
    struct Entry { uint16_t tag, type; uint32_t count, value; };
    // type: 2 ASCII, 3 SHORT, 4 LONG, 5 RATIONAL. A SHORT value sits in the
    // low half of the value field (little-endian), so storing it as a
    // 32-bit number is correct.
    const std::vector<Entry> e = {
        { 256, 4, 1, (uint32_t)p.width },
        { 257, 4, 1, (uint32_t)p.height },
        { 258, 3, (uint32_t)p.channels, p.channels == 3 ? bpsAt : (uint32_t)p.bits },
        { 259, 3, 1, 1 },                                   // no compression
        { 262, 3, 1, p.channels == 3 ? 2u : 1u },           // RGB, or BlackIsZero
        { 270, 2, (uint32_t)desc.size() + 1, descAt },
        { 273, 4, 1, pixelsAt },
        { 274, 3, 1, 1 },                                   // top-left origin
        { 277, 3, 1, (uint32_t)p.channels },
        { 278, 4, 1, (uint32_t)p.height },                  // one strip
        { 279, 4, 1, (uint32_t)p.data.size() },
        { 282, 5, 1, xresAt },
        { 283, 5, 1, yresAt },
        { 284, 3, 1, 1 },                                   // chunky
        { 296, 3, 1, 2 },                                   // inch
        { 305, 2, (uint32_t)soft.size() + 1, softAt },
        { 306, 2, (uint32_t)when.size() + 1, whenAt },
    };
    P16(b, (uint16_t)e.size());
    for (const auto& x : e) { P16(b, x.tag); P16(b, x.type); P32(b, x.count); P32(b, x.value); }
    P32(b, 0);   // no next IFD
    return b;
}

// Writes bytes to path by way of path + ".part", renamed when whole.
// On failure nothing carries the final name and `why` says what failed.
inline bool WriteFile(const std::string& path, const std::vector<uint8_t>& bytes, std::string& why) {
    if (bytes.empty()) { why = "nothing to write"; return false; }
    const std::string part = path + ".part";
    FILE* f = std::fopen(part.c_str(), "wb");
    if (!f) { why = "could not create " + part; return false; }
    const bool wrote = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    const bool flushed = std::fflush(f) == 0;
    const bool closed = std::fclose(f) == 0;
    std::error_code ec;
    if (!(wrote && flushed && closed)) {
        std::filesystem::remove(part, ec);
        why = "the disk did not take the whole picture (disk full?)";
        return false;
    }
    std::filesystem::rename(part, path, ec);
    if (ec) {
        std::filesystem::remove(part, ec);
        why = "could not rename " + part + " to its final name";
        return false;
    }
    return true;
}

// "Jupiter_20261217_031502_Still_1280x960_16bit_RAW_0001.tif", the date
// and time local, as a recording's name is; the first run number whose
// file does not exist.
inline std::string StillFileName(const std::string& prefix, const std::tm& local, int width, int height,
                                 int bits, StillMode mode,
                                 const std::function<bool(const std::string&)>& exists) {
    char stamp[32];
    std::snprintf(stamp, sizeof(stamp), "%04d%02d%02d_%02d%02d%02d", local.tm_year + 1900, local.tm_mon + 1,
                  local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
    const std::string p = prefix.empty() ? std::string("Still") : prefix;
    for (int run = 1; run < 10000; ++run) {
        char name[320];
        std::snprintf(name, sizeof(name), "%s_%s_Still_%dx%d_%dbit_%s_%04d.tif", p.c_str(), stamp, width, height,
                      bits, StillModeName(mode), run);
        if (!exists || !exists(name)) return name;
    }
    return "";
}

}   // namespace raduk::core::tiff
