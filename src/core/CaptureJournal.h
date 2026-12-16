#pragma once
// ============================================================
// CaptureJournal.h — roadmap item 1 (2026-12-13): what a run has
// captured, on disk as it is captured
//
// A SER's timestamp trailer and a FITS cube's FRAMES table can only be
// written at the end, after the last frame. Until then the stamps lived
// in RAM, so an app closed mid-write, a crash, or a STOP whose drain
// never finished left a night's frames with no times on them, and no
// observation record either.
//
// Now every run keeps a journal beside its file while it records:
//
//   <capture>.journal       32-byte header, then one 16-byte entry per
//                           frame (its UTC stamp in SER ticks, its
//                           sharpness, its index), appended and flushed
//                           to the OS as each frame is written. A crash
//                           of the app loses nothing the OS was handed;
//                           a torn last entry is ignored on read.
//   <capture>.journal.obs   the observation record as it stood at the
//                           start of the run (CaptureManager).
//
// On a clean finish both are removed once the file and its records are
// complete. Any found later mark a run that did not finish, and
// CaptureRecovery.h rebuilds it from them. Pure: the standard library
// only (and the CRT's share modes on Windows).
// ============================================================

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>
#ifdef _WIN32
#include <share.h>
#endif

namespace raduk::core::journal {

// Phase 147: AVI = 2 (AVIFormat.h's fixed layout lets recovery rebuild it).
enum class Format : uint32_t { SER = 0, FITS = 1, AVI = 2 };

#pragma pack(push, 1)
struct Header {
    char     magic[8];      // "RDKJRNL1"
    uint32_t format;        // Format
    int32_t  width;
    int32_t  height;
    int32_t  bitDepth;
    int32_t  bayer;         // 1 = Bayer RGGB, 0 = mono
    uint32_t frameBytes;    // bytes each frame takes in the capture file
};
struct Entry {
    int64_t  ticks;         // UTC, 100 ns since 0001-01-01 (SER ticks)
    float    sharpness;     // 0-100, 0 = unknown
    uint32_t index;         // frame number, from 0
};
#pragma pack(pop)
static_assert(sizeof(Header) == 32, "journal header is 32 bytes");
static_assert(sizeof(Entry) == 16, "journal entry is 16 bytes");

inline constexpr char kMagic[8] = {'R', 'D', 'K', 'J', 'R', 'N', 'L', '1'};
inline constexpr const char* kSuffix    = ".journal";
inline constexpr const char* kObsSuffix = ".journal.obs";

inline std::string PathFor(const std::string& capture)       { return capture + kSuffix; }
inline std::string RecordPathFor(const std::string& capture) { return capture + kObsSuffix; }

// Both journal files of a capture, gone. Safe when neither exists.
inline void Remove(const std::string& capture) {
    std::error_code ec;
    std::filesystem::remove(PathFor(capture), ec);
    std::filesystem::remove(RecordPathFor(capture), ec);
}

// Moves both journal files along with a capture that was renamed
// (the WinJUPOS name), so a crash after the rename still finds them.
inline void Rename(const std::string& from, const std::string& to) {
    std::error_code ec;
    if (std::filesystem::exists(PathFor(from), ec))
        std::filesystem::rename(PathFor(from), PathFor(to), ec);
    if (std::filesystem::exists(RecordPathFor(from), ec))
        std::filesystem::rename(RecordPathFor(from), RecordPathFor(to), ec);
}

// Opens a file so that no other process may write it while it is open.
// That is how recovery tells a journal still being written (another
// copy of the app recording into the same folder) from one left behind.
inline FILE* OpenExclusive(const std::string& path, const char* mode) {
#ifdef _WIN32
    return _fsopen(path.c_str(), mode, _SH_DENYWR);
#else
    return std::fopen(path.c_str(), mode);
#endif
}

// True when some process holds the file open for writing.
inline bool InUse(const std::string& path) {
#ifdef _WIN32
    FILE* f = _fsopen(path.c_str(), "r+b", _SH_DENYNO);
    if (!f) return std::filesystem::exists(path);
    std::fclose(f);
    return false;
#else
    (void)path;
    return false;
#endif
}

class Writer {
public:
    Writer() = default;
    ~Writer() { Close(false); }
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;

