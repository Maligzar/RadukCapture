#pragma once
// ============================================================
// FileTail.h -- cut a capture file back to its last whole frame
//
// Debt C5 (2026-12-15). When a frame's write came up short (a USB disk
// dropping out, a full disk), SERWriter and FITSWriter returned false
// but left the partial bytes in the file. The run then stopped, Close()
// wrote the SER trailer or the FITS padding and table after those bytes,
// and every timestamp and table row landed at the wrong offset. Now the
// writer cuts the file back to the end of the last whole frame first.
//
// FrameWriteFn is the seam a test uses to make a write come up short;
// the app leaves it empty and fwrite is used.
// ============================================================

#include <cstdint>
#include <cstdio>
#include <functional>
#include <io.h>

namespace raduk::core {

using FrameWriteFn = std::function<size_t(const void* data, size_t bytes, FILE* f)>;

inline size_t WriteFrameBytes(const FrameWriteFn& fn, const void* data, size_t bytes, FILE* f) {
    return fn ? fn(data, bytes, f) : fwrite(data, 1, bytes, f);
}

// Cut f to `bytes` long and leave the position at its new end. False if
// either step failed; the file is then left as it is.
inline bool TruncateFileTo(FILE* f, int64_t bytes) {
    if (!f || bytes < 0) return false;
    fflush(f);
    if (_chsize_s(_fileno(f), bytes) != 0) return false;
    return _fseeki64(f, bytes, SEEK_SET) == 0;
}

} // namespace raduk::core
