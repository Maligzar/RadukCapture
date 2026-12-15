#pragma once
// ============================================================
// ImageRead.h -- Phase 183.3: reading another program's stacked image
//
// The stacking harness (StackHarness.h) compares QUICK STACK with
// AutoStakkert's result on the same recording, so it has to read what
// AutoStakkert writes. AS!4 writes TIFF, PNG or FITS, chosen in its own
// settings (AutoStakkertRunner.h: the 2026-10-18 run wrote a PNG), in 8
// or 16 bits, one plane or three. This reads all three into floats.
//
// What is covered, and what is refused with a reason rather than guessed:
//   FITS: BITPIX 8, 16, 32, -32, -64 with BZERO and BSCALE; NAXIS 2, or
//         3 with one or three planes (red, green, blue).
//   TIFF: either byte order, strips (not tiles), 8 or 16 bits unsigned or
//         32-bit float, one to four samples (a fourth is alpha and
//         dropped), chunky or planar, uncompressed or Deflate (with or
//         without the horizontal predictor). LZW and JPEG are refused.
//   PNG:  grey, grey and alpha, RGB, RGBA at 8 or 16 bits, not
//         interlaced. Palette images are refused (no stacker writes one).
//
// Deflate is decoded here (RFC 1951, the canonical-Huffman method of
// the specification itself), because the app links no zlib and a PNG
// cannot be read without it.
//
// Pure, no Windows: tests/stack_harness.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace raduk::core::imageread {

struct Image {
    int w = 0, h = 0, channels = 0;   // channels: 1 or 3
    std::vector<float> px;            // interleaved, in the file's own units
    float maxValue = 0;               // full scale: 255, 65535, or 1 for float
    std::string format;               // "FITS", "TIFF", "PNG"
};

// ── Deflate (RFC 1951) and zlib (RFC 1950) ─────────────────

