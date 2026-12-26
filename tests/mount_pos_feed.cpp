// ============================================================
//  The mount's position on its own thread (core/MountPosFeed.h)
//
//  Phase 227.0. On 2026-12-19 the app read no mount position for about
//  67 s, twice, while a 4K recording's cache flushed: the read was started
//  from the window's loop, which the stop held. Now:
//    1. every reading is kept, with its time, until the window drains it;
//    2. a window that stalls past a flush loses nothing (17 minutes kept);
//    3. past that the oldest go, and are counted, never silently;
//    4. a stretch with no reading is found and named, with what the camera
//       was doing;
//    5. main.cpp reads on a thread of its own and feeds every reading to
//       HOME's count at its own time.
// ============================================================

#include "core/MountPosFeed.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <algorithm>

using namespace raduk::core::mountpos;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& why = "") {
    printf("  %s %s%s%s\n", ok ? "ok  " : "FAIL", what, why.empty() ? "" : ": ", why.c_str());
    if (!ok) ++g_fail;
}
static bool Has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }
static std::string ReadSrc(const char* rel) {
    const char* pre[] = { "", "../", "../../", "../../../", "../../../../" };
    for (const char* p : pre) {
        std::ifstream f(std::string(p) + rel, std::ios::binary);
        if (f) { std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
    }
    return "";
}
static Sample S(double t, double az) { Sample s; s.tS = t; s.zOk = true; s.zAz = az; s.zAlt = 40; s.eOk = true; s.eAz = az; return s; }

int main() {
    printf("mount position feed\n");
    {   // 1, 2
        Feed f;
        // A 67 s flush at one reading every 2 s, the window not running.
        for (int i = 0; i < 34; ++i) f.Push(S(1000.0 + 2.0 * i, i >= 20 ? 180.033 : 180.0));
        Check(f.Waiting() == 34, "1. every reading through a 67 s stall is kept", std::to_string(f.Waiting()));
        const auto v = f.Drain();
        bool ordered = v.size() == 34;
        for (size_t i = 1; i < v.size(); ++i) ordered &= v[i].tS > v[i - 1].tS;
        Check(ordered, "1. drained oldest first, each with its own time");
        Check(f.Waiting() == 0 && f.Drain().empty(), "1. drained once");
        Sample l;
        Check(f.Latest(l) && l.tS == 1066.0 && f.Seq() == 34, "1. the latest reading stays readable");
        Check(Feed::kMax * kReadMs / 1000 >= 15 * 60, "2. room for 15 minutes and more at the read rate",
              std::to_string(Feed::kMax * kReadMs / 1000) + " s");
    }
    {   // 3
        Feed f;
        for (size_t i = 0; i < Feed::kMax + 10; ++i) f.Push(S((double)i, 0));
        const auto v = f.Drain();
        Check(v.size() == Feed::kMax && f.Dropped() == 10 && v.front().tS == 10.0,
              "3. past the bound the oldest go, counted", std::to_string(f.Dropped()));
    }
    {   // threads
        Feed f;
        std::thread w([&] { for (int i = 0; i < 300; ++i) f.Push(S(i, 0)); });
        size_t got = 0;
        for (int k = 0; k < 2000 && got < 300; ++k) got += f.Drain().size();
        w.join();
        got += f.Drain().size();
        Check(got == 300, "1. a writer thread and a draining one: nothing lost", std::to_string(got));
    }
    {   // 4
        GapWatch g(5.0);
        double t = 0, worst = 0;
        for (int i = 0; i < 10; ++i, t += 2.0) worst = (std::max)(worst, g.Ok(t));
        Check(worst == 0.0, "4. reads every 2 s: no gap");
        const double gap = g.Ok(t + 65.0);
        Check(gap > 66.9 && gap < 67.1 && g.Count() == 1 && g.Worst() == gap, "4. a 67 s stretch is found",
              std::to_string(gap));
        const std::string a = GapLine(gap, true, 1234), b = GapLine(gap, true, 0), c = GapLine(7.5, false, 0);
        Check(Has(a, "67.0 s while a recording was flushing"), "4. named: flushing", a);
        Check(Has(b, "while recording") && !Has(b, "flushing"), "4. named: recording", b);
        Check(Has(c, "for 7.5 s (the reads"), "4. named: neither", c);
    }
    {   // 5
        const std::string app = ReadSrc("src/main.cpp");
        Check(!app.empty(), "5. main.cpp found");
        Check(Has(app, "mposReader.th = std::thread(") && Has(app, "mposFeed.Push(s)"),
              "5. the reads run on a thread of their own");
        Check(!Has(app, "static std::atomic<bool>  altPending"), "5. not from the window's loop any more");
        Check(Has(app, "mposFeed.Drain()") && Has(app, "for (const auto& s : samples) homeTake(s)"),
              "5. the window takes every queued reading");
        Check(Has(app, "homeAfterSample(s.tS)") && Has(app, "homeMoves.Feed(tS,"),
              "5. the move log takes each reading at its own time");
        Check(Has(app, "mountpos::GapLine("), "5. a gap is logged");
    }
    printf(g_fail ? "FAILED: %d\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