    bool Open(const std::string& capture, Format fmt, int width, int height,
              int bitDepth, bool bayer, uint32_t frameBytes) {
        Close(false);
        m_capture = capture;
        m_failed = false;
        m_count = 0;
        m_file = OpenExclusive(PathFor(capture), "wb");
        if (!m_file) { m_failed = true; return false; }
        Header h{};
        std::memcpy(h.magic, kMagic, sizeof(h.magic));
        h.format = (uint32_t)fmt;
        h.width = width; h.height = height; h.bitDepth = bitDepth;
        h.bayer = bayer ? 1 : 0;
        h.frameBytes = frameBytes;
        if (std::fwrite(&h, sizeof(h), 1, m_file) != 1 || std::fflush(m_file) != 0) {
            m_failed = true;
            return false;
        }
        return true;
    }

    // One frame, after its pixels were handed to the capture file. Flushed
    // at once: 16 bytes a frame is nothing beside the frame itself, and it
    // is what lets a crash keep every stamp the OS has.
    bool Add(int64_t ticks, float sharpness) {
        if (!m_file || m_failed) return false;
        Entry e{ticks, sharpness, m_count};
        if (std::fwrite(&e, sizeof(e), 1, m_file) != 1 || std::fflush(m_file) != 0) {
            m_failed = true;
            return false;
        }
        ++m_count;
        return true;
    }

    // Closes the journal. keep = false removes it (and the run's opening
    // record): the capture is complete and nothing needs rebuilding.
    void Close(bool keep) {
        if (m_file) { std::fclose(m_file); m_file = nullptr; }
        if (!keep && !m_capture.empty()) Remove(m_capture);
        m_capture.clear();
    }

    bool     IsOpen() const { return m_file != nullptr; }
    bool     Failed() const { return m_failed; }
    uint32_t Count()  const { return m_count; }

private:
    FILE*       m_file = nullptr;
    std::string m_capture;
    uint32_t    m_count = 0;
    bool        m_failed = false;
};

struct Contents {
    bool               ok = false;
    std::string        why;
    Header             header{};
    std::vector<Entry> entries;
    bool               tornTail = false;   // a partial last entry was ignored
};

// Reads a journal. Entries stop at the first that is torn or out of
// order (its index is not the next), so a damaged tail never invents a
// frame.
inline Contents Read(const std::string& journalPath) {
    Contents c;
    FILE* f = std::fopen(journalPath.c_str(), "rb");
    if (!f) { c.why = "cannot open the journal"; return c; }
    if (std::fread(&c.header, sizeof(c.header), 1, f) != 1 ||
        std::memcmp(c.header.magic, kMagic, sizeof(kMagic)) != 0) {
        std::fclose(f);
        c.why = "not a RadukCapture journal";
        return c;
    }
    if (c.header.width <= 0 || c.header.height <= 0 || c.header.frameBytes == 0 ||
        (c.header.bitDepth != 8 && c.header.bitDepth != 16) || c.header.format > 2) {
        std::fclose(f);
        c.why = "the journal's header is not valid";
        return c;
    }
    Entry e{};
    size_t got;
    while ((got = std::fread(&e, 1, sizeof(e), f)) == sizeof(e)) {
        if (e.index != (uint32_t)c.entries.size()) { c.tornTail = true; break; }
        c.entries.push_back(e);
    }
    if (got != 0 && got != sizeof(e)) c.tornTail = true;
    std::fclose(f);
    c.ok = true;
    return c;
}

} // namespace raduk::core::journal
