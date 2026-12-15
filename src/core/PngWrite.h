#pragma once
// ============================================================
// PngWrite.h -- phase 196.2: an 8-bit RGB or grey PNG, no library
// ============================================================
//
// The stack thumbnail beside each run's pixel samples is a PNG (phase
// 196's design). The app has no PNG encoder outside WIC, which the bench
// cannot run, so this writes the format directly: IHDR, one IDAT of stored
// (uncompressed) deflate blocks, IEND. A thumbnail is a few hundred
// kilobytes at most, so compression is not worth a dependency; any PNG
// reader opens it. Pure: no Windows.
// ============================================================

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core::png {

inline uint32_t Crc32(const uint8_t* p, size_t n, uint32_t crc = 0) {
    static uint32_t table[256];
    static bool made = false;
    if (!made) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        made = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

namespace detail {
inline void Be32(std::vector<uint8_t>& o, uint32_t v) {
    o.push_back((uint8_t)(v >> 24)); o.push_back((uint8_t)(v >> 16));
    o.push_back((uint8_t)(v >> 8));  o.push_back((uint8_t)v);
}
inline void Chunk(std::vector<uint8_t>& o, const char type[4], const std::vector<uint8_t>& data) {
    Be32(o, (uint32_t)data.size());
    const size_t at = o.size();
    o.insert(o.end(), type, type + 4);
    o.insert(o.end(), data.begin(), data.end());
    Be32(o, Crc32(o.data() + at, data.size() + 4));
}
} // namespace detail

// channels 1 (grey) or 3 (RGB), rows top first. Empty on bad input.
inline std::vector<uint8_t> Encode(const std::vector<uint8_t>& px, int w, int h, int channels) {
    std::vector<uint8_t> o;
    if (w <= 0 || h <= 0 || (channels != 1 && channels != 3) || px.size() != (size_t)w * h * channels) return o;
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    o.insert(o.end(), sig, sig + 8);
    std::vector<uint8_t> ihdr;
    detail::Be32(ihdr, (uint32_t)w); detail::Be32(ihdr, (uint32_t)h);
    ihdr.push_back(8);                          // bit depth
    ihdr.push_back(channels == 3 ? 2 : 0);      // colour type: truecolour or grey
    ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);   // deflate, adaptive filter, no interlace
    detail::Chunk(o, "IHDR", ihdr);

    // The raw stream: each row behind a filter byte of 0 (none).
    const size_t row = (size_t)w * channels;
    std::vector<uint8_t> raw;
    raw.reserve((row + 1) * h);
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), px.begin() + (size_t)y * row, px.begin() + (size_t)(y + 1) * row);
    }
    // zlib: header, stored blocks of at most 65535 bytes, Adler-32.
    std::vector<uint8_t> z = { 0x78, 0x01 };
    size_t pos = 0;
    do {
        const size_t n = (raw.size() - pos < 65535) ? raw.size() - pos : 65535;
        const bool last = pos + n == raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back((uint8_t)(n & 0xFF)); z.push_back((uint8_t)(n >> 8));
        z.push_back((uint8_t)(~n & 0xFF)); z.push_back((uint8_t)((~n >> 8) & 0xFF));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
        pos += n;
    } while (pos < raw.size());
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) { a = (a + c) % 65521; b = (b + a) % 65521; }
    detail::Be32(z, (b << 16) | a);
    detail::Chunk(o, "IDAT", z);
    detail::Chunk(o, "IEND", {});
    return o;
}

inline bool Write(const std::string& path, const std::vector<uint8_t>& px, int w, int h, int channels) {
    const std::vector<uint8_t> bytes = Encode(px, w, h, channels);
    if (bytes.empty()) return false;
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    return std::fclose(f) == 0 && ok;
}

} // namespace raduk::core::png
