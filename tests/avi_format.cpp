// ============================================================
//  The AVI layout, with no Windows in it
//
//  Phase 147. core/AVIFormat.h decides where every byte of an
//  OpenDML AVI goes from the frame size alone. Files are built here
//  the way AVIWriter builds them (live header, frames, each RIFF's
//  index as the next one opens, Finish at the end), then parsed back
//  with a reader local to this file that knows only the RIFF and
//  OpenDML rules: chunk sizes nest and add up, both indexes find
//  every frame, and every pixel comes back.
//
//  The second half is crash recovery: a run cut off at any byte is
//  finished from what is on disk, and the result is the same file
//  a clean Close would have written.
//
//  What cannot be gated here: whether AutoStakkert, PIPP and
//  VirtualDub open the file. That is a clear-night checklist item.
// ============================================================

#include "core/AVIFormat.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
    printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) g_fail++;
}

static uint8_t Px(uint64_t frame, uint64_t i) { return (uint8_t)(frame * 37 + i * 11 + 5); }

// ── Building a file the writer's way ───────────────────────

static std::string TempPath(const char* name) {
    std::error_code ec;
    auto d = std::filesystem::temp_directory_path(ec);
    if (ec) d = ".";
    return (d / name).string();
}

// Writes n frames as AVIWriter does; when `finish` is false the run
// stops dead after `n` frames plus `tornBytes` of the next one.
static bool BuildFile(const std::string& path, const avi::Geometry& g, uint64_t n,
                      bool finish, uint64_t tornBytes = 0, avi::Rate rate = {}) {
    FILE* f = std::fopen(path.c_str(), "w+b");
    if (!f) return false;
    bool ok = avi::detail::WriteAt(f, 0, avi::BuildHeader(g, 0, rate, false));
    std::vector<uint8_t> px((size_t)g.frameBytes);
    for (uint64_t i = 0; i <= n; ++i) {
        const bool torn = (i == n);
        if (torn && tornBytes == 0) break;
        const uint64_t r = avi::RiffOf(g, i);
        if (r > 0 && avi::IndexInRiff(g, i) == 0) {
            const uint64_t prev = r - 1;
            ok = avi::WriteRiffIndex(f, g, prev, prev == 0 ? g.perFirst : g.perLater) && ok;
            ok = avi::detail::WriteAt(f, avi::RiffStart(g, r), avi::BuildLaterRiffHeader(g, r, g.perLater)) && ok;
        }
        for (uint64_t j = 0; j < g.frameBytes; ++j) px[(size_t)j] = Px(i, j);
        std::vector<uint8_t> chunk = avi::BuildFrameChunkHeader(g);
        chunk.insert(chunk.end(), px.begin(), px.end());
        if (g.frameBytes & 1) chunk.push_back(0);
        if (torn) chunk.resize((size_t)(tornBytes < chunk.size() ? tornBytes : chunk.size() - 1));
        ok = avi::detail::WriteAt(f, avi::FrameAt(g, i), chunk) && ok;
    }
    if (finish) ok = avi::Finish(f, g, n, rate) && ok;
    std::fclose(f);
    return ok;
}

static std::vector<uint8_t> ReadAll(const std::string& p, uint64_t limit = ~0ull) {
    std::vector<uint8_t> out;
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return out;
    uint8_t buf[65536];
    size_t got;
    while ((got = std::fread(buf, 1, sizeof(buf), f)) > 0) out.insert(out.end(), buf, buf + got);
    std::fclose(f);
    if (out.size() > limit) out.resize((size_t)limit);
    return out;
}

// ── A reader that knows RIFF and OpenDML, not AVIFormat.h ───

