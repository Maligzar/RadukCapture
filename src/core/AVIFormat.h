#pragma once
// ============================================================
// AVIFormat.h -- phase 147: the bytes of an uncompressed AVI, and where
// each one goes
//
// AVIWriter.h writes a run through this; CaptureRecovery.h finishes a run
// the app never closed through the same functions, so a recovered AVI is
// byte for byte what a clean close would have written.
//
// What is written (8-bit only; see the plan for why 16-bit is refused):
//
//   RIFF 'AVI '                     the first RIFF, under 1 GiB
//     LIST 'hdrl'
//       avih                        main header
//       LIST 'strl'
//         strh  'vids' 'Y800'       one video stream
//         strf  BITMAPINFOHEADER    8-bit grey, top-down (Y800)
//         indx                      OpenDML super index, room for 256 RIFFs
//       LIST 'odml'
//         dmlh                      the true frame count
//     LIST 'movi'
//       00db ... 00db               one chunk per frame, the frame as sent
//       ix00                        standard index of this RIFF's frames
//     idx1                          the AVI 1.0 index, for old readers
//   RIFF 'AVIX'                     each later RIFF, under 1 GiB
//     LIST 'movi'
//       00db ... 00db
//       ix00
//
// Y800 keeps the rows top-down as the camera sends them. BI_RGB 8-bit
// would be bottom-up, and flipping a Bayer frame changes its pattern
// (RGGB becomes GBRG on an even height), which a stacker would then read
// wrongly. A Bayer frame goes in as grey; its pattern is in the file name
// and the observation record, since AVI has nowhere to carry it.
//
// The layout is fixed by the frame size alone: every frame chunk is the
// same size, each RIFF holds a known number of frames, and a RIFF's index
// follows its last frame. So frame i's place, and how many whole frames a
// file of a given size holds, are worked out without reading it. That is
// what lets recovery rebuild the indexes of a run that died mid-write,
// from its journal, exactly as Close() would have.
//
// AVI holds no per-frame times, only a nominal rate. The rate written is
// the run's measured mean; the true time of every frame goes to the
// quality sidecar and the observation record, as for every format.
//
// Pure: the standard library only. tests/avi_format.cpp.
// ============================================================

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace raduk::core::avi {

// Each RIFF stays at or under this. OpenDML readers take up to 4 GB a
// RIFF, but 1 GiB is what the first RIFF must keep to for AVI 1.0
// readers, and the same for every RIFF keeps the arithmetic one rule.
inline constexpr uint64_t kRiffLimit = 1ull << 30;

// The super index has room for this many RIFFs: 256 GiB a run. A run
// that would need more stops taking frames and says so.
inline constexpr uint32_t kSuperEntries = 256;

inline constexpr uint32_t kDmlhBytes = 248;     // OpenDML's dmlh, as written by everyone

// Bytes from the file's start to the first frame chunk: the header up to
// and including the movi LIST's own 12 bytes. Fixed.
inline constexpr uint64_t kHeaderBytes =
    12 +                                  // RIFF size 'AVI '
    12 +                                  // LIST size 'hdrl'
    8 + 56 +                              // avih
    12 +                                  // LIST size 'strl'
    8 + 56 +                              // strh
    8 + 40 +                              // strf
    8 + 24 + 16ull * kSuperEntries +      // indx
    12 +                                  // LIST size 'odml'
    8 + kDmlhBytes +                      // dmlh
    12;                                   // LIST size 'movi'

// Where the movi LIST of the first RIFF begins (its 'LIST').
inline constexpr uint64_t kMovi0ListAt = kHeaderBytes - 12;

// One standard index (ix00) for k frames, and one idx1, chunk headers
// included.
inline constexpr uint64_t StdIndexBytes(uint64_t k) { return 8 + 24 + 8 * k; }
inline constexpr uint64_t Idx1Bytes(uint64_t k)     { return 8 + 16 * k; }

// Everything about the layout, from the frame size and the RIFF limit.
struct Geometry {
    int      width = 0, height = 0;
    uint64_t frameBytes = 0;    // one frame's pixels
    uint64_t chunkBytes = 0;    // its 00db chunk: 8 + frame + pad to even
    uint64_t riffLimit = kRiffLimit;
    uint64_t perFirst = 0;      // frames the first RIFF holds when full
    uint64_t perLater = 0;      // frames each later RIFF holds when full
    uint64_t firstEnd = 0;      // where a full first RIFF ends (its idx1 included)
    uint64_t laterSpan = 0;     // bytes of a full later RIFF
    bool     ok = false;
    std::string why;            // when !ok
};

inline Geometry MakeGeometry(int width, int height, uint64_t riffLimit = kRiffLimit) {
    Geometry g;
    g.width = width; g.height = height; g.riffLimit = riffLimit;
    if (width <= 0 || height <= 0) { g.why = "the frame has no size"; return g; }
    g.frameBytes = (uint64_t)width * (uint64_t)height;
    g.chunkBytes = 8 + g.frameBytes + (g.frameBytes & 1);
    if (g.frameBytes > 0xFFFFFFF0ull) { g.why = "one frame is larger than an AVI chunk can hold"; return g; }
    // First RIFF: header + k chunks + ix00(k) + idx1(k) <= limit.
    const uint64_t perFrame0 = g.chunkBytes + 8 + 16;
    const uint64_t fixed0 = kHeaderBytes + StdIndexBytes(0) + Idx1Bytes(0);
    g.perFirst = riffLimit > fixed0 ? (riffLimit - fixed0) / perFrame0 : 0;
    // Later RIFF: 24 bytes of RIFF and LIST headers + k chunks + ix00(k).
    const uint64_t perFrameX = g.chunkBytes + 8;
    const uint64_t fixedX = 24 + StdIndexBytes(0);
    g.perLater = riffLimit > fixedX ? (riffLimit - fixedX) / perFrameX : 0;
    if (g.perFirst < 1 || g.perLater < 1) { g.why = "one frame does not fit in a RIFF"; return g; }
    g.firstEnd = kHeaderBytes + g.perFirst * g.chunkBytes + StdIndexBytes(g.perFirst) + Idx1Bytes(g.perFirst);
    g.laterSpan = 24 + g.perLater * g.chunkBytes + StdIndexBytes(g.perLater);
    g.ok = true;
    return g;
}

// The most frames a run can hold: the super index's room.
inline uint64_t MaxFrames(const Geometry& g) {
    return g.ok ? g.perFirst + (uint64_t)(kSuperEntries - 1) * g.perLater : 0;
}

// Which RIFF frame i is in, and its place within it.
inline uint64_t RiffOf(const Geometry& g, uint64_t i) {
    return i < g.perFirst ? 0 : 1 + (i - g.perFirst) / g.perLater;
}
inline uint64_t IndexInRiff(const Geometry& g, uint64_t i) {
    return i < g.perFirst ? i : (i - g.perFirst) % g.perLater;
}
// Where RIFF r begins ('RIFF').
inline uint64_t RiffStart(const Geometry& g, uint64_t r) {
    return r == 0 ? 0 : g.firstEnd + (r - 1) * g.laterSpan;
}
// Where RIFF r's first frame chunk begins.
inline uint64_t RiffFramesAt(const Geometry& g, uint64_t r) {
    return r == 0 ? kHeaderBytes : RiffStart(g, r) + 24;
}
// Where frame i's chunk begins ('00db'); its pixels are 8 bytes on.
inline uint64_t FrameAt(const Geometry& g, uint64_t i) {
    return RiffFramesAt(g, RiffOf(g, i)) + IndexInRiff(g, i) * g.chunkBytes;
}
// How many RIFFs n frames take (at least 1: an empty run is one RIFF).
inline uint64_t RiffCount(const Geometry& g, uint64_t n) {
    return n <= g.perFirst ? 1 : 1 + (n - g.perFirst + g.perLater - 1) / g.perLater;
}
// How many of n frames RIFF r holds.
inline uint64_t FramesInRiff(const Geometry& g, uint64_t n, uint64_t r) {
    if (r == 0) return n < g.perFirst ? n : g.perFirst;
    if (n <= g.perFirst) return 0;
    const uint64_t before = g.perFirst + (r - 1) * g.perLater;
    if (n <= before) return 0;
    const uint64_t left = n - before;
    return left < g.perLater ? left : g.perLater;
}
// Where RIFF r's ix00 begins, holding k frames.
inline uint64_t StdIndexAt(const Geometry& g, uint64_t r, uint64_t k) {
    return RiffFramesAt(g, r) + k * g.chunkBytes;
}
// Where RIFF r ends, holding k frames.
inline uint64_t RiffEnd(const Geometry& g, uint64_t r, uint64_t k) {
    return StdIndexAt(g, r, k) + StdIndexBytes(k) + (r == 0 ? Idx1Bytes(k) : 0);
}
// The finished file's length for n frames.
inline uint64_t FileBytes(const Geometry& g, uint64_t n) {
    const uint64_t last = RiffCount(g, n) - 1;
    return RiffEnd(g, last, FramesInRiff(g, n, last));
}
// The end of the last whole frame of n (where the last RIFF's index goes).
inline uint64_t FramesEnd(const Geometry& g, uint64_t n) {
    const uint64_t last = RiffCount(g, n) - 1;
    return StdIndexAt(g, last, FramesInRiff(g, n, last));
}

// How many whole frames a file of `size` bytes holds, by the layout.
// Frames after a full RIFF count only once its index is complete, since
// the writer writes that index before the next RIFF's first frame.
inline uint64_t FramesOnDisk(const Geometry& g, uint64_t size) {
    if (!g.ok || size < kHeaderBytes) return 0;
    uint64_t k = (size - kHeaderBytes) / g.chunkBytes;
    if (k < g.perFirst) return k;
    uint64_t count = g.perFirst;
    if (size < g.firstEnd) return count;
    for (uint64_t r = 1; r < kSuperEntries; ++r) {
        const uint64_t at = RiffFramesAt(g, r);
        if (size < at) return count;
        k = (size - at) / g.chunkBytes;
        if (k < g.perLater) return count + k;
        count += g.perLater;
        if (size < RiffStart(g, r) + g.laterSpan) return count;
    }
    return count;
}

// ── Little-endian building blocks ───────────────────────────
namespace detail {
inline void Put16(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8));
}
inline void Put32(std::vector<uint8_t>& b, uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(v >> (8 * i)));
}
inline void Put64(std::vector<uint8_t>& b, uint64_t v) {
    for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(v >> (8 * i)));
}
inline void PutCC(std::vector<uint8_t>& b, const char* cc) {
    for (int i = 0; i < 4; ++i) b.push_back((uint8_t)cc[i]);
}
inline void Zeros(std::vector<uint8_t>& b, size_t n) { b.insert(b.end(), n, 0); }
inline uint32_t Clamp32(uint64_t v) { return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)v; }

