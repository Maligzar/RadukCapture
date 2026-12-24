// 2026-12-23: tests for core/StorageView.h, the storage picture on the
// OUTPUT tab.
#include "core/StorageView.h"
#include <cstdio>
#include <string>

using namespace raduk::core::storage;
static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
    std::printf("  [%s] %s%s%s\n", ok ? "PASS" : "FAIL", what, got.empty() ? "" : "  -> ", got.c_str());
    if (!ok) ++g_fail;
}

static Inputs Rig() {
    Inputs in;
    in.drives = { { 'C', 1000000000000ULL, 300000000000ULL },     // 1 TB, 300 GB free
                  { 'E', 1000000000000ULL, 413000000000ULL } };   // the owner's capture drive
    in.captureDrive = 'E';
    in.fps = 100.0;
    in.frameBytes = 640.0 * 480.0;       // 30.7 MB/s
    in.byFrames = false; in.limitSec = 60.0; in.runs = 10;
    return in;
}

int main() {
    std::printf("\n=== storage view ===\n");
    std::printf("1. The capture drive and the plan\n");
    {
        const Picture p = Build(Rig());
        Check(p.haveCapture && p.cap.letter == 'E' && p.cap.freeText == "413 GB free" && p.cap.totalText == "of 1.00 TB",
              "E: 413 GB free of 1.00 TB", p.cap.freeText + " " + p.cap.totalText);
        Check(std::abs(p.cap.usedFrac - 0.587) < 0.001 && p.cap.tone == Tone::Good, "58.7% used, fine");
        Check(p.others.size() == 1 && p.others[0].letter == 'C', "C: among the other drives");
        Check(p.rateText.find("31 MB/s") != std::string::npos && p.rateText.find("3 h 44 min") != std::string::npos,
              "at 31 MB/s: 3 h 44 min of recording", p.rateText);
        Check(p.havePlan && p.planFits && p.planText.find("10 runs of 60 s: about 18.4 GB, fits; 395 GB left after") == 0 &&
              p.planTone == Tone::Good, "10 runs of 60 s fit", p.planText);
        Check(std::abs(p.planFrac - 0.0184) < 0.0005, "the plan's share of the drive drawn: 1.8%");
    }
    std::printf("2. A plan that does not fit, and one that leaves little\n");
    {
        Inputs in = Rig();
        in.byFrames = true; in.limitFrames = 10000;   // 640 x 480: 3.07 GB a run
        in.runs = 150;
        Picture p = Build(in);
        Check(p.havePlan && !p.planFits && p.planTone == Tone::Bad &&
              p.planText.find("does not fit: room for 134 of 150") != std::string::npos, "150 runs of 10000 frames: room for 134", p.planText);
        in.runs = 110;
        p = Build(in);
        Check(p.planFits && p.planTone == Tone::Caution, "110 runs fit but leave 75 GB: caution", p.planText);
    }
    std::printf("3. Free space tones, no plan, no stream, no drive\n");
    {
        Inputs in = Rig();
        in.drives[1].freeBytes = 15000000000ULL;
        Check(Build(in).cap.tone == Tone::Bad, "15 GB free: bad");
        in.drives[1].freeBytes = 60000000000ULL;
        Check(Build(in).cap.tone == Tone::Caution, "60 GB free: caution");
        in = Rig(); in.limitSec = 0;
        Picture p = Build(in);
        Check(!p.havePlan && p.planTone == Tone::Dim && p.planText.find("no time limit") == 0, "no limit: says a run goes until stopped", p.planText);
        in = Rig(); in.fps = 0;
        p = Build(in);
        Check(p.rateText.find("no stream") == 0 && !p.havePlan, "no stream: no recording time, no plan size for a time limit", p.rateText);
        in = Rig(); in.captureDrive = 'Z';
        p = Build(in);
        Check(!p.haveCapture && p.noCapture.find("Z:") != std::string::npos && p.others.size() == 2, "Z: not scanned: says so, lists the rest", p.noCapture);
    }
    std::printf("4. Repaint only on change\n");
    {
        const Picture a = Build(Rig());
        Check(Build(Rig()) == a, "the same state: the same picture");
        Inputs in = Rig(); in.runs = 9;
        Check(!(Build(in) == a), "RUNS changed: repaint");
    }
    std::printf("5. Sizes and durations\n");
    {
        Check(Size(1.5e12) == "1.50 TB" && Size(413e9) == "413 GB" && Size(18.4e9) == "18.4 GB" && Size(2.25e9) == "2.25 GB" &&
              Size(512e6) == "512 MB", "size text", Size(18.4e9));
        Check(Duration(13440) == "3 h 44 min" && Duration(600) == "10 min" && Duration(42) == "42 s" && Duration(400000) == "111 h",
              "duration text", Duration(13440));
    }
    std::printf("%s (%d failure%s)\n", g_fail ? "SOME CHECKS FAILED" : "ALL PASSED", g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}