static uint16_t R16(const std::vector<uint8_t>& b, uint64_t at) {
    return at + 2 <= b.size() ? (uint16_t)(b[at] | b[at + 1] << 8) : 0;
}
static uint32_t R32(const std::vector<uint8_t>& b, uint64_t at) {
    return at + 4 <= b.size() ? (uint32_t)R16(b, at) | (uint32_t)R16(b, at + 2) << 16 : 0;
}
static uint64_t R64(const std::vector<uint8_t>& b, uint64_t at) {
    return (uint64_t)R32(b, at) | (uint64_t)R32(b, at + 4) << 32;
}
static std::string CC(const std::vector<uint8_t>& b, uint64_t at) {
    return at + 4 <= b.size() ? std::string((const char*)b.data() + at, 4) : std::string("????");
}

struct Parsed {
    bool ok = false;
    std::string why;
    uint32_t width = 0, height = 0, avihFrames = 0, strhLength = 0, dmlhFrames = 0;
    uint32_t rate = 0, scale = 0, usPerFrame = 0;
    std::string handler, compression;
    uint16_t bitCount = 0;
    int32_t  biHeight = 0;
    std::vector<uint64_t> riffStarts;
    std::vector<uint64_t> byIdx1;     // pixel offsets from idx1 (first RIFF)
    std::vector<uint64_t> bySuper;    // pixel offsets via indx -> ix00
    std::vector<uint64_t> byWalk;     // pixel offsets by walking every movi
    uint32_t frameBytes = 0;
};

static void Fail(Parsed& p, const std::string& why) { if (p.ok) { p.ok = false; p.why = why; } }

// Walks the chunks of [at, end): every size must land inside.
static void WalkMovi(const std::vector<uint8_t>& b, uint64_t at, uint64_t end, Parsed& p) {
    while (at + 8 <= end) {
        const std::string id = CC(b, at);
        const uint32_t sz = R32(b, at + 4);
        if (at + 8 + sz > end) { Fail(p, "a chunk in movi runs past its LIST"); return; }
        if (id == "00db") p.byWalk.push_back(at + 8);
        else if (id != "ix00" && id != "JUNK") { Fail(p, "unexpected chunk " + id + " in movi"); return; }
        at += 8 + sz + (sz & 1);
    }
    if (at != end) Fail(p, "movi does not end on a chunk boundary");
}

