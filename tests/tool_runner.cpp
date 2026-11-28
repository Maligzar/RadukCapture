// The command-line tools run inside the app (core/ToolRunner.h, 2026-11-28).
#include "core/ToolRunner.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace raduk::core::tools;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static bool Has(const ToolOut& o, const char* s) { return o.text.find(s) != std::string::npos; }

template <class T> static void Put(std::vector<uint8_t>& b, size_t at, T v) { memcpy(b.data() + at, &v, sizeof(T)); }

static void WriteSer(const std::string& path, int frames, bool trailer) {
    const int w = 16, h = 8;
    std::vector<uint8_t> b(178, 0);
    memcpy(b.data(), "LUCAM-RECORDER", 14);
    Put<int32_t>(b, 18, 8);        // RGGB
    Put<int32_t>(b, 22, 0);
    Put<int32_t>(b, 26, w);
    Put<int32_t>(b, 30, h);
    Put<int32_t>(b, 34, 8);
    Put<int32_t>(b, 38, frames);
    memcpy(b.data() + 82, "SER instrument", 14);
    for (int i = 0; i < frames; ++i) b.insert(b.end(), (size_t)(w * h), (uint8_t)(40 + i % 100));
    if (trailer) {
        int64_t t = 638000000000000000LL;   // ticks, 100 ns
        for (int i = 0; i < frames; ++i) {
            const size_t at = b.size();
            b.resize(at + 8);
            memcpy(b.data() + at, &t, 8);
            t += (i == 100) ? 3 * 200000 : 200000;   // 20 ms; two frames lost after frame 100
        }
    }
    FILE* f = fopen(path.c_str(), "wb");
    fwrite(b.data(), 1, b.size(), f);
    fclose(f);
}

int main() {
    std::printf("\n=== the tools inside RadukCapture.exe ===\n");
    // No arguments: each says how it is used and returns 2, as its exe did.
    { ToolOut o; CHECK(RunFits2Ser({}, o) == 2 && Has(o, "usage")); }
    { ToolOut o; CHECK(RunSerDropAudit({}, o) == 2 && Has(o, "usage")); }
    { ToolOut o; CHECK(RunFocusReplay({}, o) == 2 && Has(o, "usage")); }
    { ToolOut o; CHECK(RunPhemuLightcurve({}, o) == 2 && Has(o, "usage")); }
    // A bad option returns 2 rather than exiting the app.
    { ToolOut o; CHECK(RunPhemuLightcurve({"x.ser", "--frame"}, o) == 2); }

    // The drop audit on a real SER: same text the exe printed.
    const std::string ser = "tool_runner_test.ser";
    WriteSer(ser, 300, true);
    {
        ToolOut o; const int rc = RunSerDropAudit({ser}, o);
        const auto direct = raduk::core::AuditText(raduk::core::AuditSer(ser), ser);
        CHECK(rc == 0);
        CHECK(o.text == direct);
        std::printf("%s", o.text.c_str());
    }
    // Missing inputs fail with a reason, never a crash.
    { ToolOut o; CHECK(RunFits2Ser({"no_such.fits", "--header"}, o) == 1 && Has(o, "cannot open")); }
    { ToolOut o; CHECK(RunPhemuLightcurve({"no_such.ser", "--list"}, o) == 1 && Has(o, "cannot read")); }
    { ToolOut o; CHECK(RunFocusReplay({"no_such.jsonl"}, o) == 2 && Has(o, "cannot open")); }
    // Focus replay on an empty history: nothing to replay, no regression.
    {
        FILE* f = std::fopen("tool_runner_hist.jsonl", "w"); std::fclose(f);
        ToolOut o; CHECK(RunFocusReplay({"tool_runner_hist.jsonl"}, o) == 0 && Has(o, "No regression"));
    }
    // The light curve's moon list runs on the SER (none found on a flat frame).
    { ToolOut o; CHECK(RunPhemuLightcurve({ser, "--list"}, o) == 0 && Has(o, "Moons on frame 0")); }
    std::remove(ser.c_str()); std::remove("tool_runner_hist.jsonl");

    std::printf("tool_runner: %s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
