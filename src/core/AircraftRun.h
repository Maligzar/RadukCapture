#pragma once
// ============================================================
// AircraftRun.h -- phase 204.3: the aircraft a recording caught
//
// While a run records, main.cpp looks once a second at each aircraft's
// path over the next moment (net/FlightWatch.h) and passes on any that
// comes within kAircraftRunNearDeg of where the scope points: how close,
// when, and whether it was inside the camera's field. This keeps, for
// each aircraft, its closest approach during the run and the stretch it
// spent inside the field, and turns the lot into:
//
//   * the observation record's `aircraft` line, one entry an aircraft,
//     closest first ("AAL1234 B738 0.05 deg at 04:12:33Z, about frame
//     1234, in the field 1.8 s (about frames 1200 to 1290), 31,000 ft,
//     12 km");
//   * a run_tag `aircraft` row in telemetry.db with the same words; and,
//     when one crossed the field, a run_tag `golden_candidate` row, the
//     owner's criterion for the golden archive (phase 203.3: "a transition
//     caught such as a satellight, airplane, NEO"), so the SER waits for
//     his word before it can be listed as safe to delete.
//
// Frame numbers are estimated from the frame count and the run's own rate
// at the moment of each look, so they are "about" a frame: good to a few
// frames at a steady rate, which is enough to find the streak in a clip
// (inferred; not yet checked against a real crossing).
//
// Pure: no Windows. tests/aircraft_run.cpp gates it.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include "Telemetry.h"
#include "../sky/AircraftSky.h"

namespace raduk::core {

// An aircraft this close to where the scope points, at any moment of a
// run, is written down (the plan's "a set angle of the field").
inline constexpr double kAircraftRunNearDeg = 2.0;

// One look at one aircraft, from main.cpp, about once a second.
struct AircraftSighting {
    std::string hex, label, type;
    double heightFt = NAN, rangeKm = 0.0;
    double sepDeg = 180.0;      // the closest it comes to the field's centre in this look's moment
    double atUnix = 0.0;        // when that is
    double nowUnix = 0.0;       // when the look was taken
    bool   inField = false;     // inside the frame at that closest
};

class AircraftRunTally {
public:
    struct Entry {
        std::string hex, label, type;
        double heightFt = NAN, rangeKm = 0.0;
        double minSepDeg = 180.0, atUnix = 0.0;
        long long atFrame = -1;
        bool crossed = false;
        double inFirstUnix = 0.0, inLastUnix = 0.0;
        long long inFirstFrame = -1, inLastFrame = -1;
    };

    void Begin() { m_by.clear(); }

    // UNVERIFIED(item 190): a recorded crossing found in the SER at about the frame written down
    // framesNow and fps: the run's frame count when the look was taken and
    // its rate so far (0 when not known), to place the moment in frames.
    void Note(const AircraftSighting& s, long long framesNow, double fps) {
        if (s.hex.empty() || !std::isfinite(s.sepDeg) || s.sepDeg > kAircraftRunNearDeg) return;
        auto frameAt = [&](double t) -> long long {
            if (framesNow < 0 || !(fps > 0.0)) return -1;
            const double f = (double)framesNow + (t - s.nowUnix) * fps;
            return f < 0.0 ? 0 : (long long)std::llround(f);
        };
        Entry& e = m_by[s.hex];
        if (e.hex.empty()) e.hex = s.hex;
        if (!s.label.empty()) e.label = s.label;
        if (!s.type.empty()) e.type = s.type;
        if (s.sepDeg < e.minSepDeg) {
            e.minSepDeg = s.sepDeg;
            e.atUnix = s.atUnix;
            e.atFrame = frameAt(s.atUnix);
            e.heightFt = s.heightFt;
            e.rangeKm = s.rangeKm;
        }
        if (s.inField) {
            if (!e.crossed || s.atUnix < e.inFirstUnix) { e.inFirstUnix = s.atUnix; e.inFirstFrame = frameAt(s.atUnix); }
            if (!e.crossed || s.atUnix > e.inLastUnix)  { e.inLastUnix = s.atUnix;  e.inLastFrame = frameAt(s.atUnix); }
            e.crossed = true;
        }
    }

