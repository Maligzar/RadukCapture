// Phase 183.7: the fast-tier to slow-tier mover (core/TierMover.h).
//
// Temporary folders stand in for the capture drive and the archive drive.
// A synthetic planet SER (banded disc, seeing jitter, changing sharpness,
// a timestamp trailer), a blank SER nothing can rank, and a sidecar.
#include "core/TierMover.h"
#include "core/ToolRunner.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::core;
using namespace raduk::core::tiermover;
namespace fs = std::filesystem;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

template <class T> static void Put(std::vector<uint8_t>& b, size_t at, T v) { memcpy(b.data() + at, &v, sizeof(T)); }
static double Sharp(int i) { return 0.5 + 0.5 * std::sin(i * 0.37) * std::sin(i * 0.11 + 1.0); }

static void WriteSer(const std::string& path, int frames, bool blank, bool trailer, int colorId = 8,
                     int w = 192, int h = 144) {
    std::vector<uint8_t> b(178, 0);
    memcpy(b.data(), "LUCAM-RECORDER", 14);
    Put<int32_t>(b, 18, colorId);
    Put<int32_t>(b, 22, 0);
    Put<int32_t>(b, 26, w);
    Put<int32_t>(b, 30, h);
    Put<int32_t>(b, 34, 16);
    Put<int32_t>(b, 38, frames);
    std::mt19937 rng(11);
    std::normal_distribution<double> noise(0.0, 5.0), jit(0.0, 2.5);
    for (int i = 0; i < frames; ++i) {
        const double cx = w / 2.0 + jit(rng), cy = h / 2.0 + jit(rng), s = Sharp(i);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double dx = x - cx, dy = y - cy, r = std::sqrt(dx * dx + dy * dy);
                double v = 12.0;
                if (!blank && r < 40.0) {
                    v = 150.0 + 60.0 * s * std::sin(dy * 0.45) + 25.0 * s * std::sin(dx * 0.8 + dy * 0.2);
                    if (r > 36.0) v *= (40.0 - r) / 4.0;
                }
                v = std::clamp(v + noise(rng), 0.0, 255.0);
                const uint16_t v16 = (uint16_t)(v * 256.0);
                const size_t at = b.size();
                b.resize(at + 2); memcpy(b.data() + at, &v16, 2);
            }
    }
    if (trailer)
        for (int i = 0; i < frames; ++i) {
            const size_t at = b.size();
            b.resize(at + 8);
            const int64_t t = 638000000000000000LL + (int64_t)i * 100000;   // 10 ms apart
            memcpy(b.data() + at, &t, 8);
        }
    FILE* f = fopen(path.c_str(), "wb");
    fwrite(b.data(), 1, b.size(), f);
    fclose(f);
}

static void Age(const fs::path& p, int sec = 600) {
    fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::seconds(sec));
}

static void WriteText(const fs::path& p, const std::string& s) {
    FILE* f = fopen(p.string().c_str(), "wb");
    fwrite(s.data(), 1, s.size(), f);
    fclose(f);
}

static uint64_t HashOf(const fs::path& p) {
    uint64_t h = 0, n = 0;
    Hooks none;
    detail::HashFile(p.string(), 4096, none, h, n);
    return h;
}

static fs::path Fresh(const char* name) {
    fs::path p = fs::temp_directory_path() / ("rc_tier_" + std::string(name));
    fs::remove_all(p);
    fs::create_directories(p / "fast");
    fs::create_directories(p / "slow");
    return p;
}

