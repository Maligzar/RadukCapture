#pragma once
// ThroughputTestController.h - Phase 146.4: THROUGHPUT TEST (Ctrl+Shift+T).
//
// Runs core/ThroughputTest.h's plan, one step after another, the way
// RUN DARKS runs its sets: apply the frame and bit depth, exposure
// 0.1 ms, AE off, high-speed on and USB at its ceiling; settle; record for
// the step's seconds; read the run's drop ledger; write its row; next.
// At the end, or on Stop, the camera is put back exactly as it was.
//
// Two presses, like RUN DARKS and PARK: the first says what it will do and
// asks for the cap, the second runs it.
//
// Pure: the camera and recorder are hooks, tested on Linux
// (tests/throughput_test.cpp).

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "../core/ThroughputTest.h"

namespace raduk::app {

struct ThroughputCameraState {
    int    width = 0, height = 0, bitDepth = 0;
    double exposureMs = 0.0;
    bool   aeEnabled = false, aeAuto = false;
    bool   highSpeed = false;
    int    usbBandwidth = 0;
};

struct ThroughputHooks {
    std::function<ThroughputCameraState()> capture;
    std::function<bool(int w, int h, int bits)> applyFormat;
    std::function<void(double ms)> setExposure;
    std::function<void(bool on)> setAeAuto;
    std::function<void(bool on)> setHighSpeed;
    std::function<int()> setUsbMax;                         // returns the percent set, 0 if unknown
    std::function<bool(const std::string& prefix, double seconds)> startRecording;
    std::function<bool()> recording;
    std::function<void()> stopRecording;
    std::function<raduk::core::DropReport(std::string& file)> lastReport;
    std::function<std::string()> dateLocal;
    std::function<void(const std::string& row)> writeRow;   // appended to the results file
    std::function<void(const ThroughputCameraState&)> restore;
    std::function<void(const std::string&)> log;            // "[THROUGHPUT] ..."
};

class ThroughputTestController {
public:
    enum class Phase { Idle, Armed, Settling, Recording, Done, Stopped, Failed };

    explicit ThroughputTestController(ThroughputHooks h) : m_h(std::move(h)) {}

    std::string Arm(const std::vector<raduk::core::ThroughputStep>& plan, double now) {
        m_plan = plan;
        m_armedAt = now;
        m_rows.clear();
        if (plan.empty()) {
            m_phase = Phase::Idle;
            return "THROUGHPUT TEST: no camera size known - connect the camera first.";
        }
        m_phase = Phase::Armed;
        char b[240];
        std::snprintf(b, sizeof(b),
                      "THROUGHPUT TEST: %d runs at 0.1 ms, about %.0f s. Cap the camera, stop any recording, then press again within %.0f s.",
                      (int)plan.size(), raduk::core::ThroughputPlanSeconds(plan, kSettleSec), kArmSec);
        Log(b);
        for (const auto& s : plan)
            Log("  " + s.label + ": " + std::to_string(s.width) + "x" + std::to_string(s.height) + " " +
                std::to_string(s.bitDepth) + "-bit, " + std::to_string((int)s.seconds) + " s");
        return b;
    }

    bool Confirm(double now) {
        if (m_phase != Phase::Armed) return false;
        if (now - m_armedAt > kArmSec) { m_phase = Phase::Idle; Log("not confirmed in time; press again"); return false; }
        m_saved = m_h.capture ? m_h.capture() : ThroughputCameraState{};
        if (m_h.setAeAuto) m_h.setAeAuto(false);
        if (m_h.setHighSpeed) m_h.setHighSpeed(true);
        m_usb = m_h.setUsbMax ? m_h.setUsbMax() : 0;
        m_index = 0;
        return StartStep(now);
    }

    void Stop(const char* why) {
        if (m_phase == Phase::Idle || m_phase == Phase::Done || m_phase == Phase::Stopped ||
            m_phase == Phase::Failed) return;
        const bool running = m_phase != Phase::Armed;
        if (m_phase == Phase::Recording && m_h.stopRecording) m_h.stopRecording();
        m_phase = Phase::Stopped;
        m_reason = why;
        Log(std::string("stopped: ") + why);
        if (running) Restore();
    }

