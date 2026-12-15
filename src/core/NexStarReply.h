#pragma once
// ============================================================
// NexStarReply.h -- is a NexStar position reply well formed?
//
// Phase 157.0 (release 3.4 prep, 2026-12-15): "a reply is lost or
// garbled" was the last mount fault in the plan's table with no check.
// Lost replies were already handled (debt S5's MountLinkWatch counts
// them). Garbled ones were not: the poll took any 17 characters ending
// in '#' as "RA,Dec", and DecodePosition's sscanf("%8X") turned
// non-hex characters into 0 or into whatever hex digits came first. So
// a corrupted 'e' or 'z' reply was cached and reported as where the
// mount points, and it judged the link healthy while doing it.
//
// A position-pair reply ('e', 'z', 'E', 'Z' in their 8-digit forms) is
// exactly eight hex digits, a comma, eight hex digits, then '#'. This
// accepts that and nothing else, so a garbled reply counts as a miss:
// the next poll is the retry, two misses are noise, and three in a row
// lock moves (MountLink.h). A move is never started from a bad read.
//
// Pure; tested by tests/mount_link.cpp (section 7).
// ============================================================

#include <cstdint>

namespace raduk::core {

inline bool NexStarHexDigit(char c, uint32_t& v) {
    if (c >= '0' && c <= '9') { v = (uint32_t)(c - '0'); return true; }
    if (c >= 'A' && c <= 'F') { v = (uint32_t)(c - 'A' + 10); return true; }
    if (c >= 'a' && c <= 'f') { v = (uint32_t)(c - 'a' + 10); return true; }
    return false;
}

// Eight hex digits to a fraction of a full turn, [0, 1).
inline bool ParseNexStarHex8(const char* p, double& fraction) {
    uint32_t val = 0;
    for (int i = 0; i < 8; ++i) {
        uint32_t d = 0;
        if (!NexStarHexDigit(p[i], d)) return false;
        val = (val << 4) | d;
    }
    fraction = static_cast<double>(val) / 4294967296.0;
    return true;
}

// "XXXXXXXX,XXXXXXXX#": len counts every byte read, the '#' included.
// Anything else (short, long, a missing comma, a non-hex digit, no '#')
// is refused and the outputs are left alone.
inline bool ParseNexStarPositionPair(const char* resp, int len, double& firstFraction, double& secondFraction) {
    if (!resp || len != 18) return false;
    if (resp[8] != ',' || resp[17] != '#') return false;
    double a = 0.0, b = 0.0;
    if (!ParseNexStarHex8(resp, a) || !ParseNexStarHex8(resp + 9, b)) return false;
    firstFraction = a;
    secondFraction = b;
    return true;
}

}  // namespace raduk::core
