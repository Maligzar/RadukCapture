// Phase 196.2: pixel samples of every run (core/PixelSamples.h), with the
// two small encoders they need (core/Sha256.h, core/PngWrite.h).
//
//   1. SHA-256 against FIPS 180-4's published vectors, and a file's digest
//      against its bytes'.
//   2. The PNG: signature, chunk CRCs, the stored deflate stream (one block
//      and several) inflated back to the rows, Adler-32.
//   3. Which frames: the clip centred on the best second, clamped at the
//      ends; the best 300 in a row with no timestamps; a short run whole;
//      best and worst five, ties and nan.
//   4. The crop: the planet found, the side's floor, cap and evenness.
//   5. The keep rule: first of a target, the same settings worse and
//      better, new settings, another target, names in any case; keep.tsv
//      round trip and a torn line.
//   6. End to end on a synthetic 16-bit RGGB SER: every file written, the
//      clip's header, pixels and timestamps against the source, the FITS
//      header, the thumbnail, the rows with their hashes; a second pass
//      changes nothing; a worse run the same night keeps no clip and leaves
//      no scratch file; an 8-bit mono SER with no trailer; a gone SER, no
//      scores, mismatched scores and no root.
//   7. Through the store: the spool line round trip and Store::SqlFor; no
//      root by default (the emulator, which never sets one).
#include "core/PixelSamples.h"
#include "core/TelemetryStore.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

using namespace raduk::core;
using namespace raduk::core::telemetry;
namespace fs = std::filesystem;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

template <class T> static void Put(std::vector<uint8_t>& b, size_t at, T v) { memcpy(b.data() + at, &v, sizeof(T)); }
static uint32_t Be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static std::vector<uint8_t> ReadAll(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), {});
}
static int Count(const std::string& s, const std::string& what) {
    int n = 0;
    for (size_t p = s.find(what); p != std::string::npos; p = s.find(what, p + 1)) ++n;
    return n;
}

static const long long kStartMs = 1797465600000LL;   // 2026-12-17 00:00:00 UTC

// A disc of radius r at (cx, cy), its detail scaled by s, on a dark sky.
static double Disc(double dx, double dy, double s, double r) {
    const double d = std::sqrt(dx * dx + dy * dy);
    if (d > r) return 300.0;
    return 2400.0 + 900.0 * s * std::sin(dy * 0.4) + 500.0 * s * std::sin(dx * 0.3 + dy * 0.2);
}

struct Synth { std::vector<double> score; std::vector<int64_t> ticks; };

// A SER of `frames` frames; 16-bit RGGB (colour 8) or 8-bit mono (0). The
// disc wanders a few pixels; score[i] is its sharpness. fps 100.
static Synth WriteSer(const std::string& path, int frames, int w, int h, bool bayer16, bool trailer, double radius,
                      double bestAt) {
    Synth s;
    std::vector<uint8_t> hdr(178, 0);
    memcpy(hdr.data(), "LUCAM-RECORDER", 14);
    Put<int32_t>(hdr, 18, bayer16 ? 8 : 0);
    Put<int32_t>(hdr, 22, 0);
    Put<int32_t>(hdr, 26, w);
    Put<int32_t>(hdr, 30, h);
    Put<int32_t>(hdr, 34, bayer16 ? 16 : 8);
    Put<int32_t>(hdr, 38, frames);
    const int64_t t0 = kSerTicksAtUnixEpoch + kStartMs * 10000LL + 3600LL * 10000000LL;   // 01:00 UTC
    Put<int64_t>(hdr, 170, t0);
    std::ofstream f(path, std::ios::binary);
    f.write((const char*)hdr.data(), hdr.size());
    std::mt19937 rng(7);
    std::normal_distribution<double> noise(0.0, 20.0);
    for (int i = 0; i < frames; ++i) {
        // Sharpest round frame bestAt, with a slow ripple so ties are rare.
        const double sc = 0.3 + 0.7 * std::exp(-std::pow((i - bestAt) / 40.0, 2)) + 0.01 * std::sin(i * 1.7);
        s.score.push_back(sc);
        s.ticks.push_back(t0 + (int64_t)i * 100000);   // 10 ms
        const double cx = w * 0.45 + 3.0 * std::sin(i * 0.05), cy = h * 0.55 + 2.0 * std::cos(i * 0.07);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double v = std::clamp(Disc(x - cx, y - cy, sc, radius) + noise(rng), 0.0, 4095.0);
                if (bayer16) { const uint16_t u = (uint16_t)v; f.write((const char*)&u, 2); }
                else { const uint8_t u = (uint8_t)(v / 16.0); f.write((const char*)&u, 1); }
            }
    }
    if (trailer) f.write((const char*)s.ticks.data(), (std::streamsize)(s.ticks.size() * 8));
    return s;
}

