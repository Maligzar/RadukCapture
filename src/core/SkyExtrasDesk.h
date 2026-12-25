#pragma once
// ============================================================
// SkyExtrasDesk.h -- phase 213.0: the launch schedule and the Roadster
//
// Two small fetchers for the Sky Map's wall view, off the UI thread, both
// through SatDesk::HttpGet and so through the offline rule (Offline=1
// asks nothing; a missing network is noticed once):
//
//   LaunchDesk   The Space Devs' Launch Library 2, the next ten launches,
//                every 30 minutes (2 requests an hour of the 15 it allows
//                without a key); after a failure, again in 10 minutes.
//   RoadsterDesk JPL Horizons' table for the SpaceX Roadster (Horizons
//                id -143205), geocentric, one row an hour for four days,
//                fetched once a day. The car is drawn where that table
//                puts it, with the site's parallax applied here like every
//                other Horizons target (sky/Ephemeris.h).
//
// How good the Roadster's place is. Horizons' solution for it (JPL #11,
// revised 2025-01-03) is a fit to 374 telescope positions taken between
// 2018 Feb 8 and Mar 19 and carried forward since; Horizons gives no
// uncertainty for it and warns that the error may grow faster than its
// formal statistics because of unmodelled heating and outgassing. On the
// map it is a marker for where the car is, not something to point at: on
// 2026-12-20 it is 0.96 au away and about magnitude 27.6, millions of
// times too faint for an 8-inch.
//
// Messages go to the log through TakeMessages(), as NeoDesk's do.
// ============================================================

#include "../net/LaunchFeed.h"
#include "../sky/Ephemeris.h"
#include "DataAge.h"   // phase 223.0
#include "SatDesk.h"   // the shared HTTPS client

#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace raduk::core {

namespace sky_extras_detail {
inline double NowUnix() {
    using namespace std::chrono;
    return duration<double>(system_clock::now().time_since_epoch()).count();
}
inline bool Get(const char* host, const std::string& path, std::string& body) {
    const std::wstring wh(host, host + strlen(host));
    const std::wstring wp(path.begin(), path.end());
    return SatDesk::HttpGet(wh.c_str(), wp.c_str(), body);
}
} // namespace sky_extras_detail

// ── Launches ─────────────────────────────────────────────────

class LaunchDesk {
public:
    static constexpr double kRetrySec = 10.0 * 60.0;

    ~LaunchDesk() { if (m_thread.joinable()) m_thread.join(); }

    // Starts a fetch if the schedule is due one. Cheap to call every tick.
    void Refresh() {
        const double now = sky_extras_detail::NowUnix();
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_okUnix > 0 && now - m_okUnix < raduk::net::kLaunchRefreshSec) return;
            if (m_triedUnix > 0 && now - m_triedUnix < kRetrySec) return;
            m_triedUnix = now;
        }
        if (m_busy.exchange(true)) return;
        if (m_thread.joinable()) m_thread.join();
        m_thread = std::thread([this]() { Fetch(); m_busy.store(false); });
    }

    std::vector<raduk::net::Launch> Launches() const {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_launches;
    }
    bool Have() const { std::lock_guard<std::mutex> lk(m_mutex); return m_okUnix > 0; }
    // Phase 223.0: when the schedule in hand came; asked every 30 minutes,
    // so past two hours it is stale.
    DataAge Age() const {
        std::lock_guard<std::mutex> lk(m_mutex);
        return { "launches", (int64_t)m_okUnix, 2.0 };
    }

    std::vector<std::string> TakeMessages() {
        std::lock_guard<std::mutex> lk(m_mutex);
        std::vector<std::string> m;
        m.swap(m_msgs);
        return m;
    }

private:
    void Say(const std::string& s) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_msgs.push_back("[LAUNCHES] " + s);
    }

    void Fetch() {
        std::string body;
        if (!sky_extras_detail::Get("ll.thespacedevs.com", raduk::net::LaunchPath(), body)) {
            Say(SatDesk::FailWhy("could not reach Launch Library 2") + "; keeping what the map has.");
            return;
        }
        raduk::net::LaunchReply r = raduk::net::ParseLaunches(body);
        if (!r.ok) {
            Say("Launch Library 2's reply was not used: " + r.why);
            return;
        }
        const double now = sky_extras_detail::NowUnix();
        const raduk::net::Launch* next = raduk::net::NextLaunch(r.launches, now);
        std::string line = std::to_string(r.launches.size()) + " launches";
        if (next) line += "; next " + next->name + ", " + raduk::net::CountdownText(next->netUnix, now);
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_launches = std::move(r.launches);
            m_okUnix = now;
        }
        Say(line + ".");
    }

    mutable std::mutex m_mutex;
    std::vector<raduk::net::Launch> m_launches;
    std::vector<std::string> m_msgs;
    double m_okUnix = 0, m_triedUnix = 0;
    std::atomic<bool> m_busy{false};
    std::thread m_thread;
};

