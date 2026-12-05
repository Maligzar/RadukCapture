#pragma once
// ============================================================
// ThroughputTest.h -- phase 146.4: the indoor throughput measurement as a
// button (the competitive rescore, 2026-12-05; planned as 146.3 there,
// renumbered because 146.3 is already "write it down")
//
// Phase 146.2 is a written procedure: the camera capped, exposure at
// 0.1 ms so the frame rate and not the exposure is the limit, high-speed
// mode on and USB at its ceiling, three runs at the full sensor in the
// fastest bit depth, then a smaller frame and the full sensor at 16 bits
// for the shape of the curve. Doing it by hand means setting each one and
// copying figures from the log. This plans the same runs from whatever
// camera is attached (Phase 149 rule 1: no model, size or bit depth in
// code) and turns each run's drop ledger into a row in the shape of
// docs/QUALIFICATION.md section 2.1, so a run on the rig is evidence the
// moment it ends.
//
// Pure: tests/throughput_test.cpp.
// ============================================================

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "DropLedger.h"

namespace raduk::core {

struct ThroughputStep {
    int         width = 0, height = 0, bitDepth = 8;
    double      seconds = 60.0;
    std::string label;          // "full sensor, 8-bit, run 1 of 3"
};

struct ThroughputPlanInput {
    int    maxWidth = 0, maxHeight = 0;
    bool   supports16 = true;   // a camera that offers only 8 bits skips that step
    double seconds = 60.0;      // per run
    int    fullRuns = 3;
};

inline int ThroughputRoundDown(int v, int to) { return to > 0 ? (v / to) * to : v; }

// The 146.2 procedure, for the attached camera.
inline std::vector<ThroughputStep> PlanThroughputTest(const ThroughputPlanInput& in) {
    std::vector<ThroughputStep> out;
    if (in.maxWidth <= 0 || in.maxHeight <= 0) return out;
    const double secs = in.seconds > 0.0 ? in.seconds : 60.0;
    const int runs = in.fullRuns > 0 ? in.fullRuns : 1;
    for (int i = 0; i < runs; ++i) {
        ThroughputStep s;
        s.width = in.maxWidth; s.height = in.maxHeight; s.bitDepth = 8; s.seconds = secs;
        s.label = "full sensor, 8-bit, run " + std::to_string(i + 1) + " of " + std::to_string(runs);
        out.push_back(s);
    }
    // A smaller frame: a third of the width and a little under half the
    // height, which on a 3840x2160 sensor is 146.2's own 1280x960. Kept to
    // multiples of 8, which every ZWO sensor accepts for an ROI.
    {
        ThroughputStep s;
        s.width  = ThroughputRoundDown(in.maxWidth / 3, 8);
        s.height = ThroughputRoundDown((in.maxHeight * 4) / 9, 8);
        s.bitDepth = 8; s.seconds = secs;
        if (s.width >= 64 && s.height >= 64) {
            s.label = "smaller frame, 8-bit";
            out.push_back(s);
        }
    }
    if (in.supports16) {
        ThroughputStep s;
        s.width = in.maxWidth; s.height = in.maxHeight; s.bitDepth = 16; s.seconds = secs;
        s.label = "full sensor, 16-bit";
        out.push_back(s);
    }
    return out;
}

inline double ThroughputPlanSeconds(const std::vector<ThroughputStep>& plan, double settleSec) {
    double t = 0.0;
    for (const auto& s : plan) t += s.seconds + settleSec;
    return t;
}

// One QUALIFICATION.md section 2.1 row. Columns, in that table's order:
// Date | Config | Target | Frame | Exposure | Frames | Duration |
// Sustained rate | MB/s | Dropped (SDK, buffer) | Timestamp gaps |
// Limited by | Source. Config is left for the owner (H1 is this rig
// today): which configuration a run belongs to is a fact about the rig,
// not something the app can see.
struct ThroughputRowInput {
    std::string dateLocal;      // "2026-12-05 21:14"
    ThroughputStep step;
    double      exposureMs = 0.1;
    int         usbBandwidth = 0;   // percent, 0 = not known
    bool        highSpeed = true;
    DropReport  report;
    double      durationSec = 0.0;
    std::string source;         // the SER's file name, or the log
};

inline std::string ThroughputRow(const ThroughputRowInput& r) {
    const DropReport& d = r.report;
    const double bytesPerFrame = (double)r.step.width * r.step.height * (r.step.bitDepth > 8 ? 2 : 1);
    const double mbs = d.effectiveFps * bytesPerFrame / 1e6;
    char frame[96];
    if (r.usbBandwidth > 0)
        std::snprintf(frame, sizeof(frame), "%dx%d %d-bit, USB %d, high-speed %s",
                      r.step.width, r.step.height, r.step.bitDepth, r.usbBandwidth, r.highSpeed ? "on" : "off");
    else
        std::snprintf(frame, sizeof(frame), "%dx%d %d-bit, USB not read, high-speed %s",
                      r.step.width, r.step.height, r.step.bitDepth, r.highSpeed ? "on" : "off");
    char rate[96];
    if (d.haveTiming)
        std::snprintf(rate, sizeof(rate), "%.1f fps (interval median %.2f ms)", d.effectiveFps, d.medianIntervalMs);
    else
        std::snprintf(rate, sizeof(rate), "not measured (under 3 frames)");
    char b[700];
    std::snprintf(b, sizeof(b),
                  "| %s | (owner: H#) | capped, indoors (146.4 self-test: %s) | %s | %.2f ms | %llu | %.1f s | %s | %.1f | %llu, %llu | %llu | %s | %s |",
                  r.dateLocal.c_str(), r.step.label.c_str(), frame, r.exposureMs,
                  (unsigned long long)d.framesWritten, r.durationSec, rate, mbs,
                  (unsigned long long)d.droppedSdk, (unsigned long long)d.droppedBuffer,
                  (unsigned long long)d.gaps,
                  d.exposureLimited ? "the exposure" : "transfer (USB, read-out or our side)",
                  r.source.c_str());
    return b;
}

} // namespace raduk::core
