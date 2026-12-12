// ============================================================
//  Phase 140.3: the display stretch chosen from the target
//
//    1. A dim, correctly exposed planet (bright side at 80 of 255) is
//       shown with its bright side near 90% of the screen, the sky dark.
//    2. A planet already bright is not darkened: the white point stays
//       at full range.
//    3. A faint target is amplified at most 8 times.
//    4. No target: nothing is changed.
//    5. The 12-bit table for RAW16 (2026-12-12) agrees with the 8-bit
//       one at every 8-bit value, and between them shows the tones the
//       8-bit one bands into a single step.
// ============================================================

#include "core/DisplayStretch.h"

#include <cstdio>
#include <string>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static int Shown(const StretchPoints& s, int v) {
    int o = (v - s.black) * 255 / (s.white - s.black);
    return o < 0 ? 0 : (o > 255 ? 255 : o);
}

int main() {
    printf("Display stretch (phase 140.3)\n");

    printf("\n1. A dim planet\n");
    {
        const StretchPoints s = AutoStretchFor(true, 8.0f, 80.0f);
        Check(s.apply, "applied");
        const int hi = Shown(s, 80), sky = Shown(s, 8);
        Check(hi >= 220 && hi <= 240, "the bright side shows at about 90%", std::to_string(hi));
        Check(sky == 0, "the sky shows black", std::to_string(sky));
    }

    printf("\n2. A bright planet\n");
    {
        const StretchPoints s = AutoStretchFor(true, 8.0f, 240.0f);
        Check(s.apply && s.white == 255, "the white point stays at 255: never darkened", std::to_string(s.white));
        Check(Shown(s, 240) >= 238, "the planet shows as bright as it is", std::to_string(Shown(s, 240)));
    }

    printf("\n3. A faint target\n");
    {
        const StretchPoints s = AutoStretchFor(true, 10.0f, 14.0f);
        Check(s.apply && (s.white - s.black) >= 255 / 8, "amplified at most 8 times",
              std::to_string(s.black) + "-" + std::to_string(s.white));
    }

    printf("\n4. No target\n");
    Check(!AutoStretchFor(false, 8.0f, 80.0f).apply, "no target: the stretch is left alone");
    Check(!AutoStretchFor(true, 50.0f, 40.0f).apply, "a highlight under the sky: left alone");

    printf("\n5. The 12-bit table for RAW16\n");
    {
        bool same = true;
        int firstOff = -1;
        const int pts[][2] = {{0, 255}, {8, 40}, {12, 46}, {0, 32}, {100, 101}, {30, 30}};
        for (const auto& pt : pts) {
            uint8_t lut[4096];
            BuildStretchLut12(pt[0], pt[1], lut);
            const int span = pt[1] > pt[0] ? pt[1] - pt[0] : 1;
            for (int v = 0; v < 256; v++) {
                int o = (v - pt[0]) * 255 / span;
                o = o < 0 ? 0 : (o > 255 ? 255 : o);
                if (lut[v * 16] != o) { same = false; if (firstOff < 0) firstOff = v; }
            }
        }
        Check(same, "it matches the 8-bit table at every 8-bit value",
              firstOff < 0 ? "" : "first off at " + std::to_string(firstOff));

        // Stretched 8 times (black 8, white 40): one 8-bit step covers
        // about 8 output levels, all of which the 12-bit table can show.
        uint8_t lut[4096];
        BuildStretchLut12(8, 40, lut);
        int levels = 0, last = -1;
        for (int v = 20 * 16; v < 21 * 16; v++)
            if (lut[v] != last) { levels++; last = lut[v]; }
        Check(levels >= 6, "inside one 8-bit step it shows the tones between",
              std::to_string(levels) + " levels where 8 bits shows 1");
    }

    printf("\n%s\n", g_fail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return g_fail == 0 ? 0 : 1;
}
