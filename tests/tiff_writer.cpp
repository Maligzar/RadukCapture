// ============================================================
//  The TAKE TIFF still, written and read back
//
//  Phase 148. core/TiffWriter.h builds a baseline TIFF from one
//  frame. Every file here is read back with core/ImageRead.h, the
//  reader written to open other programs' TIFFs, which knows
//  nothing of the writer: size, depth, channels and every sample.
//  The tags a reader relies on are checked from the bytes as well.
//
//  The bilinear debayer is checked on mosaics whose answer is known:
//  a flat colour comes back flat, a present sample is kept exactly,
//  and the four Bayer patterns put red where they say.
//
//  What cannot be gated here: that Photoshop, GIMP or Siril open the
//  file as expected. That is a clear-night checklist item.
// ============================================================

#include "core/ImageRead.h"
#include "core/TiffWriter.h"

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

static tiff::Picture Mosaic(int w, int h, int bits, int seed) {
    tiff::Picture p;
    p.width = w; p.height = h; p.bits = bits; p.channels = 1;
    p.data.resize(p.Bytes());
    for (int i = 0; i < w * h; ++i) {
        const uint32_t v = (uint32_t)(i * 2654435761u + seed * 977u);
        if (bits == 16) { p.data[i * 2] = (uint8_t)v; p.data[i * 2 + 1] = (uint8_t)(v >> 13); }
        else p.data[i] = (uint8_t)(v >> 7);
    }
    return p;
}

static uint32_t Sample(const tiff::Picture& p, size_t k) {
    return p.bits == 16 ? (uint32_t)p.data[k * 2] | (uint32_t)p.data[k * 2 + 1] << 8 : p.data[k];
}

static bool SamePixels(const tiff::Picture& p, const imageread::Image& im) {
    if (im.w != p.width || im.h != p.height || im.channels != p.channels) return false;
    const size_t n = (size_t)p.width * p.height * p.channels;
    if (im.px.size() != n) return false;
    for (size_t k = 0; k < n; ++k) if ((uint32_t)im.px[k] != Sample(p, k)) return false;
    return true;
}

// One IFD entry's value, from the bytes.
struct Tag { bool found = false; uint16_t type = 0; uint32_t count = 0, value = 0; };
static Tag FindTag(const std::vector<uint8_t>& b, uint16_t tag) {
    Tag t;
    auto u16 = [&](size_t o) { return (uint16_t)(b[o] | b[o + 1] << 8); };
    auto u32 = [&](size_t o) { return (uint32_t)u16(o) | (uint32_t)u16(o + 2) << 16; };
    const uint32_t ifd = u32(4);
    const uint16_t n = u16(ifd);
    uint16_t last = 0;
    for (uint16_t i = 0; i < n; ++i) {
        const size_t e = ifd + 2 + 12 * i;
        if (u16(e) <= last) return Tag{};   // tags must ascend
        last = u16(e);
        if (u16(e) == tag) { t.found = true; t.type = u16(e + 2); t.count = u32(e + 4); t.value = u32(e + 8); }
    }
    return t;
}
static std::string Ascii(const std::vector<uint8_t>& b, const Tag& t) {
    if (!t.found || t.type != 2 || t.value + t.count > b.size()) return "";
    return std::string((const char*)b.data() + t.value, t.count ? t.count - 1 : 0);
}

