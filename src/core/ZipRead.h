#pragma once
// ============================================================
//  ZipRead.h -- phase 225: the files inside a .zip, from bytes in memory
//
//  Enough of PKWARE's APPNOTE for archives such as JUPOS's measurement
//  archive (PosDataMEA-*.zip): the end-of-central-directory record, the
//  central directory, each local header, and the two methods seen in
//  practice: 0 (stored) and 8 (deflate, through ImageRead.h's inflate).
//  No zip64, no encryption, no spanning: such an archive reads as empty
//  rather than wrong.
//
//  Pure: tests/grs_data.cpp builds archives in memory and reads them.
// ============================================================

#include "ImageRead.h"   // imageread::inflate::Raw

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace raduk::core::zip {

struct Entry {
    std::string name;
    uint16_t method = 0;
    uint32_t compSize = 0, size = 0;
    uint32_t localOffset = 0;
};

inline uint16_t U16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline uint32_t U32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

// The archive's entries, from its central directory. Empty when the
// bytes are not a zip this reader understands.
inline std::vector<Entry> List(const uint8_t* d, size_t n) {
    std::vector<Entry> out;
    if (n < 22) return out;
    // The end record is the last thing in the file, before a comment of
    // at most 65535 bytes.
    size_t eocd = SIZE_MAX;
    const size_t lowest = n > 22 + 65535 ? n - 22 - 65535 : 0;
    for (size_t i = n - 22 + 1; i-- > lowest;)
        if (U32(d + i) == 0x06054b50) { eocd = i; break; }
    if (eocd == SIZE_MAX) return out;
    const uint16_t count = U16(d + eocd + 10);
    const uint32_t cdSize = U32(d + eocd + 12), cdOff = U32(d + eocd + 16);
    if ((size_t)cdOff + cdSize > n || cdOff == 0xFFFFFFFFu) return out;
    size_t p = cdOff;
    for (uint16_t k = 0; k < count; ++k) {
        if (p + 46 > n || U32(d + p) != 0x02014b50) { out.clear(); return out; }
        Entry e;
        const uint16_t flags = U16(d + p + 8);
        e.method = U16(d + p + 10);
        e.compSize = U32(d + p + 20);
        e.size = U32(d + p + 24);
        const uint16_t nl = U16(d + p + 28), xl = U16(d + p + 30), cl = U16(d + p + 32);
        e.localOffset = U32(d + p + 42);
        if (p + 46 + nl > n) { out.clear(); return out; }
        e.name.assign((const char*)d + p + 46, nl);
        if (!(flags & 1)) out.push_back(e);   // encrypted entries are left out
        p += 46 + (size_t)nl + xl + cl;
    }
    return out;
}

// One entry's bytes. False when it cannot be read (unknown method, a
// broken stream, a size that does not match).
inline bool Extract(const uint8_t* d, size_t n, const Entry& e, std::vector<uint8_t>& out) {
    out.clear();
    const size_t p = e.localOffset;
    if (p + 30 > n || U32(d + p) != 0x04034b50) return false;
    const size_t start = p + 30 + U16(d + p + 26) + U16(d + p + 28);
    if (start + e.compSize > n) return false;
    if (e.method == 0) {
        if (e.compSize != e.size) return false;
        out.assign(d + start, d + start + e.size);
        return true;
    }
    if (e.method != 8) return false;
    out.reserve(e.size);
    if (!imageread::inflate::Raw(d + start, e.compSize, out)) return false;
    return out.size() == e.size;
}

}  // namespace raduk::core::zip