namespace inflate {

struct Bits {
    const uint8_t* p = nullptr;
    size_t n = 0, pos = 0;
    uint32_t buf = 0;
    int cnt = 0;
    bool over = false;
    int Get(int need) {
        uint32_t v = buf;
        while (cnt < need) {
            if (pos >= n) { over = true; return 0; }
            v |= (uint32_t)p[pos++] << cnt;
            cnt += 8;
        }
        buf = v >> need;
        cnt -= need;
        return (int)(v & ((1u << need) - 1u));
    }
};

struct Huff {
    short count[16] = {};
    short symbol[320] = {};
};

// Canonical code from lengths. Returns 0 when complete, >0 when
// incomplete (allowed for a single distance code), <0 when over-subscribed.
inline int Build(Huff& h, const short* len, int n) {
    for (int i = 0; i < 16; ++i) h.count[i] = 0;
    for (int s = 0; s < n; ++s) h.count[len[s]]++;
    if (h.count[0] == n) return 0;
    int left = 1;
    for (int i = 1; i < 16; ++i) {
        left <<= 1;
        left -= h.count[i];
        if (left < 0) return left;
    }
    short offs[16];
    offs[1] = 0;
    for (int i = 1; i < 15; ++i) offs[i + 1] = (short)(offs[i] + h.count[i]);
    for (int s = 0; s < n; ++s)
        if (len[s] != 0) h.symbol[offs[len[s]]++] = (short)s;
    return left;
}

inline int Decode(Bits& b, const Huff& h) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; ++l) {
        code |= b.Get(1);
        if (b.over) return -1;
        const int count = h.count[l];
        if (code - count < first) return h.symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

inline bool Codes(Bits& b, std::vector<uint8_t>& out, const Huff& lc, const Huff& dc) {
    static const short lbase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const short lext[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                   3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const short dbase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
                                    8193, 12289, 16385, 24577};
    static const short dext[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                   7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        int s = Decode(b, lc);
        if (s < 0) return false;
        if (s < 256) { out.push_back((uint8_t)s); continue; }
        if (s == 256) return true;
        s -= 257;
        if (s >= 29) return false;
        const int len = lbase[s] + b.Get(lext[s]);
        const int ds = Decode(b, dc);
        if (ds < 0 || ds >= 30) return false;
        const size_t dist = (size_t)dbase[ds] + (size_t)b.Get(dext[ds]);
        if (b.over || dist > out.size()) return false;
        const size_t from = out.size() - dist;
        for (int i = 0; i < len; ++i) out.push_back(out[from + (size_t)i]);
    }
}

// Raw deflate data to bytes. False on any malformed stream.
inline bool Raw(const uint8_t* data, size_t n, std::vector<uint8_t>& out) {
    Bits b;
    b.p = data; b.n = n;
    int last = 0;
    do {
        last = b.Get(1);
        const int type = b.Get(2);
        if (b.over) return false;
        if (type == 0) {   // stored
            b.buf = 0; b.cnt = 0;   // to a byte boundary
            if (b.pos + 4 > b.n) return false;
            const unsigned len = b.p[b.pos] | (b.p[b.pos + 1] << 8);
            const unsigned nlen = b.p[b.pos + 2] | (b.p[b.pos + 3] << 8);
            b.pos += 4;
            if (len != (~nlen & 0xFFFFu) || b.pos + len > b.n) return false;
            out.insert(out.end(), b.p + b.pos, b.p + b.pos + len);
            b.pos += len;
        } else if (type == 1) {   // fixed codes
            Huff lc, dc;   // built each time: cheap, and no shared state between threads
            short l[288];
            int s = 0;
            for (; s < 144; ++s) l[s] = 8;
            for (; s < 256; ++s) l[s] = 9;
            for (; s < 280; ++s) l[s] = 7;
            for (; s < 288; ++s) l[s] = 8;
            Build(lc, l, 288);
            for (s = 0; s < 30; ++s) l[s] = 5;
            Build(dc, l, 30);
            if (!Codes(b, out, lc, dc)) return false;
        } else if (type == 2) {   // dynamic codes
            static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            const int nlen = b.Get(5) + 257, ndist = b.Get(5) + 1, ncode = b.Get(4) + 4;
            if (b.over || nlen > 286 || ndist > 30) return false;
            short lengths[320] = {};
            for (int i = 0; i < ncode; ++i) lengths[order[i]] = (short)b.Get(3);
            Huff lencode, lc, dc;
            if (Build(lencode, lengths, 19) != 0) return false;
            int idx = 0;
            while (idx < nlen + ndist) {
                int sym = Decode(b, lencode);
                if (sym < 0) return false;
                if (sym < 16) { lengths[idx++] = (short)sym; continue; }
                short len = 0;
                int rep = 0;
                if (sym == 16) {
                    if (idx == 0) return false;
                    len = lengths[idx - 1];
                    rep = 3 + b.Get(2);
                } else if (sym == 17) rep = 3 + b.Get(3);
                else rep = 11 + b.Get(7);
                if (b.over || idx + rep > nlen + ndist) return false;
                while (rep--) lengths[idx++] = len;
            }
            if (lengths[256] == 0) return false;
            const int le = Build(lc, lengths, nlen);
            if (le < 0 || (le > 0 && nlen - lc.count[0] != 1)) return false;
            const int de = Build(dc, lengths + nlen, ndist);
            if (de < 0 || (de > 0 && ndist - dc.count[0] != 1)) return false;
            if (!Codes(b, out, lc, dc)) return false;
        } else return false;
    } while (!last);
    return true;
}

inline uint32_t Adler32(const uint8_t* p, size_t n) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; ++i) { a = (a + p[i]) % 65521u; b = (b + a) % 65521u; }
    return (b << 16) | a;
}