static Parsed Parse(const std::vector<uint8_t>& b) {
    Parsed p;
    p.ok = true;
    uint64_t at = 0;
    uint64_t moviCC = 0;
    std::vector<std::pair<uint64_t, uint32_t>> superEntries;
    while (at < b.size()) {
        if (at + 12 > b.size() || CC(b, at) != "RIFF") { Fail(p, "the file is not RIFFs end to end"); return p; }
        const uint32_t sz = R32(b, at + 4);
        const uint64_t end = at + 8 + sz;
        if (end > b.size()) { Fail(p, "a RIFF runs past the file"); return p; }
        const std::string form = CC(b, at + 8);
        if (p.riffStarts.empty() ? form != "AVI " : form != "AVIX") { Fail(p, "RIFF form " + form); return p; }
        p.riffStarts.push_back(at);
        uint64_t c = at + 12;
        while (c + 8 <= end) {
            const std::string id = CC(b, c);
            const uint32_t csz = R32(b, c + 4);
            const uint64_t cend = c + 8 + csz;
            if (cend > end) { Fail(p, "a chunk runs past its RIFF"); return p; }
            if (id == "LIST" && CC(b, c + 8) == "hdrl") {
                uint64_t h = c + 12;
                while (h + 8 <= cend) {
                    const std::string hid = CC(b, h);
                    const uint32_t hsz = R32(b, h + 4);
                    if (h + 8 + hsz > cend) { Fail(p, "a chunk runs past hdrl"); return p; }
                    if (hid == "avih") {
                        p.usPerFrame = R32(b, h + 8);
                        p.avihFrames = R32(b, h + 8 + 16);
                        p.width = R32(b, h + 8 + 32);
                        p.height = R32(b, h + 8 + 36);
                    } else if (hid == "LIST" && CC(b, h + 8) == "strl") {
                        uint64_t s = h + 12;
                        while (s + 8 <= h + 8 + hsz) {
                            const std::string sid = CC(b, s);
                            const uint32_t ssz = R32(b, s + 4);
                            if (sid == "strh") {
                                if (CC(b, s + 8) != "vids") Fail(p, "the stream is not video");
                                p.handler = CC(b, s + 12);
                                p.scale = R32(b, s + 8 + 20);
                                p.rate = R32(b, s + 8 + 24);
                                p.strhLength = R32(b, s + 8 + 32);
                            } else if (sid == "strf") {
                                p.biHeight = (int32_t)R32(b, s + 8 + 8);
                                p.bitCount = R16(b, s + 8 + 14);
                                p.compression = CC(b, s + 8 + 16);
                            } else if (sid == "indx") {
                                const uint32_t inUse = R32(b, s + 8 + 4);
                                if (R16(b, s + 8) != 4 || b[s + 8 + 3] != 0) Fail(p, "indx is not a super index");
                                for (uint32_t e = 0; e < inUse; ++e)
                                    superEntries.push_back({ R64(b, s + 8 + 24 + 16 * e),
                                                             R32(b, s + 8 + 24 + 16 * e + 12) });
                            }
                            s += 8 + ssz + (ssz & 1);
                        }
                    } else if (hid == "LIST" && CC(b, h + 8) == "odml") {
                        if (CC(b, h + 12) == "dmlh") p.dmlhFrames = R32(b, h + 20);
                    }
                    h += 8 + hsz + (hsz & 1);
                }
                if (h != cend) Fail(p, "hdrl does not end on a chunk boundary");
            } else if (id == "LIST" && CC(b, c + 8) == "movi") {
                if (p.riffStarts.size() == 1) moviCC = c + 8;
                WalkMovi(b, c + 12, cend, p);
            } else if (id == "idx1") {
                if (p.riffStarts.size() != 1) Fail(p, "idx1 outside the first RIFF");
                for (uint64_t e = 0; e + 16 <= csz; e += 16) {
                    if (CC(b, c + 8 + e) != "00db") Fail(p, "idx1 names another stream");
                    // offset is of the chunk header, from 'movi'
                    p.byIdx1.push_back(moviCC + R32(b, c + 8 + e + 8) + 8);
                    if (p.frameBytes == 0) p.frameBytes = R32(b, c + 8 + e + 12);
                }
            } else if (id != "JUNK") {
                Fail(p, "unexpected chunk " + id + " in a RIFF");
            }
            c = cend + (csz & 1);
        }
        if (c != end) Fail(p, "a RIFF does not end on a chunk boundary");
        at = end;
    }
    for (const auto& e : superEntries) {
        if (CC(b, e.first) != "ix00") { Fail(p, "a super index entry does not point at ix00"); continue; }
        const uint32_t count = R32(b, e.first + 12);
        if (count != e.second) Fail(p, "super index and ix00 disagree on the count");
        const uint64_t base = R64(b, e.first + 20);
        for (uint32_t j = 0; j < count; ++j) {
            p.bySuper.push_back(base + R32(b, e.first + 32 + 8 * j));
            if (R32(b, e.first + 32 + 8 * j + 4) & 0x80000000u) Fail(p, "a frame is not a key frame");
        }
    }
    return p;
}

static bool FramesMatch(const std::vector<uint8_t>& b, const std::vector<uint64_t>& at,
                        uint64_t n, uint64_t frameBytes) {
    if (at.size() != n) return false;
    for (uint64_t i = 0; i < n; ++i) {
        if (at[i] < 8 || at[i] + frameBytes > b.size()) return false;
        if (CC(b, at[i] - 8) != "00db" || R32(b, at[i] - 4) != frameBytes) return false;
        for (uint64_t j = 0; j < frameBytes; j += (frameBytes > 64 ? 7 : 1))
            if (b[(size_t)(at[i] + j)] != Px(i, j)) return false;
    }
    return true;
}

