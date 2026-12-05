// throughput_test: phase 146.4. The 146.2 procedure planned from the
// attached camera, run step by step with the camera put back afterwards,
// and every run's drop ledger turned into a QUALIFICATION.md row.
#include "core/ThroughputTest.h"
#include "app/ThroughputTestController.h"
#include <cstdio>

using namespace raduk::core;
using namespace raduk::app;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    // 1. The plan, from the sensor: three full 8-bit runs, 146.2's own
    // 1280x960 on a 3840x2160 sensor, then full 16-bit.
    {
        ThroughputPlanInput in; in.maxWidth = 3840; in.maxHeight = 2160; in.seconds = 60;
        const auto p = PlanThroughputTest(in);
        CHECK(p.size() == 5);
        CHECK(p[0].width == 3840 && p[0].height == 2160 && p[0].bitDepth == 8);
        CHECK(p[2].label.find("run 3 of 3") != std::string::npos);
        CHECK(p[3].width == 1280 && p[3].height == 960 && p[3].bitDepth == 8);
        CHECK(p[4].bitDepth == 16 && p[4].width == 3840);
        CHECK(ThroughputPlanSeconds(p, 3.0) == 5 * 63.0);
        // Another sensor, no 16-bit: sizes follow the camera, the step goes.
        in.maxWidth = 1936; in.maxHeight = 1096; in.supports16 = false;
        const auto q = PlanThroughputTest(in);
        CHECK(q.size() == 4 && q[3].width % 8 == 0 && q[3].height % 8 == 0 && q[3].bitDepth == 8);
        // No camera: no plan.
        CHECK(PlanThroughputTest(ThroughputPlanInput{}).empty());
    }
    // 2. A row, in QUALIFICATION.md 2.1's 13 columns, with measured figures only.
    {
        ThroughputRowInput r;
        r.dateLocal = "2026-12-05 21:14";
        r.step = {3840, 2160, 8, 60.0, "full sensor, 8-bit, run 1 of 3"};
        r.usbBandwidth = 100;
        r.report.framesWritten = 2820; r.report.effectiveFps = 47.0; r.report.medianIntervalMs = 21.28;
        r.report.droppedSdk = 2; r.report.gaps = 1; r.report.haveTiming = true;
        r.durationSec = 60.0; r.source = "Throughput_1_211400.ser";
        const std::string row = ThroughputRow(r);
        int bars = 0; for (char c : row) bars += c == '|';
        CHECK(bars == 14);
        CHECK(row.find("47.0 fps") != std::string::npos);
        CHECK(row.find("389.8") != std::string::npos);            // 47 x 3840 x 2160 bytes
        CHECK(row.find("2, 0") != std::string::npos);
        CHECK(row.find("transfer") != std::string::npos);
        CHECK(row.find("USB 100") != std::string::npos);
        r.report.haveTiming = false; r.usbBandwidth = 0;
        const std::string thin = ThroughputRow(r);
        CHECK(thin.find("not measured") != std::string::npos && thin.find("USB not read") != std::string::npos);
    }
    // 3. The run: two presses, each step settles, records, writes its row;
    // a refused step is a row, not a stop; the camera comes back.
    {
        int applied = 0, started = 0, stops = 0, restored = 0;
        bool rec = false, hs = false, ae = true;
        std::vector<std::string> rows;
        ThroughputHooks h;
        h.capture = [] { ThroughputCameraState s; s.width = 640; s.height = 480; s.bitDepth = 16; s.exposureMs = 20; s.aeEnabled = true; return s; };
        h.applyFormat = [&](int w, int, int bits) { ++applied; return !(w == 1280 && bits == 8); };   // the smaller frame refused
        h.setExposure = [](double) {};
        h.setAeAuto = [&](bool on) { ae = on; };
        h.setHighSpeed = [&](bool on) { hs = on; };
        h.setUsbMax = [] { return 100; };
        h.startRecording = [&](const std::string&, double) { ++started; rec = true; return true; };
        h.recording = [&] { return rec; };
        h.stopRecording = [&] { ++stops; rec = false; };
        h.lastReport = [](std::string& f) { DropReport d; d.framesWritten = 100; d.effectiveFps = 50; d.haveTiming = true; f = "x.ser"; return d; };
        h.dateLocal = [] { return std::string("2026-12-05 21:00"); };
        h.writeRow = [&](const std::string& r) { rows.push_back(r); };
        h.restore = [&](const ThroughputCameraState& s) { ++restored; CHECK(s.width == 640 && s.exposureMs == 20); };
        ThroughputTestController c(h);
        ThroughputPlanInput in; in.maxWidth = 3840; in.maxHeight = 2160; in.seconds = 10; in.fullRuns = 1;
        const auto plan = PlanThroughputTest(in);   // full8, 1280x960 8-bit (refused), full16
        CHECK(c.Arm(plan, 0.0).find("Cap the camera") != std::string::npos && c.Armed());
        CHECK(!c.Confirm(100.0) && !c.Armed());      // too late
        c.Arm(plan, 200.0);
        CHECK(c.Confirm(201.0) && c.Running() && !ae && hs);
        double t = 201.0;
        for (int i = 0; i < 200 && c.Running(); ++i) { t += 1.0; c.Tick(t); }
        CHECK(c.State() == ThroughputTestController::Phase::Done);
        CHECK(started == 2 && stops == 2 && rows.size() == 3 && restored == 1);
        CHECK(rows[1].find("refused by the camera") != std::string::npos);
        CHECK(rows[2].find("16-bit") != std::string::npos);
    }
    // 4. Stop mid-run: the recording ends and the camera comes back.
    {
        bool rec = false; int restored = 0, stops = 0;
        ThroughputHooks h;
        h.startRecording = [&](const std::string&, double) { rec = true; return true; };
        h.recording = [&] { return rec; };
        h.stopRecording = [&] { rec = false; ++stops; };
        h.restore = [&](const ThroughputCameraState&) { ++restored; };
        ThroughputTestController c(h);
        ThroughputPlanInput in; in.maxWidth = 3840; in.maxHeight = 2160;
        c.Arm(PlanThroughputTest(in), 0.0); c.Confirm(1.0);
        c.Tick(5.0);   // settled, recording
        CHECK(c.State() == ThroughputTestController::Phase::Recording);
        c.Stop("emergency stop");
        CHECK(!rec && stops == 1 && restored == 1 && c.State() == ThroughputTestController::Phase::Stopped);
    }

    if (fails) { std::printf("throughput_test: %d failure(s)\n", fails); return 1; }
    std::printf("throughput_test: all passed\n");
    return 0;
}
