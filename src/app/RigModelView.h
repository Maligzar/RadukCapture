#pragma once
// ============================================================
//  RigModelView -- phase 205.0: TOOLS > RIG MODEL...
//
//  The window that shows core/RigModel.h's fit of telemetry.db: each term,
//  its figures and how much it rests on. Read-only: REFRESH reads the
//  database again on a thread of its own; nothing here moves anything.
//
//  Temperatures follow the unit chosen in Settings (TempText.h); the
//  database and the Markdown report stay in Celsius.
//
//  Pure: the reading comes in as a function, so tests/rig_model_view.cpp
//  runs every state on Linux. The window reads View() at its readout rate.
// ============================================================

#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include "LinesView.h"
#include "../core/RigModel.h"
#include "../core/TempText.h"

namespace raduk::app {

namespace rmod = raduk::core::rigmodel;

struct RigModelState {
    enum class Step { Idle, Reading, Ready, Error };
    Step step = Step::Idle;
    std::string error;
    rmod::Model model;
    std::string readAt;        // "21:04", when the model was read
};

inline std::string RmDeg() { return "\xC2\xB0"; }   // the degree sign, UTF-8

inline LinesView BuildRigModelView(const RigModelState& s, raduk::core::TempUnit u) {
    using T = ViewLine::Tone;
    LinesView v;
    const bool busy = s.step == RigModelState::Step::Reading;
    v.buttons.push_back({"REFRESH", busy ? "READING..." : "REFRESH", !busy, T::Accent});
    // No default argument on the lambda: MSVC does not resolve the alias there.
    auto line = [&](const std::string& t, ViewLine::Tone tone) { v.lines.push_back({t, tone, false}); };
    auto head = [&](const std::string& t) { v.lines.push_back({t, ViewLine::Tone::Accent, true}); };
    char b[320];

    switch (s.step) {
        case RigModelState::Step::Idle:
            v.headline = "Rig model";
            line("Press REFRESH to read telemetry.db.", T::Dim);
            return v;
        case RigModelState::Step::Reading:
            v.headline = "Rig model: reading telemetry.db";
            return v;
        case RigModelState::Step::Error:
            v.headline = "Rig model: telemetry.db could not be read";
            line(s.error, T::Bad);
            return v;
        case RigModelState::Step::Ready:
            break;
    }

    const rmod::Model& m = s.model;
    snprintf(b, sizeof b, "Rig model: %d night%s of telemetry (read %s)", m.nights, m.nights == 1 ? "" : "s", s.readAt.c_str());
    v.headline = b;
    line("Read-only: nothing in the app acts on this model yet.", T::Dim);
    for (const auto& n : m.notes) line(n, T::Warn);

    auto conf = [](rmod::Confidence c) { return std::string(rmod::ConfidenceText(c)); };
    auto toneOf = [](rmod::Confidence c) { return c == rmod::Confidence::NotEnough ? ViewLine::Tone::Dim : ViewLine::Tone::Normal; };

    head("Tracking by sky region (locked error)");
    if (m.bands.empty()) line("No locked tracking yet.", T::Dim);
    for (const auto& x : m.bands) {
        const std::string az = std::isfinite(x.azRate) ? rmod::Fmt("%.0f", x.azRate) + RmDeg() + "/h" : std::string("-");
        snprintf(b, sizeof b, "%s %d-%d%s: %.1f\" median, %.1f\" at 90%%, %.1f h locked, az %s  -  %s%s",
                 x.side == 'E' ? "East" : "West", x.lo, x.lo + 10, RmDeg().c_str(), x.median, x.p90, x.hours,
                 az.c_str(), conf(x.conf).c_str(), x.needsHelp ? ", needs help" : "");
        line(b, x.needsHelp ? T::Warn : toneOf(x.conf));
    }
    snprintf(b, sizeof b, "Lock losses: %d lost, %d abandoned.", m.lost, m.abandoned);
    line(b, T::Dim);

    head("Error against azimuth rate");
    if (std::isfinite(m.rate.slope))
        snprintf(b, sizeof b, "+%.2f\" for each 10%s/h of azimuth rate, %.2f\" at none (%d minutes)  -  %s",
                 m.rate.Per10(), RmDeg().c_str(), m.rate.intercept, m.rate.minutes, conf(m.rate.conf).c_str());
    else
        snprintf(b, sizeof b, "Not fitted: %s", m.rate.why.c_str());
    line(b, toneOf(m.rate.conf));

    head("Focus per degree");
    if (m.focus.empty()) line("No focus sweep with a followup and a temperature yet.", T::Dim);
    const char* unit = raduk::core::TempUnitKey(u);
    for (const auto& f : m.focus) {
        if (f.ok) {
            // Steps per degree in the chosen unit: per degree F is per degree C over 1.8.
            const double per = u == raduk::core::TempUnit::C ? f.slope : f.slope / 1.8;
            snprintf(b, sizeof b, "%s: %.0f steps per %s%s, %d points  -  %s", f.key.c_str(), per, RmDeg().c_str(), unit,
                     f.points, f.confident ? "confident" : ("not confident: " + raduk::core::focustemp::WhyText(f, {}, u)).c_str());
        } else {
            snprintf(b, sizeof b, "%s: no slope yet (%d points)", f.key.c_str(), f.points);
        }
        line(b, f.confident ? T::Normal : T::Dim);
    }

    if (!m.focusDisagree.empty()) line("The targets disagree: no slope is usable.", T::Warn);

    head("Temperature (EAF probe)");
    if (std::isfinite(m.cooling.ratePerHour)) {
        snprintf(b, sizeof b, "The EAF probe falls %+.1f%s%s per hour over %zu night%s  -  %s",
                 raduk::core::TempDeltaIn(m.cooling.ratePerHour, u), RmDeg().c_str(), unit, m.cooling.nights.size(),
                 m.cooling.nights.size() == 1 ? "" : "s", conf(m.cooling.conf).c_str());
        line(b, toneOf(m.cooling.conf));
    } else {
        line("No night with two hours of focuser readings yet.", T::Dim);
    }
    if (std::isfinite(m.cooling.cameraLead)) {
        snprintf(b, sizeof b, "The camera sensor runs %.1f%s%s above the EAF probe.",
                 raduk::core::TempDeltaIn(m.cooling.cameraLead, u), RmDeg().c_str(), unit);
        line(b, T::Normal);
    }
    if (std::isfinite(m.stepsPerHour)) {
        snprintf(b, sizeof b, "Focus walks about %.0f steps per hour at that rate.", m.stepsPerHour);
        line(b, T::Normal);
    }

    head("GoTo arrival");
    if (m.pointing.arrivals) {
        snprintf(b, sizeof b, "%d arrivals: %.3f%s median miss, %.3f%s at 90%%  -  %s", m.pointing.arrivals, m.pointing.median,
                 RmDeg().c_str(), m.pointing.p90, RmDeg().c_str(), conf(m.pointing.conf).c_str());
        line(b, toneOf(m.pointing.conf));
    } else {
        line("No GoTo arrival recorded.", T::Dim);
    }
    if (m.pointing.alignPoints >= 0) {
        snprintf(b, sizeof b, "Alignment points recorded: %d.", m.pointing.alignPoints);
        line(b, T::Dim);
    }
    return v;
}

// The state behind the window: REFRESH reads on a worker; the window reads
// View() each tick. `read` opens the database and fills the inputs; `spawn`
// runs a job off the UI thread; `clock` gives "HH:MM".
class RigModelPanel {
public:
    struct Io {
        std::function<bool(rmod::Inputs&, std::string&)> read;
        std::function<bool(std::function<void()>)> spawn;
        std::function<std::string()> clock;
    };
    explicit RigModelPanel(Io io) : m_io(std::move(io)), m_sh(std::make_shared<Shared>()) {}