static void CheckFile(const char* label, const avi::Geometry& g, uint64_t n) {
    const std::string path = TempPath("raduk_avi_format.avi");
    Check(BuildFile(path, g, n, true), std::string(label) + ": built");
    const auto b = ReadAll(path);
    Check(b.size() == avi::FileBytes(g, n), std::string(label) + ": length is FileBytes");
    const Parsed p = Parse(b);
    Check(p.ok, std::string(label) + ": RIFF structure" + (p.ok ? "" : " (" + p.why + ")"));
    Check(p.riffStarts.size() == avi::RiffCount(g, n), std::string(label) + ": RIFF count");
    Check(p.width == (uint32_t)g.width && p.height == (uint32_t)g.height, std::string(label) + ": size in avih");
    Check(p.handler == "Y800" && p.compression == "Y800" && p.bitCount == 8 && p.biHeight > 0,
          std::string(label) + ": Y800 8-bit, top-down");
    Check(p.strhLength == n && p.dmlhFrames == n, std::string(label) + ": strh and dmlh count every frame");
    Check(p.avihFrames == avi::FramesInRiff(g, n, 0), std::string(label) + ": avih counts the first RIFF");
    Check(FramesMatch(b, p.byWalk, n, g.frameBytes), std::string(label) + ": every frame, walking movi");
    Check(FramesMatch(b, p.bySuper, n, g.frameBytes), std::string(label) + ": every frame, by the OpenDML index");
    const uint64_t n0 = avi::FramesInRiff(g, n, 0);
    std::vector<uint64_t> first(p.byWalk.begin(), p.byWalk.begin() + (size_t)(n0 < p.byWalk.size() ? n0 : p.byWalk.size()));
    Check(p.byIdx1 == first && (n0 == 0 || p.frameBytes == g.frameBytes),
          std::string(label) + ": idx1 finds the first RIFF's frames");
    std::remove(path.c_str());
}