inline bool Seek(FILE* f, uint64_t at) {
#ifdef _MSC_VER
    return _fseeki64(f, (long long)at, SEEK_SET) == 0;
#else
    return fseeko(f, (off_t)at, SEEK_SET) == 0;
#endif
}
inline bool WriteAt(FILE* f, uint64_t at, const std::vector<uint8_t>& b) {
    return Seek(f, at) && (b.empty() || std::fwrite(b.data(), 1, b.size(), f) == b.size());
}
} // namespace detail

// The nominal rate, as AVI keeps it: rate / scale frames a second.
struct Rate {
    uint32_t rate = 30000, scale = 1000;    // 30 fps until measured
    double Fps() const { return scale ? (double)rate / scale : 0.0; }
};

// The mean rate of a run from its first and last frame times (100 ns
// ticks) and its frame count. Under two frames, or times that go
// nowhere, it stays at 30 fps: a player needs some rate, and the true
// times are in the sidecar.
inline Rate RateFromTicks(int64_t firstTicks, int64_t lastTicks, uint64_t n) {
    Rate r;
    if (n < 2 || lastTicks <= firstTicks) return r;
    const double fps = (double)(n - 1) * 1.0e7 / (double)(lastTicks - firstTicks);
    if (!(fps > 0.0) || fps > 100000.0) return r;
    r.rate = (uint32_t)std::lround(fps * 1000.0);
    if (r.rate == 0) r.rate = 1;
    return r;
}