    // Returns true when the press changed something.
    bool Press(const std::string& id) {
        if (id != "REFRESH") return false;
        {
            std::lock_guard<std::mutex> lk(m_sh->mx);
            if (m_sh->s.step == RigModelState::Step::Reading) return false;
            m_sh->s.step = RigModelState::Step::Reading;
        }
        // The job holds the state and the functions by value, so it stays
        // sound whichever of it and the panel ends first.
        auto job = [sh = m_sh, read = m_io.read, clock = m_io.clock]() {
            rmod::Inputs in;
            std::string why;
            const bool ok = read && read(in, why);
            rmod::Model model;
            if (ok) model = rmod::Fit(in);
            const std::string at = clock ? clock() : "";
            std::lock_guard<std::mutex> lk(sh->mx);
            if (ok) { sh->s.step = RigModelState::Step::Ready; sh->s.model = std::move(model); sh->s.readAt = at; sh->s.error.clear(); }
            else    { sh->s.step = RigModelState::Step::Error; sh->s.error = why.empty() ? "unknown error" : why; }
        };
        if (!m_io.spawn || !m_io.spawn(job)) {
            std::lock_guard<std::mutex> lk(m_sh->mx);
            m_sh->s.step = RigModelState::Step::Error;
            m_sh->s.error = "the app is closing: nothing was read";
        }
        return true;
    }

    RigModelState State() const { std::lock_guard<std::mutex> lk(m_sh->mx); return m_sh->s; }
    LinesView View(raduk::core::TempUnit u) const { return BuildRigModelView(State(), u); }

private:
    struct Shared { std::mutex mx; RigModelState s; };
    Io m_io;
    std::shared_ptr<Shared> m_sh;
};

} // namespace raduk::app