int main() {
    printf("== Geometry\n");
    {
        const auto g = avi::MakeGeometry(640, 480);
        Check(g.ok, "640x480 fits");
        Check(g.chunkBytes == 8 + 640 * 480, "even frame: no pad");
        Check(avi::RiffEnd(g, 0, g.perFirst) <= avi::kRiffLimit, "a full first RIFF stays under 1 GiB");
        Check(avi::RiffEnd(g, 0, g.perFirst + 1) > avi::kRiffLimit, "one more frame would not");
        Check(g.laterSpan <= avi::kRiffLimit && g.laterSpan + g.chunkBytes + 8 > avi::kRiffLimit,
              "a full later RIFF is as big as it can be under 1 GiB");
        Check(avi::MaxFrames(g) > 800000, "room for over 800,000 VGA frames");
        const auto odd = avi::MakeGeometry(5, 3);
        Check(odd.ok && odd.chunkBytes == 8 + 15 + 1, "odd frame: padded to even");
        Check(!avi::MakeGeometry(0, 480).ok, "no width is refused");
        Check(!avi::MakeGeometry(64, 64, 4096).ok, "a RIFF smaller than the header is refused");
        Check(avi::kHeaderBytes % 2 == 0, "the header is even");
    }

    printf("== Rate\n");
    {
        const auto r = avi::RateFromTicks(0, 10000000, 101);   // 100 intervals in 1 s
        Check(r.rate == 100000 && r.scale == 1000, "100 frames in a second is 100 fps");
        Check(avi::RateFromTicks(0, 0, 5).rate == 30000, "no time between frames stays 30 fps");
        Check(avi::RateFromTicks(5, 10, 1).rate == 30000, "one frame stays 30 fps");
    }

    printf("== Small files, one RIFF\n");
    const auto small = avi::MakeGeometry(16, 8, 8192);
    Check(small.ok && small.perFirst > 5 && small.perLater > small.perFirst, "a small test RIFF limit");
    CheckFile("empty run", small, 0);
    CheckFile("one frame", small, 1);
    CheckFile("first RIFF but one", small, small.perFirst - 1);
    CheckFile("first RIFF exactly full", small, small.perFirst);

    printf("== OpenDML, several RIFFs\n");
    CheckFile("one frame into the second RIFF", small, small.perFirst + 1);
    CheckFile("second RIFF exactly full", small, small.perFirst + small.perLater);
    CheckFile("five RIFFs", small, small.perFirst + 3 * small.perLater + 7);
    const auto oddSmall = avi::MakeGeometry(5, 3, 6000);
    CheckFile("odd-sized frames over RIFFs", oddSmall, oddSmall.perFirst + 2 * oddSmall.perLater + 3);

    printf("== Header and index bytes\n");
    {
        const auto g = small;
        Check(avi::BuildHeader(g, 0, {}, false).size() == avi::kHeaderBytes, "the header is kHeaderBytes");
        Check(avi::BuildHeader(g, 999, {}, true).size() == avi::kHeaderBytes, "for any count");
        Check(avi::BuildStdIndex(g, 2, 9).size() == avi::StdIndexBytes(9), "ix00 is StdIndexBytes");
        Check(avi::BuildIdx1(g, 9).size() == avi::Idx1Bytes(9), "idx1 is Idx1Bytes");
        Check(avi::BuildLaterRiffHeader(g, 1, 3).size() == 24, "a later RIFF's header is 24 bytes");
    }

    printf("== A finish done twice is the same file\n");
    {
        const std::string path = TempPath("raduk_avi_twice.avi");
        const uint64_t n = small.perFirst + small.perLater + 2;
        BuildFile(path, small, n, true);
        const auto once = ReadAll(path);
        FILE* f = std::fopen(path.c_str(), "r+b");
        Check(f && avi::Finish(f, small, n, {}), "finish again");
        if (f) std::fclose(f);
        Check(ReadAll(path) == once, "the same bytes");
        std::remove(path.c_str());
    }

    printf("== Recovery: a run cut off anywhere is finished as Close would\n");
    {
        const std::string clean = TempPath("raduk_avi_clean.avi");
        const std::string cut   = TempPath("raduk_avi_cut.avi");
        const avi::Rate rate = avi::RateFromTicks(0, 20000000, 61);
        int bad = 0, cases = 0;
        const uint64_t edges[] = { 0, 1, 2, small.perFirst - 1, small.perFirst, small.perFirst + 1,
                                   small.perFirst + small.perLater - 1, small.perFirst + small.perLater,
                                   small.perFirst + small.perLater + 1, small.perFirst + 2 * small.perLater + 5 };
        for (uint64_t n : edges) {
            BuildFile(clean, small, n, true, 0, rate);
            const auto want = ReadAll(clean);
            for (uint64_t torn : { (uint64_t)0, (uint64_t)3, (uint64_t)8, small.chunkBytes - 1 }) {
                ++cases;
                BuildFile(cut, small, n, false, torn, rate);
                FILE* f = std::fopen(cut.c_str(), "r+b");
                if (!f) { ++bad; continue; }
                std::fseek(f, 0, SEEK_END);
                const uint64_t size = (uint64_t)std::ftell(f);
                const uint64_t found = avi::FramesOnDisk(small, size);
                const bool ok = found == n && avi::Finish(f, small, found, rate);
                std::fclose(f);
                // The recoverer then cuts the file to FileBytes; read only that far.
                if (!ok || ReadAll(cut, avi::FileBytes(small, found)) != want) {
                    ++bad;
                    printf("    n=%llu torn=%llu found=%llu\n", (unsigned long long)n,
                           (unsigned long long)torn, (unsigned long long)found);
                }
            }
        }
        Check(bad == 0, "every cut finishes to the clean file (" + std::to_string(cases) + " cuts)");
        Check(avi::FramesOnDisk(small, 10) == 0, "a file shorter than the header holds nothing");
        std::remove(clean.c_str());
        std::remove(cut.c_str());
    }

    if (g_fail == 0) printf("\nPASS\n"); else printf("\nFAIL: %d\n", g_fail);
    return g_fail == 0 ? 0 : 1;
}