// A zlib stream (two header bytes, deflate, Adler-32). The checksum is
// checked: a stack read wrong would score as a different stack.
inline bool Zlib(const uint8_t* data, size_t n, std::vector<uint8_t>& out) {
    if (n < 6) return false;
    const unsigned cmf = data[0], flg = data[1];
    if ((cmf & 0x0F) != 8 || ((cmf << 8) | flg) % 31 != 0 || (flg & 0x20)) return false;
    out.clear();
    if (!Raw(data + 2, n - 6, out)) return false;
    const uint32_t want = ((uint32_t)data[n - 4] << 24) | ((uint32_t)data[n - 3] << 16) |
                          ((uint32_t)data[n - 2] << 8) | data[n - 1];
    return Adler32(out.data(), out.size()) == want;
}

} // namespace inflate

namespace detail {

inline bool Slurp(const std::string& path, std::vector<uint8_t>& b) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    b.clear();
    uint8_t buf[1 << 16];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
    std::fclose(f);
    return true;
}

inline uint32_t Be32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }

// Keeps the first three samples of each pixel (or the one), dropping alpha.
inline void Pack(Image& im, const std::vector<float>& all, int spp) {
    const int keep = spp >= 3 ? 3 : 1;
    im.channels = keep;
    const size_t np = (size_t)im.w * im.h;
    im.px.resize(np * (size_t)keep);
    for (size_t i = 0; i < np; ++i)
        for (int c = 0; c < keep; ++c) im.px[i * keep + c] = all[i * spp + c];
}

} // namespace detail

// ── PNG ─────────────────────────────────────────────────────

inline bool ReadPng(const std::vector<uint8_t>& b, Image& im, std::string& err) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (b.size() < 8 || std::memcmp(b.data(), sig, 8) != 0) { err = "not a PNG"; return false; }
    size_t at = 8;
    int w = 0, h = 0, depth = 0, type = -1, interlace = 0;
    std::vector<uint8_t> z;
    bool end = false;
    while (at + 12 <= b.size() && !end) {
        const uint32_t len = detail::Be32(&b[at]);
        const std::string tag((const char*)&b[at + 4], 4);
        if (at + 12 + (size_t)len > b.size()) { err = "PNG chunk runs past the end"; return false; }
        const uint8_t* d = &b[at + 8];
        if (tag == "IHDR" && len >= 13) {
            w = (int)detail::Be32(d); h = (int)detail::Be32(d + 4);
            depth = d[8]; type = d[9]; interlace = d[12];
        } else if (tag == "IDAT") z.insert(z.end(), d, d + len);
        else if (tag == "IEND") end = true;
        at += 12 + len;
    }
    if (w <= 0 || h <= 0 || w > 65536 || h > 65536) { err = "PNG has no usable header"; return false; }
    if (interlace) { err = "interlaced PNG is not read"; return false; }
    if (depth != 8 && depth != 16) { err = "PNG bit depth " + std::to_string(depth) + " is not read (8 or 16)"; return false; }
    int spp = 0;
    switch (type) {
        case 0: spp = 1; break;
        case 2: spp = 3; break;
        case 4: spp = 2; break;
        case 6: spp = 4; break;
        default: err = "PNG colour type " + std::to_string(type) + " is not read"; return false;
    }
    std::vector<uint8_t> raw;
    if (!inflate::Zlib(z.data(), z.size(), raw)) { err = "PNG image data does not decompress"; return false; }
    const int bpp = spp * depth / 8;
    const size_t stride = (size_t)w * bpp;
    if (raw.size() < (stride + 1) * (size_t)h) { err = "PNG image data is short"; return false; }
    std::vector<uint8_t> cur(stride), prev(stride, 0);
    std::vector<float> all((size_t)w * h * spp);
    for (int y = 0; y < h; ++y) {
        const uint8_t* line = &raw[(size_t)y * (stride + 1)];
        const int f = line[0];
        for (size_t x = 0; x < stride; ++x) {
            const int a = x >= (size_t)bpp ? cur[x - bpp] : 0, up = prev[x], c = x >= (size_t)bpp ? prev[x - bpp] : 0;
            int v = line[1 + x];
            switch (f) {
                case 0: break;
                case 1: v += a; break;
                case 2: v += up; break;
                case 3: v += (a + up) / 2; break;
                case 4: {
                    const int p = a + up - c, pa = std::abs(p - a), pb = std::abs(p - up), pc = std::abs(p - c);
                    v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? up : c);
                    break;
                }
                default: err = "PNG filter " + std::to_string(f) + " is not defined"; return false;
            }
            cur[x] = (uint8_t)v;
        }
        float* o = &all[(size_t)y * w * spp];
        if (depth == 8) for (size_t x = 0; x < stride; ++x) o[x] = cur[x];
        else for (size_t x = 0; x < stride / 2; ++x) o[x] = (float)((cur[2 * x] << 8) | cur[2 * x + 1]);
        std::swap(cur, prev);
    }
    im.w = w; im.h = h;
    im.maxValue = depth == 8 ? 255.0f : 65535.0f;
    im.format = "PNG";
    detail::Pack(im, all, spp);
    return true;
}