// The header, from the file's start through the first movi LIST's 12
// bytes, for a run of n frames. `finished` says whether the indexes are
// written: the live patch during a run has none yet, so the first RIFF's
// size and its movi LIST then cover only the frames.
inline std::vector<uint8_t> BuildHeader(const Geometry& g, uint64_t n, const Rate& rate, bool finished) {
    using namespace detail;
    std::vector<uint8_t> b;
    b.reserve((size_t)kHeaderBytes);
    const uint64_t n0 = FramesInRiff(g, n, 0);
    const uint64_t riffs = RiffCount(g, n);
    const uint64_t end0 = finished ? RiffEnd(g, 0, n0) : kHeaderBytes + n0 * g.chunkBytes;
    const uint64_t movi0End = finished ? StdIndexAt(g, 0, n0) + StdIndexBytes(n0) : kHeaderBytes + n0 * g.chunkBytes;
    const double fps = rate.Fps() > 0 ? rate.Fps() : 30.0;
    const uint32_t usPerFrame = (uint32_t)std::lround(1.0e6 / fps);
    const uint32_t bufSize = Clamp32(g.chunkBytes);

    PutCC(b, "RIFF"); Put32(b, Clamp32(end0 - 8)); PutCC(b, "AVI ");
    const uint32_t hdrlBytes = (uint32_t)(kMovi0ListAt - 12 - 8);   // from 'hdrl' to the end of odml
    PutCC(b, "LIST"); Put32(b, hdrlBytes); PutCC(b, "hdrl");

    // avih: MainAVIHeader
    PutCC(b, "avih"); Put32(b, 56);
    Put32(b, usPerFrame);
    Put32(b, Clamp32((uint64_t)std::llround(fps * (double)g.chunkBytes)));   // dwMaxBytesPerSec
    Put32(b, 0);                     // dwPaddingGranularity
    Put32(b, 0x10);                  // AVIF_HASINDEX
    Put32(b, (uint32_t)n0);          // dwTotalFrames: the first RIFF's, by the OpenDML rule
    Put32(b, 0);                     // dwInitialFrames
    Put32(b, 1);                     // dwStreams
    Put32(b, bufSize);               // dwSuggestedBufferSize
    Put32(b, (uint32_t)g.width);
    Put32(b, (uint32_t)g.height);
    Zeros(b, 16);                    // dwReserved[4]

    const uint32_t strlBytes = 4 + (8 + 56) + (8 + 40) + (8 + 24 + 16 * kSuperEntries);
    PutCC(b, "LIST"); Put32(b, strlBytes); PutCC(b, "strl");

    // strh: AVIStreamHeader
    PutCC(b, "strh"); Put32(b, 56);
    PutCC(b, "vids"); PutCC(b, "Y800");
    Put32(b, 0);                     // dwFlags
    Put16(b, 0); Put16(b, 0);        // wPriority, wLanguage
    Put32(b, 0);                     // dwInitialFrames
    Put32(b, rate.scale); Put32(b, rate.rate);
    Put32(b, 0);                     // dwStart
    Put32(b, Clamp32(n));            // dwLength: every frame
    Put32(b, bufSize);
    Put32(b, 0xFFFFFFFFu);           // dwQuality: default
    Put32(b, 0);                     // dwSampleSize: varies by chunk (video)
    Put16(b, 0); Put16(b, 0);        // rcFrame
    Put16(b, (uint16_t)g.width); Put16(b, (uint16_t)g.height);

    // strf: BITMAPINFOHEADER, Y800 (8-bit grey, top-down)
    PutCC(b, "strf"); Put32(b, 40);
    Put32(b, 40);
    Put32(b, (uint32_t)g.width);
    Put32(b, (uint32_t)g.height);
    Put16(b, 1);                     // biPlanes
    Put16(b, 8);                     // biBitCount
    PutCC(b, "Y800");                // biCompression
    Put32(b, Clamp32(g.frameBytes)); // biSizeImage
    Put32(b, 0); Put32(b, 0);        // pixels per metre
    Put32(b, 0); Put32(b, 0);        // biClrUsed, biClrImportant

    // indx: AVISUPERINDEX, one entry per RIFF that exists
    PutCC(b, "indx"); Put32(b, 24 + 16 * kSuperEntries);
    Put16(b, 4);                     // wLongsPerEntry
    b.push_back(0);                  // bIndexSubType
    b.push_back(0);                  // bIndexType: AVI_INDEX_OF_INDEXES
    const uint32_t inUse = finished ? (uint32_t)riffs : 0;
    Put32(b, inUse);
    PutCC(b, "00db");
    Zeros(b, 12);                    // dwReserved[3]
    for (uint32_t r = 0; r < kSuperEntries; ++r) {
        if (r < inUse) {
            const uint64_t k = FramesInRiff(g, n, r);
            Put64(b, StdIndexAt(g, r, k));
            Put32(b, (uint32_t)StdIndexBytes(k));
            Put32(b, (uint32_t)k);
        } else {
            Zeros(b, 16);
        }
    }

    PutCC(b, "LIST"); Put32(b, 4 + 8 + kDmlhBytes); PutCC(b, "odml");
    PutCC(b, "dmlh"); Put32(b, kDmlhBytes);
    Put32(b, Clamp32(n));            // dwTotalFrames: the true count
    Zeros(b, kDmlhBytes - 4);

    PutCC(b, "LIST"); Put32(b, Clamp32(movi0End - (kMovi0ListAt + 8))); PutCC(b, "movi");
    return b;
}