    // Closest first.
    std::vector<Entry> Entries() const {
        std::vector<Entry> v;
        for (const auto& kv : m_by) v.push_back(kv.second);
        std::stable_sort(v.begin(), v.end(), [](const Entry& a, const Entry& b) { return a.minSepDeg < b.minSepDeg; });
        return v;
    }
    bool Any() const { return !m_by.empty(); }
    bool Crossed() const {
        for (const auto& kv : m_by) if (kv.second.crossed) return true;
        return false;
    }

    static std::string Utc(double unix) {
        const time_t t = (time_t)std::floor(unix);
        struct tm g {};
#ifdef _WIN32
        gmtime_s(&g, &t);
#else
        gmtime_r(&t, &g);
#endif
        char b[16];
        std::snprintf(b, sizeof(b), "%02d:%02d:%02dZ", g.tm_hour, g.tm_min, g.tm_sec);
        return b;
    }

    static std::string EntryText(const Entry& e) {
        std::string s = e.label.empty() ? e.hex : e.label;
        if (!e.type.empty()) s += " " + e.type;
        char b[160];
        std::snprintf(b, sizeof(b), " %.2f deg at %s", e.minSepDeg, Utc(e.atUnix).c_str());
        s += b;
        if (e.atFrame >= 0) { std::snprintf(b, sizeof(b), ", about frame %lld", e.atFrame); s += b; }
        if (e.crossed) {
            std::snprintf(b, sizeof(b), ", in the field %.1f s", (std::max)(0.0, e.inLastUnix - e.inFirstUnix));
            s += b;
            if (e.inFirstFrame >= 0 && e.inLastFrame >= 0) {
                std::snprintf(b, sizeof(b), " (about frames %lld to %lld)", e.inFirstFrame, e.inLastFrame);
                s += b;
            }
        }
        const std::string ft = raduk::sky::FeetText(e.heightFt);
        if (!ft.empty()) s += ", " + ft;
        std::snprintf(b, sizeof(b), ", %.0f km", e.rangeKm);
        s += b;
        return s;
    }

    // The observation record's `aircraft` line; empty when none came near.
    std::string Text() const {
        std::string s;
        for (const auto& e : Entries()) s += (s.empty() ? "" : "; ") + EntryText(e);
        return s;
    }

private:
    std::map<std::string, Entry> m_by;
};

// The run_tag rows for a run: `aircraft` whenever one came near (its note
// the record's words, cut to fit), and `golden_candidate` when one crossed
// the field. Empty when none came near.
inline std::vector<telemetry::Record> AircraftRunTags(const std::string& runFile, const AircraftRunTally& t,
                                                      long long tUtcMs) {
    std::vector<telemetry::Record> out;
    if (runFile.empty() || !t.Any()) return out;
    using telemetry::Value;
    auto row = [&](const char* tag, const std::string& note) {
        telemetry::Record r;
        r.table = "run_tag";
        r.conflict = telemetry::OnConflict::Replace;
        r.Set("run_file", Value::T(runFile)).Set("tag", Value::T(tag)).Set("set_by", Value::T("app"))
         .Set("t_utc_ms", Value::I(tUtcMs)).Set("note", Value::T(note.substr(0, 900))).Set("source", Value::T("app"));
        out.push_back(std::move(r));
    };
    const std::string text = t.Text();
    row("aircraft", text);
    if (t.Crossed()) {
        for (const auto& e : t.Entries())
            if (e.crossed) { row("golden_candidate", "aircraft crossed the field: " + AircraftRunTally::EntryText(e)); break; }
    }
    return out;
}

} // namespace raduk::core
