// retro_ring: phase 186.0. The last N seconds in a fixed RAM pool, oldest
// overwritten, saved time-contiguous with their own stamps. Phase 224.0
// (plan A0.3): Commit(), the copy under the lock, is gone; every read
// here is Freeze() and Thaw(), the path the app uses.
#include <cstring>
#include "core/RetroRing.h"
#include <cmath>
#include <cstdio>
#include <thread>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    // 1. Sizing: seconds x fps, unless RAM runs out first. The plan's own
    // example: 640x480 8-bit at 200 fps is ~61 MB/s, so 8 GB holds ~130 s.
    {
        const auto a = SizeRetroRing(60.0, 200.0, 640 * 480, 8ull << 30);
        CHECK(a.frames == 12000 && !a.ramLimited && a.seconds == 60.0);
        const auto b = SizeRetroRing(180.0, 200.0, 640 * 480, 8ull << 30);
        CHECK(b.ramLimited && b.frames == (size_t)((8ull << 30) / (640 * 480)));
        CHECK(b.seconds > 139.0 && b.seconds < 140.0);
        CHECK(SizeRetroRing(0, 200, 1, 1).frames == 0 && SizeRetroRing(10, 0, 1, 1).frames == 0);
    }
    // 2. Overwrite: a 5-slot ring fed 8 frames keeps 4..8, oldest first.
    {
        RetroRing r;
        CHECK(r.Configure(5, 4));
        for (int i = 1; i <= 8; ++i) {
            uint8_t f[4] = {(uint8_t)i, 0, 0, (uint8_t)i};
            CHECK(r.Push(f, 4, i * 0.1));
        }
        CHECK(r.Count() == 5);
        const auto all = r.Freeze(1.0, 0.0);
        CHECK(all.size() == 5 && all.front().data[0] == 4 && all.back().data[0] == 8);
        CHECK(all.front().sequence + 4 == all.back().sequence);
        for (size_t i = 1; i < all.size(); ++i) CHECK(all[i].timestamp > all[i - 1].timestamp);
        r.Thaw();
        CHECK(std::fabs(r.SpanSeconds() - 0.4) < 1e-9);
        // The last 0.25 s before t = 0.8: frames at 0.6, 0.7, 0.8.
        const auto tail = r.Freeze(0.8, 0.25);
        CHECK(tail.size() == 3 && tail.front().data[0] == 6);
        r.Thaw();
        // Saving reads in place: the ring still holds everything.
        CHECK(r.Count() == 5);
    }
    // 3. A frame of another size clears the ring and is not kept.
    {
        RetroRing r; r.Configure(3, 4);
        uint8_t f[8] = {};
        r.Push(f, 4, 1.0); r.Push(f, 4, 2.0);
        CHECK(!r.Push(f, 8, 3.0));
        CHECK(r.Count() == 0 && r.SizeResets() == 1);
        CHECK(r.Push(f, 4, 4.0) && r.Count() == 1);
    }
    // 4. Unconfigured or impossible: nothing kept, nothing thrown.
    {
        RetroRing r;
        uint8_t f[4] = {};
        CHECK(!r.Push(f, 4, 1.0) && r.Freeze(1.0, 0).empty());
        r.Thaw();
        CHECK(!r.Configure(0, 4) && r.Capacity() == 0);
    }
    // 5. Push from one thread while another freezes and thaws: every view
    // is contiguous and in order, and the capture thread is never held
    // longer than one frame's copy (the views are made without copying).
    {
        RetroRing r; r.Configure(64, 16);
        bool ok = true;
        std::thread cap([&] {
            uint8_t f[16] = {};
            for (int i = 0; i < 20000; ++i) { f[0] = (uint8_t)i; r.Push(f, 16, i * 0.001); }
        });
        for (int k = 0; k < 200; ++k) {
            const auto c = r.Freeze(1e9, 0.0);
            for (size_t i = 1; i < c.size(); ++i)
                if (c[i].sequence != c[i - 1].sequence + 1) ok = false;
            r.Thaw();
        }
        cap.join();
        CHECK(ok);
    }

    // 186.1: Freeze gives a view without a copy; pushes meanwhile are
    // counted and not kept; Configure waits; Thaw resumes.
    {
        RetroRing r;
        CHECK(r.Configure(10, 4));
        uint8_t f[4];
        for (int i = 0; i < 12; ++i) { std::memset(f, i, 4); r.Push(f, 4, i * 0.1); }
        auto v = r.Freeze(1.15, 0.5);   // stamps 0.7 .. 1.1
        CHECK(r.Frozen());
        CHECK(v.size() == 5);
        CHECK(v.front().data[0] == 7 && v.back().data[0] == 11);
        for (size_t i = 1; i < v.size(); ++i) CHECK(v[i].sequence == v[i - 1].sequence + 1);
        std::memset(f, 99, 4);
        CHECK(!r.Push(f, 4, 1.2));
        CHECK(r.SkippedWhileFrozen() == 1);
        CHECK(v.back().data[0] == 11);   // the view was not overwritten
        CHECK(!r.Configure(5, 4));       // refused while a writer reads
        r.Thaw();
        CHECK(!r.Frozen());
        CHECK(r.Push(f, 4, 1.3));
        CHECK(r.Count() == 10);
        auto all = r.Freeze(0, 0.0);
        CHECK(all.size() == 10);
        r.Thaw();
    }

    if (fails) { std::printf("retro_ring: %d failure(s)\n", fails); return 1; }
    std::printf("retro_ring: all passed\n");
    return 0;
}