// RIFF r's standard index (ix00) for k frames. Offsets are from the
// RIFF's start to each frame's pixels.
inline std::vector<uint8_t> BuildStdIndex(const Geometry& g, uint64_t r, uint64_t k) {
    using namespace detail;
    std::vector<uint8_t> b;
    b.reserve((size_t)StdIndexBytes(k));
    PutCC(b, "ix00"); Put32(b, (uint32_t)(StdIndexBytes(k) - 8));
    Put16(b, 2);                     // wLongsPerEntry
    b.push_back(0);                  // bIndexSubType
    b.push_back(1);                  // bIndexType: AVI_INDEX_OF_CHUNKS
    Put32(b, (uint32_t)k);
    PutCC(b, "00db");
    const uint64_t base = RiffStart(g, r);
    Put64(b, base);                  // qwBaseOffset
    Put32(b, 0);                     // dwReserved3
    const uint64_t first = RiffFramesAt(g, r);
    for (uint64_t j = 0; j < k; ++j) {
        Put32(b, (uint32_t)(first + j * g.chunkBytes + 8 - base));
        Put32(b, (uint32_t)g.frameBytes);    // top bit clear: every frame a key frame
    }
    return b;
}

// The AVI 1.0 index of the first RIFF's k frames: offsets from the
// 'movi' FOURCC, the usual reading.
inline std::vector<uint8_t> BuildIdx1(const Geometry& g, uint64_t k) {
    using namespace detail;
    std::vector<uint8_t> b;
    b.reserve((size_t)Idx1Bytes(k));
    PutCC(b, "idx1"); Put32(b, (uint32_t)(16 * k));
    const uint64_t moviCC = kMovi0ListAt + 8;
    for (uint64_t j = 0; j < k; ++j) {
        PutCC(b, "00db");
        Put32(b, 0x10);              // AVIIF_KEYFRAME
        Put32(b, (uint32_t)(kHeaderBytes + j * g.chunkBytes - moviCC));
        Put32(b, (uint32_t)g.frameBytes);
    }
    return b;
}