// ── TIFF ────────────────────────────────────────────────────

inline bool ReadTiff(const std::vector<uint8_t>& b, Image& im, std::string& err) {
    if (b.size() < 8) { err = "not a TIFF"; return false; }
    const bool le = b[0] == 'I' && b[1] == 'I';
    if (!le && !(b[0] == 'M' && b[1] == 'M')) { err = "not a TIFF"; return false; }
    auto u16 = [&](size_t o) -> uint32_t { return o + 2 > b.size() ? 0 : le ? (b[o] | (b[o + 1] << 8)) : ((b[o] << 8) | b[o + 1]); };
    auto u32 = [&](size_t o) -> uint32_t {
        if (o + 4 > b.size()) return 0;
        return le ? (uint32_t)b[o] | ((uint32_t)b[o + 1] << 8) | ((uint32_t)b[o + 2] << 16) | ((uint32_t)b[o + 3] << 24)
                  : detail::Be32(&b[o]);
    };
    if (u16(2) != 42) { err = "TIFF version is not 42 (BigTIFF is not read)"; return false; }
    const size_t ifd = u32(4);
    const uint32_t nTags = u16(ifd);
    if (ifd + 2 + (size_t)nTags * 12 > b.size()) { err = "TIFF directory runs past the end"; return false; }
    uint32_t w = 0, h = 0, comp = 1, spp = 1, rps = 0xFFFFFFFFu, planar = 1, predictor = 1, fmt = 1;
    std::vector<uint32_t> bits, offs, counts;
    bool tiled = false;
    auto values = [&](size_t e, std::vector<uint32_t>& v) {
        const uint32_t type = u16(e + 2), count = u32(e + 4);
        const size_t sz = type == 3 ? 2 : type == 4 ? 4 : type == 1 ? 1 : 0;
        if (!sz || count > (1u << 24)) return;
        const size_t at = sz * count <= 4 ? e + 8 : u32(e + 8);
        v.clear();
        for (uint32_t i = 0; i < count; ++i) {
            const size_t o = at + i * sz;
            if (o + sz > b.size()) return;
            v.push_back(sz == 2 ? u16(o) : sz == 4 ? u32(o) : b[o]);
        }
    };
    for (uint32_t t = 0; t < nTags; ++t) {
        const size_t e = ifd + 2 + (size_t)t * 12;
        std::vector<uint32_t> v;
        values(e, v);
        const uint32_t tag = u16(e);
        const uint32_t first = v.empty() ? 0 : v[0];
        switch (tag) {
            case 256: w = first; break;
            case 257: h = first; break;
            case 258: bits = v; break;
            case 259: comp = first; break;
            case 273: offs = v; break;
            case 277: spp = first; break;
            case 278: rps = first; break;
            case 279: counts = v; break;
            case 284: planar = first; break;
            case 317: predictor = first; break;
            case 322: case 323: case 324: case 325: tiled = true; break;
            case 339: fmt = first; break;
            default: break;
        }
    }
    if (tiled) { err = "tiled TIFF is not read"; return false; }
    if (!w || !h || w > 65536 || h > 65536) { err = "TIFF has no usable size"; return false; }
    if (spp < 1 || spp > 4) { err = "TIFF with " + std::to_string(spp) + " samples per pixel is not read"; return false; }
    const uint32_t depth = bits.empty() ? 1 : bits[0];
    const bool isFloat = fmt == 3;
    if (!((depth == 8 || depth == 16) && !isFloat) && !(depth == 32 && isFloat)) {
        err = "TIFF samples of " + std::to_string(depth) + " bits" + (isFloat ? " float" : "") + " are not read";
        return false;
    }
    if (comp != 1 && comp != 8 && comp != 32946) {
        err = "TIFF compression " + std::to_string(comp) + " is not read (uncompressed or Deflate; save without LZW)";
        return false;
    }
    if (offs.empty() || offs.size() != counts.size()) { err = "TIFF strips are missing"; return false; }
    // All strips in order, decompressed.
    std::vector<uint8_t> data;
    for (size_t s = 0; s < offs.size(); ++s) {
        if ((size_t)offs[s] + counts[s] > b.size()) { err = "TIFF strip runs past the end"; return false; }
        if (comp == 1) data.insert(data.end(), b.begin() + offs[s], b.begin() + offs[s] + counts[s]);
        else {
            std::vector<uint8_t> part;
            if (!inflate::Zlib(&b[offs[s]], counts[s], part)) { err = "TIFF strip does not decompress"; return false; }
            data.insert(data.end(), part.begin(), part.end());
        }
    }
    const size_t bps = depth / 8, np = (size_t)w * h;
    if (data.size() < np * spp * bps) { err = "TIFF image data is short"; return false; }
    auto sample = [&](size_t k) -> float {   // k-th sample in storage order
        const uint8_t* p = &data[k * bps];
        if (depth == 8) return p[0];
        if (depth == 16) return (float)(le ? (p[0] | (p[1] << 8)) : ((p[0] << 8) | p[1]));
        uint32_t u = le ? (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24)
                        : detail::Be32(p);
        float f;
        std::memcpy(&f, &u, 4);
        return f;
    };
    std::vector<float> all(np * spp);
    for (size_t i = 0; i < np; ++i)
        for (uint32_t c = 0; c < spp; ++c)
            all[i * spp + c] = planar == 2 ? sample((size_t)c * np + i) : sample(i * spp + c);
    if (predictor == 2 && !isFloat) {   // horizontal differencing, per row, per sample
        const float mod = depth == 8 ? 256.0f : 65536.0f;
        for (uint32_t y = 0; y < h; ++y)
            for (uint32_t x = 1; x < w; ++x)
                for (uint32_t c = 0; c < spp; ++c) {
                    float& v = all[((size_t)y * w + x) * spp + c];
                    v = std::fmod(v + all[((size_t)y * w + x - 1) * spp + c], mod);
                }
    }
    (void)rps;
    im.w = (int)w; im.h = (int)h;
    im.maxValue = isFloat ? 1.0f : depth == 8 ? 255.0f : 65535.0f;
    im.format = "TIFF";
    detail::Pack(im, all, (int)spp);
    return true;
}