int main() {
    printf("== Round trips through an independent reader\n");
    tiff::StillInfo info;
    info.target = "Jupiter"; info.exposureMs = 8.5; info.gain = 250; info.bayer = "RGGB";
    info.camera = "ZWO ASI662MC"; info.utc = 1797212102;   // 2026-12-14T01:35:02Z
    for (int bits : { 8, 16 }) {
        for (int ch : { 1, 3 }) {
            for (auto wh : { std::pair<int, int>{ 64, 48 }, std::pair<int, int>{ 7, 5 } }) {
                tiff::Picture p = Mosaic(wh.first, wh.second * ch, bits, bits + ch);
                p.height = wh.second; p.channels = ch;
                p.data.resize(p.Bytes());
                const auto b = tiff::Build(p, info);
                imageread::Image im; std::string err;
                const bool read = imageread::ReadTiff(b, im, err);
                const std::string label = std::to_string(wh.first) + "x" + std::to_string(wh.second) + " " +
                                          std::to_string(bits) + "-bit " + (ch == 3 ? "RGB" : "grey");
                Check(read && SamePixels(p, im), label + ": every sample back" + (read ? "" : " (" + err + ")"));
                Check(read && im.maxValue == (bits == 16 ? 65535.0f : 255.0f), label + ": depth kept");
            }
        }
    }

    printf("== The tags a reader relies on\n");
    {
        tiff::Picture p = Mosaic(32, 16, 16, 1);
        const auto b = tiff::Build(p, info);
        Check(b.size() > 8 && b[0] == 'I' && b[1] == 'I' && b[2] == 42 && b[3] == 0, "little-endian TIFF 42");
        Check(FindTag(b, 256).found, "the directory's tags ascend");
        Check(FindTag(b, 259).value == 1, "uncompressed");
        Check(FindTag(b, 262).value == 1, "grey is BlackIsZero");
        Check(FindTag(b, 258).value == 16, "16 bits a sample");
        Check(FindTag(b, 274).value == 1, "top-left origin");
        Check(FindTag(b, 279).value == 32 * 16 * 2, "the strip is the whole picture");
        const std::string d = Ascii(b, FindTag(b, 270));
        Check(d.find("target=Jupiter") != std::string::npos && d.find("exposure_ms=8.500") != std::string::npos &&
              d.find("gain=250") != std::string::npos && d.find("bayer=RGGB") != std::string::npos &&
              d.find("data=RAW") != std::string::npos && d.find("utc=2026-12-14T01:35:02Z") != std::string::npos,
              "the description says what was captured: " + d);
        Check(Ascii(b, FindTag(b, 305)) == "RadukCapture", "Software");
        Check(Ascii(b, FindTag(b, 306)) == "2026:12:14 01:35:02", "DateTime");
        tiff::Picture rgb = p; rgb.channels = 3; rgb.data.resize(rgb.Bytes());
        const auto rb = tiff::Build(rgb, info);
        Check(FindTag(rb, 262).value == 2 && FindTag(rb, 277).value == 3, "RGB is three samples, photometric RGB");
    }

    printf("== Bad input writes nothing\n");
    {
        tiff::Picture p = Mosaic(8, 8, 8, 0);
        p.data.pop_back();
        Check(tiff::Build(p, info).empty(), "short pixel data");
        tiff::Picture q = Mosaic(8, 8, 8, 0); q.bits = 12;
        Check(tiff::Build(q, info).empty(), "12 bits a sample");
        Check(tiff::Build(tiff::Picture{}, info).empty(), "no picture");
        tiff::StillInfo odd = info; odd.target = "Mars\xC2\xB0\n";
        const auto b = tiff::Build(Mosaic(4, 4, 8, 0), odd);
        const std::string d = Ascii(b, FindTag(b, 270));
        bool ascii = !d.empty();
        for (char c : d) ascii = ascii && (unsigned char)c >= 32 && (unsigned char)c <= 126;
        Check(ascii, "the description stays 7-bit ASCII");
    }

    printf("== Bilinear debayer\n");
    {
        // A flat colour: R=200, G=100, B=40 everywhere in an RGGB mosaic.
        for (auto pat : { BayerPattern::RG, BayerPattern::BG, BayerPattern::GR, BayerPattern::GB }) {
            tiff::Picture m; m.width = 10; m.height = 6; m.bits = 8; m.channels = 1; m.data.resize(60);
            const uint8_t val[3] = { 200, 100, 40 };
            for (int y = 0; y < 6; ++y)
                for (int x = 0; x < 10; ++x) m.data[y * 10 + x] = val[tiff::CfaColour(pat, x, y)];
            const auto rgb = tiff::DebayerBilinear(m, pat);
            bool flat = rgb.Valid() && rgb.channels == 3;
            for (int i = 0; flat && i < 60; ++i)
                flat = rgb.data[i * 3] == 200 && rgb.data[i * 3 + 1] == 100 && rgb.data[i * 3 + 2] == 40;
            Check(flat, std::string("a flat colour comes back flat, ") + BayerName(pat));
        }
        Check(tiff::CfaColour(BayerPattern::RG, 0, 0) == 0 && tiff::CfaColour(BayerPattern::RG, 1, 1) == 2,
              "RGGB: red top-left, blue bottom-right");
        Check(tiff::CfaColour(BayerPattern::BG, 0, 0) == 2 && tiff::CfaColour(BayerPattern::BG, 1, 1) == 0,
              "BGGR: blue top-left");
        Check(tiff::CfaColour(BayerPattern::GR, 1, 0) == 0 && tiff::CfaColour(BayerPattern::GB, 0, 1) == 0,
              "GRBG and GBRG: red where they say");
        const tiff::Picture m = Mosaic(9, 7, 16, 3);
        const auto rgb = tiff::DebayerBilinear(m, BayerPattern::RG);
        bool kept = rgb.Valid() && rgb.bits == 16;
        for (int y = 0; kept && y < 7; ++y)
            for (int x = 0; kept && x < 9; ++x) {
                const int c = tiff::CfaColour(BayerPattern::RG, x, y);
                kept = Sample(rgb, ((size_t)y * 9 + x) * 3 + c) == Sample(m, (size_t)y * 9 + x);
            }
        Check(kept, "16-bit: every sample the sensor measured is kept exactly");
        // Red at a green pixel (1,0) is the mean of its two red neighbours.
        const uint32_t want = (Sample(m, 0) + Sample(m, 2) + 1) / 2;
        Check(Sample(rgb, (0 * 9 + 1) * 3 + 0) == want, "a missing red is the mean of its red neighbours");
        Check(!tiff::DebayerBilinear(m, BayerPattern::None).Valid(), "a mono camera has nothing to debayer");
        imageread::Image im; std::string err;
        Check(imageread::ReadTiff(tiff::Build(rgb, info), im, err) && SamePixels(rgb, im),
              "the debayered picture reads back whole");
    }

    printf("== Writing the file\n");
    {
        std::error_code ec;
        const auto dir = std::filesystem::temp_directory_path(ec) / "raduk_tiff_writer";
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        const std::string path = (dir / "still.tif").string();
        const auto bytes = tiff::Build(Mosaic(20, 10, 16, 9), info);
        std::string why;
        Check(tiff::WriteFile(path, bytes, why), "written");
        Check(!std::filesystem::exists(path + ".part"), "no .part left behind");
        imageread::Image im; std::string err;
        Check(imageread::Read(path, im, err) && im.w == 20 && im.h == 10, "and opened by name");
        Check(!tiff::WriteFile((dir / "no such folder" / "x.tif").string(), bytes, why) && !why.empty(),
              "a write that cannot happen says why");
        Check(!tiff::WriteFile(path, {}, why), "nothing to write is refused");
        std::filesystem::remove_all(dir, ec);
    }

    printf("== Names\n");
    {
        std::tm t{}; t.tm_year = 126; t.tm_mon = 11; t.tm_mday = 17; t.tm_hour = 21; t.tm_min = 5; t.tm_sec = 9;
        const auto none = [](const std::string&) { return false; };
        Check(tiff::StillFileName("Jupiter", t, 1280, 960, 16, tiff::StillMode::Raw, none) ==
              "Jupiter_20261217_210509_Still_1280x960_16bit_RAW_0001.tif", "a still's name says what it is");
        const auto first = [](const std::string& n) { return n.find("_0001.") != std::string::npos; };
        Check(tiff::StillFileName("Jupiter", t, 64, 48, 8, tiff::StillMode::Rgb, first).find("RGB_0002.tif") !=
              std::string::npos, "a taken name moves to the next number");
        Check(tiff::StillFileName("", t, 64, 48, 8, tiff::StillMode::Raw, none).rfind("Still_", 0) == 0,
              "no prefix still gives a name");
    }

    if (g_fail == 0) printf("\nPASS\n"); else printf("\nFAIL: %d\n", g_fail);
    return g_fail == 0 ? 0 : 1;
}