    void Tick(double now) {
        switch (m_phase) {
        case Phase::Armed:
            if (now - m_armedAt > kArmSec) m_phase = Phase::Idle;
            break;
        case Phase::Settling:
            if (now - m_phaseAt >= kSettleSec) {
                const auto& s = m_plan[m_index];
                if (!m_h.startRecording || !m_h.startRecording(Prefix(m_index), s.seconds)) {
                    Fail("the recording for " + s.label + " would not start");
                    return;
                }
                m_phase = Phase::Recording;
                m_phaseAt = now;
                Log("recording " + s.label);
            }
            break;
        case Phase::Recording: {
            const auto& s = m_plan[m_index];
            const bool rec = m_h.recording && m_h.recording();
            if (rec && now - m_phaseAt >= s.seconds && m_h.stopRecording) m_h.stopRecording();
            if (!rec) {
                RecordRow(now);
                ++m_index;
                if (m_index >= m_plan.size()) {
                    m_phase = Phase::Done;
                    Log("done: " + std::to_string(m_rows.size()) + " row(s) written");
                    Restore();
                } else {
                    StartStep(now);
                }
            } else if (now - m_phaseAt > s.seconds * 3.0 + 60.0) {
                Fail("a run went far past its length");
            }
            break;
        }
        default: break;
        }
    }

    Phase State() const { return m_phase; }
    bool  Running() const { return m_phase == Phase::Settling || m_phase == Phase::Recording; }
    bool  Armed() const { return m_phase == Phase::Armed; }
    const std::vector<std::string>& Rows() const { return m_rows; }
    const std::string& Reason() const { return m_reason; }

    static constexpr double kSettleSec = 3.0;
    static constexpr double kArmSec = 60.0;
    static constexpr double kExposureMs = 0.1;

    static std::string Prefix(size_t i) { return "Throughput_" + std::to_string(i + 1); }

private:
    bool StartStep(double now) {
        const auto& s = m_plan[m_index];
        if (m_h.applyFormat && !m_h.applyFormat(s.width, s.height, s.bitDepth)) {
            // A camera that will not take a step is a finding, not a stop:
            // say so in a row and go on.
            Log("the camera would not take " + s.label + "; skipped");
            m_rows.push_back("| " + Date() + " | (owner: H#) | capped, indoors (146.4 self-test: " + s.label +
                             ") | " + std::to_string(s.width) + "x" + std::to_string(s.height) + " " +
                             std::to_string(s.bitDepth) + "-bit | refused by the camera | | | | | | | | log |");
            if (m_h.writeRow) m_h.writeRow(m_rows.back());
            ++m_index;
            if (m_index >= m_plan.size()) { m_phase = Phase::Done; Restore(); return true; }
            return StartStep(now);
        }
        if (m_h.setExposure) m_h.setExposure(kExposureMs);
        Log("step " + std::to_string(m_index + 1) + " of " + std::to_string(m_plan.size()) + ": " + s.label);
        m_phase = Phase::Settling;
        m_phaseAt = now;
        return true;
    }

    void RecordRow(double now) {
        raduk::core::ThroughputRowInput r;
        r.dateLocal = Date();
        r.step = m_plan[m_index];
        r.exposureMs = kExposureMs;
        r.usbBandwidth = m_usb;
        r.highSpeed = true;
        std::string file;
        if (m_h.lastReport) r.report = m_h.lastReport(file);
        r.source = file.empty() ? "session log" : file;
        r.durationSec = r.report.effectiveFps > 0.0 && r.report.framesWritten > 1
                            ? (double)r.report.framesWritten / r.report.effectiveFps
                            : (now - m_phaseAt);
        m_rows.push_back(raduk::core::ThroughputRow(r));
        if (m_h.writeRow) m_h.writeRow(m_rows.back());
        Log(m_rows.back());
    }

    std::string Date() const { return m_h.dateLocal ? m_h.dateLocal() : std::string("date not read"); }

    void Fail(const std::string& why) {
        m_phase = Phase::Failed;
        m_reason = why;
        Log("failed: " + why);
        Restore();
    }

    void Restore() {
        if (m_h.restore) m_h.restore(m_saved);
        Log("camera settings put back");
    }

    void Log(const std::string& s) { if (m_h.log) m_h.log("[THROUGHPUT] " + s); }

    ThroughputHooks m_h;
    std::vector<raduk::core::ThroughputStep> m_plan;
    std::vector<std::string> m_rows;
    double m_armedAt = 0.0, m_phaseAt = 0.0;
    size_t m_index = 0;
    int m_usb = 0;
    ThroughputCameraState m_saved;
    Phase m_phase = Phase::Idle;
    std::string m_reason;
};

} // namespace raduk::app