// ── FITS ────────────────────────────────────────────────────

inline bool ReadFits(const std::vector<uint8_t>& b, Image& im, std::string& err) {
    if (b.size() < 2880 || std::memcmp(b.data(), "SIMPLE  =", 9) != 0) { err = "not a FITS file"; return false; }
    int bitpix = 0, naxis = 0;
    long long n1 = 0, n2 = 0, n3 = 1;
    double bzero = 0, bscale = 1;
    size_t at = 0;
    bool end = false;
    while (at + 80 <= b.size() && !end) {
        const std::string card((const char*)&b[at], 80);
        at += 80;
        std::string key = card.substr(0, 8);
        while (!key.empty() && key.back() == ' ') key.pop_back();
        const std::string val = card[8] == '=' ? card.substr(10) : std::string();
        if (key == "END") end = true;
        else if (key == "BITPIX") bitpix = std::atoi(val.c_str());
        else if (key == "NAXIS") naxis = std::atoi(val.c_str());
        else if (key == "NAXIS1") n1 = std::atoll(val.c_str());
        else if (key == "NAXIS2") n2 = std::atoll(val.c_str());
        else if (key == "NAXIS3") n3 = std::atoll(val.c_str());
        else if (key == "BZERO") bzero = std::atof(val.c_str());
        else if (key == "BSCALE") bscale = std::atof(val.c_str());
    }
    if (!end) { err = "FITS header has no END"; return false; }
    const size_t dataAt = (at + 2879) / 2880 * 2880;
    if (naxis < 2 || naxis > 3 || n1 <= 0 || n2 <= 0 || n1 > 65536 || n2 > 65536) { err = "FITS is not a 2-D image"; return false; }
    if (naxis == 2) n3 = 1;
    if (n3 != 1 && n3 != 3) { err = "FITS with " + std::to_string(n3) + " planes is not read (1 or 3)"; return false; }
    const int bps = std::abs(bitpix) / 8;
    if (bitpix != 8 && bitpix != 16 && bitpix != 32 && bitpix != -32 && bitpix != -64) {
        err = "FITS BITPIX " + std::to_string(bitpix) + " is not read";
        return false;
    }
    const size_t np = (size_t)n1 * (size_t)n2;
    if (dataAt + np * (size_t)n3 * bps > b.size()) { err = "FITS image data is short"; return false; }
    im.w = (int)n1; im.h = (int)n2; im.channels = (int)n3;
    im.px.assign(np * (size_t)n3, 0.0f);
    for (long long c = 0; c < n3; ++c)
        for (size_t i = 0; i < np; ++i) {
            const uint8_t* p = &b[dataAt + ((size_t)c * np + i) * bps];
            double v = 0;
            switch (bitpix) {
                case 8: v = p[0]; break;
                case 16: v = (int16_t)((p[0] << 8) | p[1]); break;
                case 32: v = (int32_t)detail::Be32(p); break;
                case -32: { uint32_t u = detail::Be32(p); float f; std::memcpy(&f, &u, 4); v = f; break; }
                default: {
                    uint64_t u = ((uint64_t)detail::Be32(p) << 32) | detail::Be32(p + 4);
                    double d; std::memcpy(&d, &u, 8); v = d; break;
                }
            }
            im.px[i * (size_t)n3 + (size_t)c] = (float)(bzero + bscale * v);
        }
    im.maxValue = bitpix == 8 ? 255.0f : bitpix == 16 ? 65535.0f : 0.0f;
    if (im.maxValue == 0.0f) for (float v : im.px) im.maxValue = (std::max)(im.maxValue, v);
    im.format = "FITS";
    return true;
}

// Any of the three, by what the file starts with (not its name).
inline bool Read(const std::string& path, Image& im, std::string& err) {
    std::vector<uint8_t> b;
    if (!detail::Slurp(path, b)) { err = "cannot open " + path; return false; }
    if (b.size() >= 8 && b[0] == 0x89 && b[1] == 'P') return ReadPng(b, im, err);
    if (b.size() >= 4 && ((b[0] == 'I' && b[1] == 'I') || (b[0] == 'M' && b[1] == 'M'))) return ReadTiff(b, im, err);
    if (b.size() >= 9 && std::memcmp(b.data(), "SIMPLE  =", 9) == 0) return ReadFits(b, im, err);
    err = path + " is not a PNG, TIFF or FITS file";
    return false;
}

} // namespace raduk::core::imageread