static int Body();
int main() {
    // Unbuffered, and an exception said: a throw from std::filesystem on
    // Windows CI once ended this test with no output at all.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try { return Body(); }
    catch (const std::exception& e) { std::printf("  FAIL exception: %s\n", e.what()); return 1; }
}
static int Body() {
    std::printf("\n=== 183.7 tier mover ===\n");

    // Retention text.
    {
        Policy p;
        CHECK(ParsePolicy("all", p) && p.keep == Keep::All);
        CHECK(ParsePolicy("best 25", p) && p.keep == Keep::BestPercent && p.percent == 25.0);
        CHECK(ParsePolicy("Best:12.5%", p) && p.percent == 12.5);
        CHECK(ParsePolicy("best10%", p) && p.percent == 10.0);
        Policy q;
        CHECK(!ParsePolicy("best", q) && q.keep == Keep::All);      // a typo keeps everything
        CHECK(!ParsePolicy("best 95", q) && q.keep == Keep::All);   // over 90% is not a trim
        CHECK(!ParsePolicy("some", q) && q.keep == Keep::All);
        CHECK(PercentText(25.0) == "25" && PercentText(12.5) == "12.5");
    }

    // The hash does not depend on how the bytes were chunked.
    {
        std::vector<uint8_t> v(1000);
        for (size_t i = 0; i < v.size(); ++i) v[i] = (uint8_t)(i * 31 + 7);
        Hasher a, b;
        a.Add(v.data(), v.size()); a.Count(v.size());
        for (size_t i = 0; i < v.size(); i += 13) { const size_t n = std::min<size_t>(13, v.size() - i); b.Add(&v[i], n); b.Count(n); }
        CHECK(a.Final() == b.Final());
        Hasher c; v[500] ^= 1; c.Add(v.data(), v.size()); c.Count(v.size());
        CHECK(c.Final() != a.Final());
        Hasher z1, z2; uint8_t zero[8] = {}; z2.Add(zero, 3); z2.Count(3);
        CHECK(z1.Final() != z2.Final());   // trailing zeros change the hash
    }

    // Folders that contain each other are refused before anything moves.
    {
        const fs::path t = Fresh("nest");
        fs::create_directories(t / "fast" / "archive");
        Config c; c.fastRoot = (t / "fast").string(); c.slowRoot = (t / "fast" / "archive").string();
        CHECK(!RunPass(c, {}).ok);
        c.slowRoot = t.string();
        CHECK(!RunPass(c, {}).ok);
        c.slowRoot = (t / "missing").string();
        CHECK(!RunPass(c, {}).ok);
    }

    // Keep everything: a SER and a sidecar in a subfolder move, verified,
    // and the fast tier is freed; a new file waits.
    {
        const fs::path t = Fresh("keepall");
        fs::create_directories(t / "fast" / "moon");
        const fs::path ser = t / "fast" / "Jupiter_1.ser", txt = t / "fast" / "moon" / "Jupiter_1.txt";
        WriteSer(ser.string(), 60, false, true);
        WriteText(txt, "settings\n");
        WriteText(t / "fast" / "new.png", "x");
        WriteText(t / "fast" / "Jupiter_1_quality.txt", "q");
        WriteText(t / "fast" / "autorun_1.txt", "log");                 // not a recording's: stays
        fs::create_directories(t / "fast" / "MoonMap_Test");
        WriteText(t / "fast" / "MoonMap_Test" / "Moon_A1.ser", "x");    // the moon map's own folder: stays
        Age(ser); Age(txt); Age(t / "fast" / "Jupiter_1_quality.txt"); Age(t / "fast" / "autorun_1.txt");
        Age(t / "fast" / "MoonMap_Test" / "Moon_A1.ser");
        const uint64_t h0 = HashOf(ser);
        Config c; c.fastRoot = (t / "fast").string(); c.slowRoot = (t / "slow").string();
        c.chunkBytes = 64 * 1024;
        std::vector<std::string> logs;
        Hooks hk; hk.log = [&](const std::string& s) { logs.push_back(s); };
        const PassResult r = RunPass(c, hk);
        CHECK(r.ok && r.moved == 2 && r.failed == 0 && r.waiting == 1);
        CHECK(fs::exists(t / "fast" / "autorun_1.txt") && fs::exists(t / "fast" / "MoonMap_Test" / "Moon_A1.ser"));
        CHECK(fs::exists(t / "fast" / "moon" / "Jupiter_1.txt"));   // a sidecar only beside its own recording
        CHECK(!fs::exists(ser) && !fs::exists(t / "fast" / "Jupiter_1_quality.txt"));
        CHECK(fs::exists(t / "slow" / "Jupiter_1.ser") && HashOf(t / "slow" / "Jupiter_1.ser") == h0);
        CHECK(fs::exists(t / "slow" / "Jupiter_1_quality.txt"));
        CHECK(fs::exists(t / "fast" / "new.png") && !fs::exists(t / "slow" / "new.png"));
        CHECK(fs::exists(LedgerPath(c.slowRoot)));
        CHECK(logs.size() == 2);
        (void)txt;
        for (const auto& f : r.files)
            if (f.src == ser.string()) CHECK(f.framesIn == 60 && f.framesKept == 60 && f.hash.size() == 16);
        std::printf("  %s\n", Summary(r).c_str());
    }

    // A recording starts mid-copy: the pass stops at once, the original is
    // untouched, the .part stays, and the next pass resumes and finishes.
    {
        const fs::path t = Fresh("pause");
        const fs::path ser = t / "fast" / "Saturn_1.ser";
        WriteSer(ser.string(), 60, false, true);
        Age(ser);
        const uint64_t h0 = HashOf(ser);
        Config c; c.fastRoot = (t / "fast").string(); c.slowRoot = (t / "slow").string();
        c.chunkBytes = 64 * 1024;
        int asks = 0;
        Hooks hk; hk.paused = [&] { return ++asks > 20; };
        const PassResult r1 = RunPass(c, hk);
        CHECK(r1.paused && r1.moved == 0);
        CHECK(fs::exists(ser) && HashOf(ser) == h0);
        const fs::path part = t / "slow" / "Saturn_1.ser.part";
        CHECK(fs::exists(part) && fs::file_size(part) > 0 && fs::file_size(part) < fs::file_size(ser));
        CHECK(!fs::exists(t / "slow" / "Saturn_1.ser"));
        Hooks go;
        const PassResult r2 = RunPass(c, go);
        CHECK(r2.moved == 1 && !fs::exists(ser) && !fs::exists(part));
        CHECK(HashOf(t / "slow" / "Saturn_1.ser") == h0);
    }

    // A different file already on the slow tier is never overwritten; an
    // identical one only frees the source.
    {
        const fs::path t = Fresh("conflict");
        WriteText(t / "fast" / "a.png", "one");
        WriteText(t / "slow" / "a.png", "two");
        WriteText(t / "fast" / "b.png", "same");
        WriteText(t / "slow" / "b.png", "same");
        Age(t / "fast" / "a.png"); Age(t / "fast" / "b.png");
        Config c; c.fastRoot = (t / "fast").string(); c.slowRoot = (t / "slow").string();
        const PassResult r = RunPass(c, {});
        CHECK(r.conflicts == 1 && r.moved == 1);
        CHECK(fs::exists(t / "fast" / "a.png"));
        FILE* f = fopen((t / "slow" / "a.png").string().c_str(), "rb"); char buf[8] = {}; CHECK(fread(buf, 1, 7, f) == 3); fclose(f);
        CHECK(std::string(buf) == "two");
        CHECK(!fs::exists(t / "fast" / "b.png"));
    }

    // Dry run: nothing changes, nothing is written to the ledger.
    {
        const fs::path t = Fresh("dry");
        WriteSer((t / "fast" / "M.ser").string(), 60, false, true);
        Age(t / "fast" / "M.ser");
        Config c; c.fastRoot = (t / "fast").string(); c.slowRoot = (t / "slow").string();
        c.dryRun = true;
        c.policy.keep = Keep::BestPercent;
        const PassResult r = RunPass(c, {});
        CHECK(r.ok && r.files.size() == 1 && r.files[0].outcome == Outcome::WouldTrim);
        CHECK(fs::exists(t / "fast" / "M.ser") && !fs::exists(LedgerPath(c.slowRoot)));
        CHECK(fs::is_empty(t / "slow"));
    }

    // Best 25%: a trimmed SER of the best-ranked frames in recording order
    // with their own timestamps, a 16-bit stack, and the raw freed.
    {
        const fs::path t = Fresh("best");
        const fs::path ser = t / "fast" / "Jupiter_2.ser";
        WriteSer(ser.string(), 120, false, true);
        Age(ser);
        // What the ranking will pick, worked out independently.
        stackreplay::Options so; so.depth = 1;
        const auto ranked = stackreplay::Run(ser.string(), so);
        CHECK(ranked.ok && ranked.scored == 120);
        std::vector<std::pair<float, int64_t>> sc;
        for (const auto& row : ranked.rows) if (row.found) sc.push_back({row.score, row.index});
        std::stable_sort(sc.begin(), sc.end(), [](auto& a, auto& b) { return a.first > b.first; });
        std::vector<int64_t> want;
        for (int i = 0; i < 30; ++i) want.push_back(sc[(size_t)i].second);
        std::sort(want.begin(), want.end());

        ser::Reader src; src.Open(ser.string());
        std::vector<std::vector<uint8_t>> keepFrames;
        for (int64_t i : want) { std::vector<uint8_t> f; src.ReadFrame(i, f); keepFrames.push_back(f); }
        std::vector<int64_t> keepStamps;
        for (int64_t i : want) keepStamps.push_back(src.Timestamp(i));
        src.Close();

        Config c; c.fastRoot = (t / "fast").string(); c.slowRoot = (t / "slow").string();
        c.policy.keep = Keep::BestPercent; c.policy.percent = 25;
        const PassResult r = RunPass(c, {});
        CHECK(r.ok && r.trimmed == 1 && r.failed == 0);
        CHECK(!fs::exists(ser));
        const fs::path out = t / "slow" / "Jupiter_2_best25.ser", st = t / "slow" / "Jupiter_2_best25_stack.fits";
        CHECK(fs::exists(out) && fs::exists(st) && !fs::exists(t / "slow" / "Jupiter_2.ser"));
        ser::Reader rd;
        CHECK(rd.Open(out.string()));
        CHECK(rd.GetInfo().frames == 30 && rd.GetInfo().headerFrames == 30 && rd.GetInfo().hasTimestamps);
        bool same = true;
        for (int k = 0; k < 30 && k < (int)keepFrames.size(); ++k) {
            std::vector<uint8_t> f; rd.ReadFrame(k, f);
            if (f != keepFrames[(size_t)k] || rd.Timestamp(k) != keepStamps[(size_t)k]) same = false;
        }
        CHECK(same);
        rd.Close();
        // The stack: a FITS cube on the superpixel grid, labelled best-25%.
        std::vector<uint8_t> fits;
        CHECK(detail::ReadAll(st.string(), fits) && fits.size() % 2880 == 0);
        const std::string head(fits.begin(), fits.begin() + 2880);
        CHECK(head.find("NAXIS1  =                   96") != std::string::npos);
        CHECK(head.find("best-25%") != std::string::npos);
        CHECK(r.files.size() == 1 && r.files[0].framesIn == 120 && r.files[0].framesKept == 30);
        std::printf("  trimmed: %s\n", r.files[0].note.c_str());
    }

    // Best N% on a SER with nothing to rank keeps it whole and says why.
    {
        const fs::path t = Fresh("blank");
        const fs::path ser = t / "fast" / "Cloud.ser";
        WriteSer(ser.string(), 60, true, false);
        Age(ser);
        const uint64_t h0 = HashOf(ser);
        Config c; c.fastRoot = (t / "fast").string(); c.slowRoot = (t / "slow").string();
        c.policy.keep = Keep::BestPercent;
        const PassResult r = RunPass(c, {});
        if (!r.files.empty()) std::printf("  blank: %s %s\n", OutcomeName(r.files[0].outcome), r.files[0].note.c_str());
        CHECK(r.moved == 1 && r.trimmed == 0);
        CHECK(fs::exists(t / "slow" / "Cloud.ser") && HashOf(t / "slow" / "Cloud.ser") == h0);
        CHECK(r.files.size() == 1 && r.files[0].note.find("kept whole") != std::string::npos);
    }

    // A short SER is kept whole too.
    {
        const fs::path t = Fresh("short");
        WriteSer((t / "fast" / "S.ser").string(), 20, false, true);
        Age(t / "fast" / "S.ser");
        Config c; c.fastRoot = (t / "fast").string(); c.slowRoot = (t / "slow").string();
        c.policy.keep = Keep::BestPercent;
        const PassResult r = RunPass(c, {});
        CHECK(r.moved == 1 && fs::exists(t / "slow" / "S.ser"));
    }

    // A pause during the trim leaves the raw and no partial output.
    {
        const fs::path t = Fresh("bestpause");
        const fs::path ser = t / "fast" / "J.ser";
        WriteSer(ser.string(), 120, false, true);
        Age(ser);
        Config c; c.fastRoot = (t / "fast").string(); c.slowRoot = (t / "slow").string();
        c.policy.keep = Keep::BestPercent;
        int asks = 0;
        Hooks hk; hk.paused = [&] { return ++asks > 140; };   // after ranking, during the write
        const PassResult r = RunPass(c, hk);
        CHECK(r.paused && r.trimmed == 0 && fs::exists(ser));
        CHECK(fs::is_empty(t / "slow"));
    }

    // The worker: nothing moves while the app is busy; once free it moves.
    {
        const fs::path t = Fresh("worker");
        WriteText(t / "fast" / "w.png", "worker");
        Age(t / "fast" / "w.png");
        Config c; c.fastRoot = (t / "fast").string(); c.slowRoot = (t / "slow").string();
        Worker w;
        w.SetBusy(true);
        w.Start(c, 1);
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        CHECK(fs::exists(t / "fast" / "w.png") && w.Passes() == 0);
        w.SetBusy(false);
        for (int i = 0; i < 50 && fs::exists(t / "fast" / "w.png"); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        CHECK(!fs::exists(t / "fast" / "w.png") && fs::exists(t / "slow" / "w.png"));
        w.Stop();
        std::vector<std::string> notes;
        w.DrainNotes(notes);
        bool said = false;
        for (const auto& n : notes) if (n.find("1 moved") != std::string::npos) said = true;
        CHECK(said);
        CHECK(!w.Running());
    }

    // Same drive: refused (nothing to gain, and the copy would double the
    // space before it freed any).
    {
        CHECK(SameDrive("D:\\captures", "d:\\archive"));
        CHECK(!SameDrive("D:\\captures", "S:\\archive"));
        CHECK(!SameDrive("/tmp/a", "/tmp/b"));   // no drive letter: not judged
        tools::ToolOut o;
        CHECK(tools::RunTierMove({"D:\\captures", "D:\\archive"}, o) == 2);
    }

    // The tool.
    {
        const fs::path t = Fresh("tool");
        WriteSer((t / "fast" / "T.ser").string(), 60, false, true);
        Age(t / "fast" / "T.ser");
        tools::ToolOut o;
        CHECK(tools::RunTierMove({(t / "fast").string(), (t / "slow").string(), "--dry-run", "--same-drive-ok"}, o) == 0);
        CHECK(o.text.find("would-move") != std::string::npos && fs::exists(t / "fast" / "T.ser"));
        tools::ToolOut o2;
        CHECK(tools::RunTierMove({(t / "fast").string(), (t / "slow").string(), "--keep", "best 95", "--same-drive-ok"}, o2) == 2);
        tools::ToolOut o3;
        CHECK(tools::RunTierMove({(t / "fast").string(), (t / "slow").string(), "--same-drive-ok"}, o3) == 0);
        CHECK(!fs::exists(t / "fast" / "T.ser") && fs::exists(t / "slow" / "T.ser"));
    }

    std::printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