// A later RIFF's own 24 bytes, for k frames. Written provisional (k = a
// full RIFF) as the RIFF opens; Finish() puts the real count in.
inline std::vector<uint8_t> BuildLaterRiffHeader(const Geometry& g, uint64_t r, uint64_t k) {
    using namespace detail;
    std::vector<uint8_t> b;
    const uint64_t start = RiffStart(g, r), end = RiffEnd(g, r, k);
    PutCC(b, "RIFF"); Put32(b, (uint32_t)(end - start - 8)); PutCC(b, "AVIX");
    PutCC(b, "LIST"); Put32(b, (uint32_t)(end - (start + 12) - 8)); PutCC(b, "movi");
    return b;
}

// A frame chunk's 8-byte header.
inline std::vector<uint8_t> BuildFrameChunkHeader(const Geometry& g) {
    using namespace detail;
    std::vector<uint8_t> b;
    PutCC(b, "00db"); Put32(b, (uint32_t)g.frameBytes);
    return b;
}

// RIFF r's index, written where it goes, for k frames: ix00, and idx1
// after it in the first RIFF. The writer calls this as a RIFF fills;
// Finish() calls it for every RIFF.
inline bool WriteRiffIndex(FILE* f, const Geometry& g, uint64_t r, uint64_t k) {
    bool ok = detail::WriteAt(f, StdIndexAt(g, r, k), BuildStdIndex(g, r, k));
    if (r == 0) ok = std::fwrite(BuildIdx1(g, k).data(), 1, (size_t)Idx1Bytes(k), f) == Idx1Bytes(k) && ok;
    return ok;
}

// Finishes a file holding n whole frames in place: every RIFF's index
// and sizes, then the header. The caller cuts the file to FileBytes(g, n)
// afterwards (anything past it is a torn frame or an old index). Doing it
// twice writes the same bytes, so a crash during it is finished again
// by the next launch.
inline bool Finish(FILE* f, const Geometry& g, uint64_t n, const Rate& rate) {
    if (!f || !g.ok) return false;
    bool ok = true;
    const uint64_t riffs = RiffCount(g, n);
    for (uint64_t r = 0; r < riffs; ++r) {
        const uint64_t k = FramesInRiff(g, n, r);
        if (r > 0) ok = detail::WriteAt(f, RiffStart(g, r), BuildLaterRiffHeader(g, r, k)) && ok;
        ok = WriteRiffIndex(f, g, r, k) && ok;
    }
    ok = detail::WriteAt(f, 0, BuildHeader(g, n, rate, /*finished=*/true)) && ok;
    ok = std::fflush(f) == 0 && ok;
    return ok;
}

} // namespace raduk::core::avi
