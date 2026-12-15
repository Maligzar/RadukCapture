#pragma once
// ============================================================
// NexStarPassthrough.h -- the 8-byte NexStar 'P' fixed-rate slew
//
// Debt S2 (2026-12-15). ASCOMMount sent its jog and stop through
// CPWI's CommandBlind by formatting the bytes with sprintf and
// measuring them with strlen. The three trailing zero bytes were
// inside the format string, so sprintf stopped there, and a rate of
// 0 (a stop) wrote a fourth zero that strlen stopped at: a jog went
// out as 5 bytes and a STOP as 4, where the protocol wants 8.
//
// The bytes are now built here, one by one, with no string function
// between them and the wire, and turned into BSTR text of exactly 8
// characters (one character per byte, zeros included), which
// SysAllocStringLen keeps whole. No Windows header, so the bench can
// check every byte.
//
// Format (same as NexStarMount.cpp's serial commands):
//   'P' 2 dest dir rate 0 0 0
//   dest: 16 = Az/RA motor, 17 = Alt/Dec motor
//   dir:  36 = positive, 37 = negative (36 for a stop, as the serial
//         driver sends)
//   rate: 0-9, 0 = stop
// ============================================================

#include <array>
#include <cstddef>
#include <string>

namespace raduk::core {

constexpr std::size_t kNexStarCommandBytes = 8;

using NexStarCommand = std::array<unsigned char, kNexStarCommandBytes>;

// axis 0 = Az/RA, anything else = Alt/Dec. direction 0 = positive.
// rate is clamped to 0-9. A rate of 0 is a stop and always uses the
// positive direction byte, whatever direction says.
inline NexStarCommand NexStarFixedSlew(int axis, int direction, int rate) {
    const int r = rate < 0 ? 0 : (rate > 9 ? 9 : rate);
    NexStarCommand c{};
    c[0] = 'P';
    c[1] = 2;
    c[2] = (unsigned char)(axis == 0 ? 16 : 17);
    c[3] = (unsigned char)((r != 0 && direction != 0) ? 37 : 36);
    c[4] = (unsigned char)r;
    c[5] = 0;
    c[6] = 0;
    c[7] = 0;
    return c;
}

// One wide character per byte, embedded zeros kept, so the BSTR made
// from it with SysAllocStringLen(text.c_str(), text.size()) is exactly
// kNexStarCommandBytes long.
inline std::wstring NexStarCommandText(const NexStarCommand& c) {
    std::wstring w;
    w.reserve(c.size());
    for (unsigned char b : c) w.push_back((wchar_t)b);
    return w;
}

} // namespace raduk::core