static void WriteQuality(const std::string& path, const std::vector<double>& sc) {
    std::ofstream q(path, std::ios::binary);
    q << "# frame sharpness\n";
    for (double v : sc) { char b[32]; std::snprintf(b, sizeof b, "%.6f\n", v); q << b; }
}

static void Sha() {
    std::printf("  1. SHA-256\n");
    CHECK(sha256::OfBytes("", 0) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256::OfBytes("abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::string two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    CHECK(sha256::OfBytes(two.data(), two.size()) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    sha256::Hasher h;
    const std::string a(1000, 'a');
    for (int i = 0; i < 1000; ++i) h.Update(a.data(), a.size());
    CHECK(h.Hex() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    // Odd chunking gives the same digest as one piece.
    std::string m;
    for (int i = 0; i < 300; ++i) m += (char)(i * 7);
    sha256::Hasher hc;
    for (size_t p = 0; p < m.size(); p += 13) hc.Update(m.data() + p, (std::min)((size_t)13, m.size() - p));
    CHECK(hc.Hex() == sha256::OfBytes(m.data(), m.size()));
    const fs::path f = fs::temp_directory_path() / "rc_pixel_samples_sha.bin";
    { std::ofstream o(f, std::ios::binary); o << m; }
    CHECK(sha256::OfFile(f.string()) == sha256::OfBytes(m.data(), m.size()));
    CHECK(sha256::OfFile((fs::temp_directory_path() / "rc_no_such_file.bin").string()).empty());
}

// Checks a PNG's chunks and returns its rows (filter bytes dropped).
static bool ReadPng(const std::vector<uint8_t>& b, int& w, int& h, int& ch, std::vector<uint8_t>& px) {
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    if (b.size() < 8 || memcmp(b.data(), sig, 8) != 0) return false;
    size_t p = 8;
    std::vector<uint8_t> z;
    bool end = false;
    while (p + 12 <= b.size()) {
        const uint32_t n = Be32(&b[p]);
        const std::string type((const char*)&b[p + 4], 4);
        if (p + 12 + n > b.size()) return false;
        if (png::Crc32(&b[p + 4], n + 4) != Be32(&b[p + 8 + n])) return false;
        const uint8_t* d = &b[p + 8];
        if (type == "IHDR") { w = (int)Be32(d); h = (int)Be32(d + 4); ch = d[9] == 2 ? 3 : 1; if (d[8] != 8) return false; }
        else if (type == "IDAT") z.insert(z.end(), d, d + n);
        else if (type == "IEND") { end = true; break; }
        p += 12 + n;
    }
    if (!end || z.size() < 6 || z[0] != 0x78) return false;
    std::vector<uint8_t> raw;
    size_t q = 2;
    for (;;) {
        const bool last = z[q] & 1;
        if ((z[q] >> 1) != 0) return false;   // stored blocks only
        const uint32_t len = z[q + 1] | (uint32_t)z[q + 2] << 8, nlen = z[q + 3] | (uint32_t)z[q + 4] << 8;
        if ((len ^ 0xFFFF) != nlen) return false;
        raw.insert(raw.end(), z.begin() + q + 5, z.begin() + q + 5 + len);
        q += 5 + len;
        if (last) break;
    }
    uint32_t a = 1, bb = 0;
    for (uint8_t c : raw) { a = (a + c) % 65521; bb = (bb + a) % 65521; }
    if (((bb << 16) | a) != Be32(&z[q])) return false;
    const size_t row = (size_t)w * ch;
    if (raw.size() != (row + 1) * h) return false;
    px.clear();
    for (int y = 0; y < h; ++y) {
        if (raw[(row + 1) * y] != 0) return false;
        px.insert(px.end(), raw.begin() + (row + 1) * y + 1, raw.begin() + (row + 1) * (y + 1));
    }
    return true;
}

static void Png() {
    std::printf("  2. PNG\n");
    std::vector<uint8_t> rgb = { 255, 0, 0, 0, 255, 0, 0, 0, 255, 10, 20, 30, 40, 50, 60, 70, 80, 90 };
    int w = 0, h = 0, ch = 0;
    std::vector<uint8_t> back;
    CHECK(ReadPng(png::Encode(rgb, 3, 2, 3), w, h, ch, back) && w == 3 && h == 2 && ch == 3 && back == rgb);
    // Larger than one stored block (65535 bytes): grey 300 x 300.
    std::vector<uint8_t> grey(300 * 300);
    for (size_t i = 0; i < grey.size(); ++i) grey[i] = (uint8_t)(i * 31 + i / 300);
    CHECK(ReadPng(png::Encode(grey, 300, 300, 1), w, h, ch, back) && w == 300 && h == 300 && ch == 1 && back == grey);
    CHECK(png::Encode(rgb, 4, 2, 3).empty());   // wrong size
    CHECK(png::Encode(rgb, 3, 2, 2).empty());   // two channels: not written
    // The CRC of "IEND" is the one every PNG ends with.
    CHECK(png::Crc32((const uint8_t*)"IEND", 4) == 0xAE426082u);
}

static void Choosing() {
    std::printf("  3. which frames\n");
    using samples::Choose;
    // 2000 frames at 100 fps; the best second starts at frame 1200.
    std::vector<double> sc(2000, 1.0);
    std::vector<long long> ms(2000);
    for (int i = 0; i < 2000; ++i) ms[i] = kStartMs + i * 10;
    for (int i = 1200; i < 1300; ++i) sc[i] = 5.0;
    auto c = Choose(sc, ms);
    CHECK(c.ok && c.clipCount == 300 && c.bestSecondFirst == 1200 && c.bestSecondCount == 100);
    CHECK(c.clipFirst == 1250 - 150);   // centred on the best second
    CHECK(std::fabs(c.clipMean - (100 * 5.0 + 200 * 1.0) / 300.0) < 1e-9);
    // Clamped at the start and at the end.
    std::vector<double> s2(2000, 1.0);
    for (int i = 0; i < 50; ++i) s2[i] = 5.0;
    CHECK(Choose(s2, ms).clipFirst == 0);
    std::vector<double> s3(2000, 1.0);
    for (int i = 1960; i < 2000; ++i) s3[i] = 5.0;
    CHECK(Choose(s3, ms).clipFirst == 1700);
    // No timestamps: the best 300 in a row.
    std::vector<double> s4(1000, 1.0);
    for (int i = 600; i < 900; ++i) s4[i] = 3.0;
    auto c4 = Choose(s4, {});
    CHECK(c4.ok && c4.bestSecondFirst == -1 && c4.clipFirst == 600 && c4.clipCount == 300);
    // Stamps that go backwards are not used.
    std::vector<long long> back(1000);
    for (int i = 0; i < 1000; ++i) back[i] = kStartMs + (i == 500 ? -5000 : i * 10);
    CHECK(Choose(s4, back).bestSecondFirst == -1);
    // A short run: all of it.
    std::vector<double> s5 = { 3, 1, 4, 1, 5, 9, 2, 6 };
    auto c5 = Choose(s5, {});
    CHECK(c5.clipFirst == 0 && c5.clipCount == 8);
    CHECK((c5.best == std::vector<int64_t>{ 5, 7, 4, 2, 0 }));   // 9, 6, 5, 4, 3
    CHECK((c5.worst == std::vector<int64_t>{ 1, 3, 6 }));        // what is left, softest first, none shared
    // Ties go to the earlier frame; nan is never best or worst.
    std::vector<double> s6(40, 2.0);
    s6[10] = NAN; s6[11] = 7.0; s6[30] = 7.0; s6[20] = 0.5;
    auto c6 = Choose(s6, {});
    CHECK(c6.best.size() == 5 && c6.best[0] == 11 && c6.best[1] == 30 && c6.best[2] == 0);
    CHECK(c6.worst.size() == 5 && c6.worst[0] == 20);
    for (int64_t i : c6.best) CHECK(i != 10);
    for (int64_t i : c6.worst) CHECK(i != 10);
    CHECK(!Choose({}, {}).ok);
}

static void Cropping() {
    std::printf("  4. the crop\n");
    using namespace samples;
    std::vector<uint16_t> p(320 * 240, 1000);
    for (int y = 0; y < 240; ++y)
        for (int x = 0; x < 320; ++x)
            if ((x - 200) * (x - 200) + (y - 90) * (y - 90) <= 40 * 40) p[(size_t)y * 320 + x] = 40000;
    const Box b = PlanetBox(p, 320, 240);
    CHECK(std::abs(b.cx - 200) <= 2 && std::abs(b.cy - 90) <= 2 && b.extent >= 76 && b.extent <= 88);
    CHECK(PlanetBox(std::vector<uint16_t>(320 * 240, 5), 320, 240).extent == 0);   // flat: nothing found
    CHECK(SideFor(80, 6, 640, 480) == 134);    // 80 x 1.6 + 6
    CHECK(SideFor(10, 0, 640, 480) == kMinSide);
    CHECK(SideFor(2000, 0, 3840, 2160) == kMaxSide);
    CHECK(SideFor(300, 0, 640, 200) == 200);   // the frame's shorter side
    CHECK(SideFor(81, 0, 640, 480) % 2 == 0);
    const Crop c = CropAt(201, 91, 134, 320, 240);
    CHECK(c.x0 % 2 == 0 && c.y0 % 2 == 0 && c.x0 == 134 && c.y0 == 24);
    const Crop e = CropAt(310, 235, 134, 320, 240);   // pushed back inside
    CHECK(e.x0 + 134 <= 320 && e.y0 + 134 <= 240 && e.x0 % 2 == 0 && e.y0 % 2 == 0);
    const Crop z = CropAt(-50, -50, 64, 320, 240);
    CHECK(z.x0 == 0 && z.y0 == 0);
    const auto cp = CropPlane(p, 320, c);
    CHECK(cp.size() == (size_t)134 * 134 && cp[(size_t)(90 - 24) * 134 + (200 - 134)] == 40000);
}

static void Keeping() {
    std::printf("  5. the keep rule\n");
    using namespace samples;
    std::string why;
    std::vector<KeepLine> night;
    CHECK(DecideClip(night, "Jupiter", 3.3, 264, 70.0, why) && why.find("first clip of Jupiter") != std::string::npos);
    night.push_back({ "jup_1", "Jupiter", 3.3, 264, 70.0, true });
    CHECK(!DecideClip(night, "Jupiter", 3.3, 264, 69.0, why));
    CHECK(!DecideClip(night, "Jupiter", 3.3, 264, 70.0, why));   // equal is not better
    CHECK(DecideClip(night, "jupiter", 3.3, 264, 71.0, why) && why.find("beat") != std::string::npos);
    CHECK(DecideClip(night, "Jupiter", 4.5, 264, 40.0, why) && why.find("exposure and gain") != std::string::npos);
    CHECK(DecideClip(night, "Saturn", 3.3, 264, 10.0, why));
    // A clip not kept does not set the bar.
    night.push_back({ "jup_2", "Jupiter", 3.3, 264, 90.0, false });
    CHECK(DecideClip(night, "Jupiter", 3.3, 264, 75.0, why));
    // Unknown settings compare with unknown, not with known.
    night.push_back({ "x_1", "", NAN, NAN, 5.0, true });
    CHECK(!DecideClip(night, "", NAN, NAN, 4.0, why));
    CHECK(DecideClip(night, "", NAN, NAN, 6.0, why));
    // keep.tsv round trip, a comment, a tab in the target, a torn line.
    std::string text = "# run\ttarget\n";
    for (const auto& k : night) text += KeepLineText(k);
    text += KeepLineText({ "m_1", "Moon\tsouth", 1.0, 100, NAN, true });
    text += "torn\tline";
    const auto back = ParseKeep(text);
    CHECK(back.size() == night.size() + 1);
    CHECK(back[0].run == "jup_1" && back[0].target == "Jupiter" && back[0].clipKept && std::fabs(back[0].clipMean - 70) < 1e-9);
    CHECK(back[1].clipKept == false && back[2].target.empty() && std::isnan(back[2].gain));
    CHECK(back.back().target == "Moon south" && std::isnan(back.back().clipMean));
    CHECK(NightOf(kStartMs + 13 * 3600000LL) == "2026-12-17");
    CHECK(StemOf("D:\\caps\\Jupiter_0001.ser") == "Jupiter_0001" && StemOf("a/b.SER") == "b");
}

static void EndToEnd(const fs::path& dir) {
    std::printf("  6. end to end\n");
    const std::string root = (dir / "samples").string();
    const std::string ser = (dir / "Jupiter_0001.ser").string(), q = (dir / "Jupiter_0001_quality.txt").string();
    const int W = 320, H = 240, N = 500;
    const Synth s = WriteSer(ser, N, W, H, true, true, 40.0, 320.0);
    WriteQuality(q, s.score);

    const Record rec = SampleFile("Jupiter_0001.ser", ser, q, "Jupiter", 3.305, 264, root);
    const std::string sql = SqlForSampleFile(rec);
    const fs::path out = fs::path(root) / "2026-12-17" / "Jupiter_0001";
    CHECK(Count(sql, "INSERT OR REPLACE INTO sample") == 12);
    CHECK(Count(sql, "'clip'") == 1 && Count(sql, "'best_frame'") == 5 && Count(sql, "'worst_frame'") == 5 &&
          Count(sql, "'stack_thumb'") == 1);
    const std::string clip = (out / "Jupiter_0001_clip300.ser").string();
    CHECK(fs::exists(clip) && !fs::exists(clip + ".part"));
    CHECK(sql.find(sha256::OfFile(clip)) != std::string::npos);

    // The clip against the source.
    ser::Reader src, cr;
    CHECK(src.Open(ser) && cr.Open(clip));
    const ser::Info ci = cr.GetInfo();
    const auto ch = samples::Choose(s.score, [&] { std::vector<long long> m; for (auto t : s.ticks) m.push_back(SerTicksToUtcMs(t)); return m; }());
    CHECK(ci.ok && ci.frames == 300 && ci.width == ci.height && ci.width % 2 == 0 && ci.colorId == 8 && ci.depth == 16);
    CHECK(ci.width >= 128 && ci.width <= 150);   // 80-odd px disc x 1.6, plus its wander
    CHECK(ch.clipFirst == 320 - 150 + 0 || std::abs((long long)ch.clipFirst - 170) <= 1);
    CHECK(ci.hasTimestamps && cr.Timestamp(0) == s.ticks[(size_t)ch.clipFirst] && cr.Timestamp(299) == s.ticks[(size_t)ch.clipFirst + 299]);
    // Pixels: frame 0 of the clip is the source's frame clipFirst, cropped.
    {
        const std::string about = samples::ReadText((out / "Jupiter_0001_samples.txt").string());
        CHECK(about.find("clip = kept") != std::string::npos && about.find("first clip of Jupiter") != std::string::npos);
        int x0 = -1, y0 = -1, side = 0;
        const size_t at = about.find("crop = ");
        CHECK(at != std::string::npos && std::sscanf(about.c_str() + at, "crop = %d x %*d at %d, %d", &side, &x0, &y0) == 3);
        CHECK(side == ci.width && x0 % 2 == 0 && y0 % 2 == 0);
        std::vector<uint8_t> a, b;
        CHECK(src.ReadFrame(ch.clipFirst + 7, a) && cr.ReadFrame(7, b));
        bool same = b.size() == (size_t)side * side * 2;
        for (int y = 0; same && y < side; ++y)
            same = memcmp(&a[((size_t)(y0 + y) * W + x0) * 2], &b[(size_t)y * side * 2], (size_t)side * 2) == 0;
        CHECK(same);
        // The disc is inside the crop: its brightest rows and columns are.
        std::vector<uint16_t> p16;
        ser::ToPlane16(b.data(), ci, p16);
        const auto bx = samples::PlanetBox(p16, side, side);
        CHECK(bx.extent > 60 && bx.cx > side / 4 && bx.cx < 3 * side / 4 && bx.cy > side / 4 && bx.cy < 3 * side / 4);
    }
    // The stills: the sharpest frame's FITS.
    {
        const auto f = ReadAll((out / "Jupiter_0001_best1.fits").string());
        const std::string head(f.begin(), f.begin() + 2880);
        CHECK(f.size() % 2880 == 0 && head.rfind("SIMPLE  =", 0) == 0);
        CHECK(head.find("BAYERPAT= 'RGGB") != std::string::npos && head.find("ROWORDER= 'TOP-DOWN") != std::string::npos);
        char want[64];
        std::snprintf(want, sizeof want, "FRAMENO =%21lld", (long long)ch.best[0]);
        CHECK(head.find(want) != std::string::npos);
        CHECK(head.find("DATE-OBS= '2026-12-17T01:00:0") != std::string::npos);
        CHECK(fs::exists(out / "Jupiter_0001_worst5.fits") && fs::exists(out / "Jupiter_0001_best5.fits"));
    }
    // The thumbnail opens and is the stack grid's size (half the crop).
    {
        int w = 0, h = 0, c = 0;
        std::vector<uint8_t> px;
        CHECK(ReadPng(ReadAll((out / "Jupiter_0001_stack.png").string()), w, h, c, px));
        CHECK(c == 3 && w == ci.width / 2 && h == ci.height / 2);
        double centre = 0, corner = 0;
        for (int k = 0; k < 3; ++k) { centre += px[((size_t)(h / 2) * w + w / 2) * 3 + k]; corner += px[k]; }
        CHECK(centre > corner + 100);   // the disc is lit, the sky is not
    }
    // keep.tsv has the one line.
    const std::string keep = samples::ReadText((fs::path(root) / "2026-12-17" / "keep.tsv").string());
    CHECK(Count(keep, "Jupiter_0001\t") == 1);

    // A second pass (a replay, a retried batch): the same rows, nothing remade.
    const auto t1 = fs::last_write_time(clip);
    CHECK(SqlForSampleFile(rec) == sql);
    CHECK(fs::last_write_time(clip) == t1);
    CHECK(Count(samples::ReadText((fs::path(root) / "2026-12-17" / "keep.tsv").string()), "Jupiter_0001\t") == 1);
    // A still that went missing is remade, and only it.
    fs::remove(out / "Jupiter_0001_worst2.fits");
    CHECK(SqlForSampleFile(rec) == sql && fs::exists(out / "Jupiter_0001_worst2.fits"));

    // A softer run of Jupiter the same night, same settings: no clip, the
    // stills and the stack kept, no scratch copy left behind.
    {
        const std::string ser2 = (dir / "Jupiter_0002.ser").string(), q2 = (dir / "Jupiter_0002_quality.txt").string();
        Synth s2 = WriteSer(ser2, 400, W, H, true, true, 40.0, 200.0);
        for (double& v : s2.score) v *= 0.5;
        WriteQuality(q2, s2.score);
        const std::string sql2 = SqlForSampleFile(SampleFile("Jupiter_0002.ser", ser2, q2, "Jupiter", 3.305, 264, root));
        const fs::path out2 = fs::path(root) / "2026-12-17" / "Jupiter_0002";
        CHECK(Count(sql2, "INSERT OR REPLACE INTO sample") == 11 && Count(sql2, "'clip'") == 0);
        CHECK(!fs::exists(out2 / "Jupiter_0002_clip300.ser") && !fs::exists(out2 / "Jupiter_0002_clip300.ser.part"));
        CHECK(fs::exists(out2 / "Jupiter_0002_stack.png"));
        CHECK(samples::ReadText((out2 / "Jupiter_0002_samples.txt").string()).find("clip = not kept") != std::string::npos);
        // And a sharper one: kept.
        const std::string ser3 = (dir / "Jupiter_0003.ser").string(), q3 = (dir / "Jupiter_0003_quality.txt").string();
        Synth s3 = WriteSer(ser3, 400, W, H, true, true, 40.0, 200.0);
        for (double& v : s3.score) v *= 2.0;
        WriteQuality(q3, s3.score);
        CHECK(Count(SqlForSampleFile(SampleFile("Jupiter_0003.ser", ser3, q3, "Jupiter", 3.305, 264, root)), "'clip'") == 1);
    }

    // 8-bit mono, no trailer, a run shorter than the clip: the best frames
    // in a row, no timestamps in the clip, the night from the header.
    {
        const std::string ser4 = (dir / "Moon_0001.ser").string(), q4 = (dir / "Moon_0001_quality.txt").string();
        const Synth s4 = WriteSer(ser4, 120, 200, 160, false, false, 30.0, 60.0);
        WriteQuality(q4, s4.score);
        const std::string sql4 = SqlForSampleFile(SampleFile("Moon_0001.ser", ser4, q4, "Moon", 1.0, 100, root));
        const fs::path out4 = fs::path(root) / "2026-12-17" / "Moon_0001";
        CHECK(Count(sql4, "'clip'") == 1);
        ser::Reader r4;
        CHECK(r4.Open((out4 / "Moon_0001_clip120.ser").string()));
        CHECK(r4.GetInfo().frames == 120 && r4.GetInfo().depth == 8 && r4.GetInfo().colorId == 0 && !r4.GetInfo().hasTimestamps);
        const std::string head = samples::ReadText((out4 / "Moon_0001_best1.fits").string()).substr(0, 2880);
        CHECK(head.find("BAYERPAT") == std::string::npos && head.find("DATE-OBS") == std::string::npos);
        CHECK(head.find("SRCDEPTH=                    8") != std::string::npos);
    }

    // Nothing to do: a gone SER, no quality file, scores that do not
    // match the frames, no root.
    CHECK(SqlForSampleFile(SampleFile("gone.ser", (dir / "gone.ser").string(), q, "Jupiter", 1, 1, root)) == "SELECT 1;");
    CHECK(SqlForSampleFile(SampleFile("Jupiter_0001.ser", ser, (dir / "none.txt").string(), "Jupiter", 1, 1, root)) == "SELECT 1;");
    {
        const std::string bad = (dir / "short_quality.txt").string();
        WriteQuality(bad, std::vector<double>(s.score.begin(), s.score.begin() + 100));
        CHECK(SqlForSampleFile(SampleFile("Jupiter_0001.ser", ser, bad, "Jupiter", 1, 1, root)) == "SELECT 1;");
    }
    CHECK(SqlForSampleFile(SampleFile("Jupiter_0001.ser", ser, q, "Jupiter", 1, 1, "")).empty());
    // The recording itself never changes.
    CHECK(fs::file_size(ser) == (uintmax_t)(178 + (size_t)N * W * H * 2 + N * 8));
}

static void ThroughTheStore(const fs::path& dir) {
    std::printf("  7. through the store\n");
    CHECK(SamplesRoot().empty());   // nothing set: the emulator, the bench, a tool
    ObservationRecord o;
    o.file = "Saturn_0001.ser"; o.target = "Saturn"; o.exposureMs = 12.5; o.gain = 300;
    const Record r = SampleFileFor(o, (dir / "Jupiter_0001.ser").string(), (dir / "Jupiter_0001_quality.txt").string(),
                                   (dir / "samples").string());
    Record back;
    CHECK(ParseSpoolLine(SpoolLine(r), back) && back.table == "sample_file" && back.cols.size() == r.cols.size());
    for (size_t i = 0; i < r.cols.size() && i < back.cols.size(); ++i)
        CHECK(back.cols[i].first == r.cols[i].first && back.cols[i].second.kind == r.cols[i].second.kind);
    const std::string sql = Store::SqlFor(back);
    CHECK(Count(sql, "INSERT OR REPLACE INTO sample") == 12 && sql.find("'Saturn_0001.ser'") != std::string::npos);
    // Unknown settings travel as null and come back unknown.
    ObservationRecord u;
    u.file = "x.ser";
    const Record ru = SampleFileFor(u, "x.ser", "x_quality.txt", "root");
    Record bu;
    CHECK(ParseSpoolLine(SpoolLine(ru), bu));
    for (auto& c : bu.cols) if (c.first == "exposure_ms" || c.first == "gain") CHECK(c.second.kind == Value::Null);
}

static int Body() {
    std::printf("\n=== 196.2 pixel samples ===\n");
    const fs::path dir = fs::temp_directory_path() / "rc_pixel_samples";
    fs::remove_all(dir);
    fs::create_directories(dir);
    Sha();
    Png();
    Choosing();
    Cropping();
    Keeping();
    EndToEnd(dir);
    ThroughTheStore(dir);
    std::error_code ec;
    fs::remove_all(dir, ec);
    std::printf(g_fail ? "  %d FAILED\n" : "  all passed\n", g_fail);
    return g_fail ? 1 : 0;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try { return Body(); }
    catch (const std::exception& e) { std::printf("  FAIL exception: %s\n", e.what()); return 1; }
}
