#pragma once
// ============================================================
//  JupiterTimeline.h -- phase 225: the Red Spot, the moons and the
//  mutual events in one list
//
//  Before this, J logged the Red Spot's transits, then the moons' events,
//  then IMCCE's mutual events, each in its own block, so a Red Spot
//  transit with Io's shadow on the disc beside it, or a mutual event
//  in the middle of a transit, had to be found by reading three lists.
//  Here they are one list in time order, each line saying what it is,
//  and an item that overlaps another says so ("with: Io shadow
//  transit"), so the moments worth a session show themselves.
//
//    Timeline      Red Spot passes (GrsPassLine, with their +-), moon and
//                  shadow events (JPL Horizons, cached by JupiterDesk) and
//                  mutual events (IMCCE, PhemuDesk's picks), [from, to],
//                  those the site sees (`up` at the transit, at either end
//                  of a moon event; a pick is already judged for the site).
//    TimelineLine  one item as the log, the notice and the assistant say it.
//
//  Pure: tests/grs_data.cpp.
// ============================================================

#include "JupiterPlan.h"
#include "MutualEvents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace raduk::sky::jupiter {

struct TimelineItem {
    enum class Src { RedSpot, Moon, Mutual };
    Src src = Src::Moon;
    double jd = 0;        // the order: the transit, the event's start, the mutual event's greatest
    double fromJd = 0, toJd = 0;   // its span, for overlaps: well placed, the event, the recording window
    std::string text;
    std::vector<std::string> with;   // short names of the items overlapping it
};

inline std::string MutualText(const raduk::sky::phemu::Pick& p) {
    const auto& e = p.ev;
    char b[256];
    if (std::isnan(e.dropPct))
        std::snprintf(b, sizeof(b), "Mutual event: %s, greatest %s UTC, %.1f min", e.Describe().c_str(),
                      HhMm(e.greatestJd).c_str(), e.durationMin);
    else
        std::snprintf(b, sizeof(b), "Mutual event: %s, greatest %s UTC, %.1f min, %.0f%% drop", e.Describe().c_str(),
                      HhMm(e.greatestJd).c_str(), e.durationMin, e.dropPct);
    return b;
}

inline std::vector<TimelineItem> Timeline(double fromJd, double toJd, const GrsModel& g,
                                          const std::vector<Event>& moons,
                                          const std::vector<raduk::sky::phemu::Pick>& mutual,
                                          const std::function<bool(double)>& up) {
    std::vector<TimelineItem> items;
    for (double t : GrsTransits(g, fromJd - kGrsWindowMin / 1440.0, toJd)) {
        if (up && !up(t)) continue;
        TimelineItem i;
        i.src = TimelineItem::Src::RedSpot;
        i.jd = t;
        i.fromJd = t - kGrsWindowMin / 1440.0; i.toJd = t + kGrsWindowMin / 1440.0;
        i.text = GrsPassLine(g, t);
        items.push_back(i);
    }
    for (const auto& e : moons) {
        if (e.endJd < fromJd || e.startJd > toJd) continue;
        if (up && !up(e.startJd) && !up(e.endJd)) continue;
        TimelineItem i;
        i.src = TimelineItem::Src::Moon;
        i.jd = e.startJd; i.fromJd = e.startJd; i.toJd = e.endJd;
        i.text = EventLine(e);
        items.push_back(i);
    }
    for (const auto& p : mutual) {
        const double a = raduk::sky::phemu::RecordStartJd(p.ev), b = raduk::sky::phemu::RecordEndJd(p.ev);
        if (b < fromJd || a > toJd) continue;
        TimelineItem i;
        i.src = TimelineItem::Src::Mutual;
        i.jd = p.ev.greatestJd; i.fromJd = a; i.toJd = b;
        i.text = MutualText(p);
        items.push_back(i);
    }
    std::stable_sort(items.begin(), items.end(), [](const TimelineItem& a, const TimelineItem& b) { return a.jd < b.jd; });
    // What overlaps what: the Red Spot's well-placed window against a moon
    // on the disc or a mutual event; a mutual event against a moon's.
    auto shortName = [](const TimelineItem& i) -> std::string {
        if (i.src == TimelineItem::Src::RedSpot) return "Red Spot";
        if (i.src == TimelineItem::Src::Mutual) return "mutual event";
        const size_t to = i.text.find(" to ");   // "Io shadow transit 03:12 to 05:20 UTC"
        std::string s = i.text.substr(0, to == std::string::npos ? i.text.size() : to);
        const size_t sp = s.find_last_of(' ');
        if (sp != std::string::npos && s.find(':', sp) != std::string::npos) s = s.substr(0, sp);
        const size_t uw = s.find(" (under way)");
        if (uw != std::string::npos) s = s.substr(0, uw);
        return s;
    };
    for (size_t a = 0; a < items.size(); ++a)
        for (size_t b = 0; b < items.size(); ++b) {
            if (a == b || items[a].src == items[b].src) continue;
            if (items[a].fromJd <= items[b].toJd && items[b].fromJd <= items[a].toJd)
                items[a].with.push_back(shortName(items[b]));
        }
    return items;
}

inline std::string TimelineLine(const TimelineItem& i) {
    std::string s = i.text;
    if (!i.with.empty()) {
        s += "  [with: ";
        for (size_t k = 0; k < i.with.size(); ++k) s += (k ? "; " : "") + i.with[k];
        s += "]";
    }
    return s;
}

}  // namespace raduk::sky::jupiter