// ── The Roadster ─────────────────────────────────────────────

class RoadsterDesk {
public:
    static constexpr const char* kHorizonsId = "-143205";
    static constexpr double kRefreshDays = 1.0;
    static constexpr double kRetrySec = 30.0 * 60.0;

    struct View {
        bool ok = false;
        double raHours = 0, decDeg = 0;          // topocentric, J2000
        double raNext = 0, decNext = 0;          // a day on, for its direction
        double altDeg = 0, azDeg = 0;
        double distAu = 0;
    };

    ~RoadsterDesk() { if (m_thread.joinable()) m_thread.join(); }

    void Refresh() {
        const double jd = raduk::sky::PreciseJdNow();
        const double now = sky_extras_detail::NowUnix();
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_eph && jd - m_fetchedJd < kRefreshDays) return;
            if (m_triedUnix > 0 && now - m_triedUnix < kRetrySec) return;
            m_triedUnix = now;
        }
        if (m_busy.exchange(true)) return;
        if (m_thread.joinable()) m_thread.join();
        m_thread = std::thread([this, jd]() { Fetch(jd); m_busy.store(false); });
    }

    // Phase 223.0: when the table in hand was fetched; daily, so past a
    // day and a half it is stale.
    DataAge Age() const {
        std::lock_guard<std::mutex> lk(m_mutex);
        return { "Roadster table", UnixFromJd(m_fetchedJd), 36.0 };
    }

    View Where(double jd, const raduk::sky::LunarObserver& site) const {
        View v;
        std::shared_ptr<raduk::sky::Ephemeris> e;
        { std::lock_guard<std::mutex> lk(m_mutex); e = m_eph; }
        if (!e) return v;
        const raduk::sky::SatLook l = raduk::sky::EphemLookAt(*e, jd, site);
        const raduk::sky::SatLook n = raduk::sky::EphemLookAt(*e, jd + 1.0, site);
        if (!l.ok) return v;
        v.ok = true;
        v.raHours = l.raHours; v.decDeg = l.decDeg;
        v.raNext = n.ok ? n.raHours : l.raHours; v.decNext = n.ok ? n.decDeg : l.decDeg;
        v.altDeg = l.altDeg; v.azDeg = l.azDeg;
        v.distAu = l.rangeKm / 149597870.7;
        return v;
    }

    std::vector<std::string> TakeMessages() {
        std::lock_guard<std::mutex> lk(m_mutex);
        std::vector<std::string> m;
        m.swap(m_msgs);
        return m;
    }

private:
    void Say(const std::string& s) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_msgs.push_back("[ROADSTER] " + s);
    }

    void Fetch(double jd) {
        using namespace raduk::sky;
        std::string body;
        if (!sky_extras_detail::Get("ssd.jpl.nasa.gov", HorizonsVectorsPath(kHorizonsId, jd - 0.5, jd + 4.0, "1 h"), body)) {
            Say(SatDesk::FailWhy("could not reach JPL Horizons") + "; keeping what the map has.");
            return;
        }
        auto e = std::make_shared<Ephemeris>(ParseHorizonsVectors(body));
        if (!e->ok) {
            Say("Horizons gave no table for the Roadster: " + e->why);
            return;
        }
        const double au = e->pts.empty() ? 0.0 : e->pts.front().r.Len() / 149597870.7;
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_eph = e;
            m_fetchedJd = jd;
        }
        char b[160];
        std::snprintf(b, sizeof(b), "Horizons table: %zu rows, %.3f au from the Earth's centre "
                      "(JPL solution #11, fitted to 2018 positions; a marker, not a target).", e->pts.size(), au);
        Say(b);
    }

    mutable std::mutex m_mutex;
    std::shared_ptr<raduk::sky::Ephemeris> m_eph;
    std::vector<std::string> m_msgs;
    double m_fetchedJd = 0, m_triedUnix = 0;
    std::atomic<bool> m_busy{false};
    std::thread m_thread;
};

} // namespace raduk::core
