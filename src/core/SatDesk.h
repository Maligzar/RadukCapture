#pragma once
// ============================================================
// SatDesk.h — Phase 116: elements on disk, passes, and the thread
// that flies one
//
// SatPass.h and SatTracker.h are pure and tested. This is the plumbing
// around them, and it has one job those cannot have: a 5 Hz loop on
// its own thread. The GoTo panel ticks every couple of seconds, and
// the render loop must never wait on a serial round trip.
//
// Elements come from CelesTrak's "visual" group, about 160 bright
// objects in 26 KB. They ask for no more than one fetch every two
// hours per file, so the file's own age decides. The request carries
// nothing about this site.
//
// THE THREAD'S LAST ACT IS ALWAYS TO STOP THE AXES. However the loop
// ends, the exit path stops both and puts tracking back. NexStar's
// own watchdog still stands behind that if the process dies.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../sky/Omm.h"   // phase 136
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <deque>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "IMount.h"
#include "MountProxy.h"   // debt S3: why a GoTo was refused
#include "Paths.h"
#include "MotionLock.h"
#include "SatImageLock.h"
#include "SatPlan.h"
#include "SatTracker.h"
#include "SatSunGuard.h"  // debt S3
#include "../sky/Ephemeris.h"
#include "../sky/SatPass.h"
#include "CoreLog.h"
#include "NetPolicy.h"   // phase 151.0
#include "DataAge.h"     // phase 223.0
#include "RigConfig.h"

#pragma comment(lib, "winhttp.lib")

namespace raduk::core {

class SatDesk {
public:
    // Phase 128: public, so the NEO list (NeoDesk) uses the same client.
    //
    // Phase 151.0: every internet fetch in the app comes through here, so
    // here is where the offline rule is kept. With rig.ini Offline=1, or
    // within NetPolicy's back-off after a host would not resolve, an
    // internet host is not tried: false at once, LastSkippedOffline()
    // true so the caller can say "offline" rather than "could not reach",
    // and one [NET] line in the log per host per spell. LAN hosts are
    // never gated.
    //
    // Phase 225: maxBytes, 4 MiB unless a caller fetches something bigger
    // on purpose (JUPOS's measurement archive is about 37 MB).
    static bool HttpGet(const wchar_t* host, const wchar_t* path, std::string& out,
                        size_t maxBytes = 4u * 1024u * 1024u) {
        auto& net = NetPolicy::Get();
        net.SetConfigured(RigConfig::Get().offline != 0);
        std::string h;
        for (const wchar_t* p = host; p && *p; ++p) h.push_back((char)*p);
        const bool local = NetPolicy::IsLocalHost(h);
        const int64_t now = (int64_t)GetTickCount64();
        LastSkippedOffline() = false;
        if (!local && !net.AllowInternet(now)) {
            LastSkippedOffline() = true;
            if (net.FirstSkipOf(h))
                raduk::core::CoreLog("[NET] skipped %s: %s\n", h.c_str(), net.Why(now).c_str());
            return false;
        }

        HINTERNET s = WinHttpOpen(L"RadukCapture", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!s) return false;
        WinHttpSetTimeouts(s, 5000, 5000, 10000, 15000);
        HINTERNET c = WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
        HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path, nullptr,
                              WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                              WINHTTP_FLAG_SECURE) : nullptr;
        bool ok = r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                          WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
                    && WinHttpReceiveResponse(r, nullptr);
        if (!ok) {
            // The name would not resolve: with no network that is the
            // first thing to fail, and it fails fast. A refused connect,
            // a timeout or a server's error is that server's trouble and
            // must not mute the others, so it is left alone.
            const DWORD err = GetLastError();
            if (!local && err == ERROR_WINHTTP_NAME_NOT_RESOLVED) {
                net.NoteNetworkDown(now, h);
                raduk::core::CoreLog("[NET] %s could not be found (WinHTTP %lu): %s\n",
                                     h.c_str(), (unsigned long)err, net.Why(now).c_str());
            }
        } else if (!local) {
            net.NoteSuccess();   // any reply, even an error page, means the network is up
        }
        if (ok) {
            DWORD status = 0, sz = sizeof(status);
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE |
                                WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status,
                                &sz, nullptr);
            ok = status == 200;
        }
        const size_t kMax = maxBytes;
        while (ok) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(r, &avail)) { ok = false; break; }
            if (avail == 0) break;
            std::string chunk(avail, '\0');
            DWORD got = 0;
            if (!WinHttpReadData(r, &chunk[0], avail, &got)) { ok = false; break; }
            out.append(chunk, 0, got);
            if (out.size() > kMax) { ok = false; break; }
        }
        if (r) WinHttpCloseHandle(r);
        if (c) WinHttpCloseHandle(c);
        WinHttpCloseHandle(s);
        return ok;
    }

    // Phase 151.0: true when this thread's last HttpGet was not tried
    // because the app is offline. Callers word their message from it.
    static bool& LastSkippedOffline() { thread_local bool v = false; return v; }

    // The reason for a failed fetch, as a fetcher should say it: the
    // offline reason when the fetch was not tried, else `unreached`.
    static std::string FailWhy(const char* unreached) {
        if (!LastSkippedOffline()) return unreached;
        return NetPolicy::Get().Why((int64_t)GetTickCount64());
    }

    static constexpr int kTickMs = 200;
    static constexpr double kMinFetchHours = 2.0;
    static constexpr double kPredictHours = 24.0;

    ~SatDesk() {
        StopTrack("closing");
        if (m_worker.joinable()) m_worker.join();
        if (m_fetchThread.joinable()) m_fetchThread.join();
    }

    // Called with what a person should read. Any thread.
    void SetCaptureHandlers(std::function<void()> begin,
                            std::function<void()> end) {
        m_begin = std::move(begin);
        m_end   = std::move(end);
    }

    // Debt S3: whether the Sun guard is on right now. False during a
    // solar session, or in an emulator run with RADUK_EMU_SUNGUARD=0: the
    // same two things that lift the GoTo guard. Unset means on. Asked from
    // the UI thread at launch and from the flying thread every tick.
    void SetSunGuard(std::function<bool()> on) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_sunGuardOn = std::move(on);
    }

    // Phase 117. The tap belongs to the capture thread's sink, so it
    // outlives this and is only pointed at.
    void SetFrameTap(SatFrameTap* tap) { m_tap = tap; }

    void SetImageCalibration(bool valid, const GuideResponse& r,
                             float altCalDeg, float rateArcsecPerSec) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_calValid = valid;
        m_calResp  = r;
        m_calAlt   = altCalDeg;
        m_calRate  = rateArcsecPerSec;
    }

    // Slide the prediction along its own track. Nearly all of what a
    // stale element set or a wrong PC clock gets wrong is timing, so
    // this one number brings the satellite onto the sensor, which is
    // what the image lock needs before it can do anything.
    void NudgeTime(double seconds) {
        if (!m_trackRunning.load()) return;
        const double t = m_timeOffset.load() + seconds;
        m_timeOffset.store(t);
        char b[64];
        snprintf(b, sizeof(b), "Satellite: time offset %+.1f s", t);
        Say(b);
    }

    // Phase 136: OMM JSON from CelesTrak (Omm.h), which carries six-digit
    // catalog numbers. The old two-line file is still read if it is all
    // there is, so an offline machine keeps what it had.
    static std::string ElementsPath()       { return Paths::Root() + "\\satellites_omm.json"; }
    static std::string LegacyElementsPath() { return Paths::Root() + "\\satellites.tle"; }
    // The file elements are read from now: the OMM file if there is one.
    static std::string CurrentElementsPath() {
        return FileAgeHours(ElementsPath()) < 1.0e8 ? ElementsPath() : LegacyElementsPath();
    }
    // Phase 223.0: when the elements on disk were fetched. CelesTrak's
    // elements are good for a few days; past three they are stale.
    static DataAge ElementsAge() {
        return { "satellite elements", FileFetchedUnix(CurrentElementsPath()), 72.0 };
    }
    static std::vector<raduk::sky::Tle> ReadElements() {
        const std::string p = CurrentElementsPath();
        std::ifstream f(p, std::ios::binary);
        std::stringstream ss; ss << f.rdbuf();
        return p == ElementsPath() ? raduk::sky::ParseOmmJson(ss.str()) : raduk::sky::ParseTleText(ss.str());
    }
    // CelesTrak groups fetched, in one file: what can be seen, the crewed
    // stations, and the last 30 days of launches, where the newest rocket
    // bodies are.
    static constexpr const wchar_t* kGroups[] = { L"visual", L"stations", L"last-30-days" };

    static double FileAgeHours(const std::string& path) {
        WIN32_FILE_ATTRIBUTE_DATA a{};
        if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &a))
            return 1.0e9;
        FILETIME now;
        GetSystemTimeAsFileTime(&now);
        ULARGE_INTEGER n, f;
        n.LowPart = now.dwLowDateTime;   n.HighPart = now.dwHighDateTime;
        f.LowPart = a.ftLastWriteTime.dwLowDateTime;
        f.HighPart = a.ftLastWriteTime.dwHighDateTime;
        return (double)(n.QuadPart - f.QuadPart) / 36000000000.0;
    }

    // ── Elements and passes, off the UI thread ─────────────────
    bool Busy() const { return m_busy.load(); }

    // Fetch if allowed, then predict. Without a network it predicts
    // from whatever is on disk, because a stale list is still a list.
    void Refresh(const raduk::sky::LunarObserver& site,
                 const raduk::sky::SatPassLimits& lim, bool fetch) {
        if (m_busy.exchange(true)) return;
        if (m_worker.joinable()) m_worker.join();
        m_worker = std::thread([this, site, lim, fetch]() {
            if (fetch) Fetch();
            Predict(site, lim);
            m_fresh.store(true);
            m_busy.store(false);
        });
    }

    // True once, each time new rows have arrived.
    bool TakeFresh() { return m_fresh.exchange(false); }

    std::vector<SatPassRow> Rows() const {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_rows;
    }

    // ── Tracking ───────────────────────────────────────────────
    bool Tracking() const { return m_trackRunning.load(); }

    // How the last pass ended, once.
    SatOutcome TakeOutcome() { return m_outcome.exchange(SatOutcome::None); }

    // Phase 121: what the flying thread needs, whatever predicts it.
    struct TrackSource {
        std::string what;                     // for the log
        std::function<raduk::sky::SatLook(double)>  look;
        std::function<raduk::sky::SatRates(double)> rates;
        raduk::sky::SatPassInfo window;
        // Phase 122: no prediction at all; the image is the source.
        bool imageDriven = false;
    };

    // Phase 122: follow whatever is in the frame, from the image alone.
    // For a rocket, or anything whose prediction has failed.
    static constexpr double kMotionMaxSec = 900.0;
    const char* StartMotion(IMount* mount, const raduk::sky::LunarObserver& site,
                            const raduk::sky::SatPassLimits& lim) {
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (!m_calValid) return "this needs tonight's guide calibration";
        }
        if (!m_tap) return "no frames to follow";
        TrackSource s;
        s.what = "Moving target";
        s.imageDriven = true;
        const double now = raduk::sky::PreciseJdNow();
        s.window.trackable = true;
        s.window.trackStartJd = now;
        s.window.trackEndJd = now + kMotionMaxSec / 86400.0;
        return Launch(mount, s, site, lim);
    }

    // nullptr on success, or why not.
    const char* StartTrack(IMount* mount, const SatPassRow& row,
                           const raduk::sky::LunarObserver& site,
                           const raduk::sky::SatPassLimits& lim) {
        auto sat = std::make_shared<raduk::sky::Sgp4>();
        if (!sat->Init(row.tle)) return "those elements will not propagate";
        TrackSource s;
        s.what = "Satellite";
        s.look  = [sat, site](double jd) { return raduk::sky::SatLookAt(*sat, jd, site); };
        s.rates = [sat, site](double jd) { return raduk::sky::SatRatesAt(*sat, jd, site); };
        s.window = row.pass;
        return Launch(mount, s, site, lim);
    }

    // Phase 121: a JPL table instead of elements.
    const char* StartFollow(IMount* mount, std::shared_ptr<raduk::sky::Ephemeris> e,
                            const raduk::sky::SatPassInfo& window,
                            const raduk::sky::LunarObserver& site,
                            const raduk::sky::SatPassLimits& lim) {
        if (!e || !e->ok) return "no table to follow";
        TrackSource s;
        s.what = e->name.empty() ? std::string("Target") : e->name;
        s.look  = [e, site](double jd) { return raduk::sky::EphemLookAt(*e, jd, site); };
        s.rates = [e, site](double jd) { return raduk::sky::EphemRatesAt(*e, jd, site); };
        s.window = window;
        return Launch(mount, s, site, lim);
    }

    // Phase 121: fetch a table from JPL Horizons, off this thread. The
    // request names the target and the time and nothing else: positions
    // come back from the centre of the Earth, and the site is applied
    // here.
    void FetchTarget(const std::string& target) {
        if (m_fetching.exchange(true)) return;
        if (m_fetchThread.joinable()) m_fetchThread.join();
        m_fetchThread = std::thread([this, target]() {
            const double now = raduk::sky::PreciseJdNow();
            std::string body;
            const std::string path = raduk::sky::HorizonsVectorsPath(target, now - 0.005, now + 0.5);
            const std::wstring wpath(path.begin(), path.end());
            auto e = std::make_shared<raduk::sky::Ephemeris>();
            if (!HttpGet(L"ssd.jpl.nasa.gov", wpath.c_str(), body)) {
                e->why = FailWhy("could not reach JPL Horizons");
            } else {
                *e = raduk::sky::ParseHorizonsVectors(body);
            }
            {
                std::lock_guard<std::mutex> lk(m_mutex);
                m_fetched = e;
            }
            m_fetching.store(false);
        });
    }
    bool Fetching() const { return m_fetching.load(); }

    // The last fetched table, once.
    std::shared_ptr<raduk::sky::Ephemeris> TakeFetched() {
        std::lock_guard<std::mutex> lk(m_mutex);
        auto e = m_fetched;
        m_fetched.reset();
        return e;
    }

    const char* Launch(IMount* mount, const TrackSource& src,
                       const raduk::sky::LunarObserver& site,
                       const raduk::sky::SatPassLimits& lim) {
        const auto& window = src.window;
        if (m_trackRunning.load()) return "a pass is already being tracked";
        if (!mount || !mount->IsConnected()) return "no mount";
        if (!mount->SupportsVariableRate())
            return "this mount has no variable-rate command";
        if (mount->GetTrackingMode() != IMount::ALT_AZ)
            return "this needs the mount in alt-az";
        if (!site.set) return "no site set";
        if (!window.trackable) return "no part of that pass is in the band";
        const double left = (window.trackEndJd - raduk::sky::PreciseJdNow())
                          * 86400.0;
        if (left < 10.0) return "that pass is over";
        // Debt S3: nothing it would fly may come near the Sun. Checked
        // before anything moves, over the part of the window still to come.
        if (SunGuardOn()) {
            const SunGuardConfig sg;
            const double nowJd = raduk::sky::PreciseJdNow();
            char b[200];
            if (!src.imageDriven && src.look) {
                const double sep = PassMinSunSepDeg(
                    src.look, (std::max)(nowJd, window.trackStartJd),
                    window.trackEndJd, site);
                if (sep < sg.keepOutDeg) {
                    snprintf(b, sizeof(b), "that pass comes %.0f deg from the Sun - "
                             "nothing is flown within %.0f deg of it", sep, sg.keepOutDeg);
                    m_launchWhy = b;
                    return m_launchWhy.c_str();
                }
            } else if (src.imageDriven) {
                double alt = 0.0, az = 0.0;
                if (!mount->GetAltAz(alt, az))
                    return "the mount did not say where it is pointing";
                const double sep = SunSepIfUp(nowJd, site, alt, az);
                if (sep >= 0.0 && sep < sg.keepOutDeg) {
                    snprintf(b, sizeof(b), "the telescope is %.0f deg from the Sun - "
                             "nothing is flown within %.0f deg of it", sep, sg.keepOutDeg);
                    m_launchWhy = b;
                    return m_launchWhy.c_str();
                }
            }
        }
        if (m_trackThread.joinable()) m_trackThread.join();

        m_stop.store(false);
        m_timeOffset.store(0.0);
        m_outcome.store(SatOutcome::None);
        m_trackRunning.store(true);
        m_trackThread = std::thread([this, mount, src, site, lim]() {
            TrackLoop(mount, src, site, lim);
            m_trackRunning.store(false);
        });
        return nullptr;
    }

    // Blocks until the axes have been stopped: Escape must not return
    // with this thread still able to send a rate.
    void StopTrack(const char* why) {
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_stopWhy = why ? why : "stopped";
        }
        m_stop.store(true);
        if (m_trackThread.joinable()) m_trackThread.join();
    }

    // Anything that happened since the last ask, for the log.
    std::vector<std::string> TakeMessages() {
        std::lock_guard<std::mutex> lk(m_mutex);
        std::vector<std::string> out(m_msgs.begin(), m_msgs.end());
        m_msgs.clear();
        return out;
    }

    std::string Status() const {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_status;
    }

private:
    bool SunGuardOn() const {
        std::function<bool()> f;
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            f = m_sunGuardOn;
        }
        return f ? f() : true;
    }

    void Say(const std::string& s) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_msgs.push_back(s);
        if (m_msgs.size() > 50) m_msgs.pop_front();
    }
    void SetStatus(const std::string& s) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_status = s;
    }

    void Fetch() {
        const std::string path = ElementsPath();
        const double age = FileAgeHours(path);
        if (age < kMinFetchHours) {
            char b[120];
            snprintf(b, sizeof(b), "Elements are %.1f hours old; CelesTrak "
                     "asks for no more than one fetch in %.0f.", age,
                     kMinFetchHours);
            Say(b);
            return;
        }
        std::string body;
        int groups = 0;
        bool skipped = false;
        for (const wchar_t* g : kGroups) {
            std::string part;
            const std::wstring q = std::wstring(L"/NORAD/elements/gp.php?GROUP=") + g + L"&FORMAT=json";
            if (!HttpGet(L"celestrak.org", q.c_str(), part)) {
                if (LastSkippedOffline()) { skipped = true; break; }   // offline: the rest would be skipped too
                continue;
            }
            body += part; body += "\n"; ++groups;
        }
        if (groups == 0) {
            Say(skipped ? "Offline: using the elements on disk (" +
                              NetPolicy::Get().Why((int64_t)GetTickCount64()) + ")."
                        : std::string("Could not reach CelesTrak; using the elements on disk."));
            return;
        }
        int dropped = 0;
        const auto parsed = raduk::sky::ParseOmmJson(body, &dropped);
        // Only ever replace a good file with a good file. An error page
        // or a truncated body must not cost the set already here.
        if (parsed.size() < 20) {
            Say("CelesTrak's reply held no usable elements; keeping the file.");
            return;
        }
        const std::string tmp = path + ".tmp";
        {
            std::ofstream f(tmp, std::ios::binary);
            f << body;
            if (!f) { Say("Could not write the elements file."); return; }
        }
        MoveFileExA(tmp.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        char b[120];
        int sixDigit = 0;
        for (const auto& t : parsed) if (t.catalog > 99999) ++sixDigit;
        snprintf(b, sizeof(b), "Elements updated (OMM, %d of %d groups): %d satellites, %d with six-digit "
                 "catalog numbers TLE could not carry%s.", groups, (int)(sizeof(kGroups) / sizeof(kGroups[0])),
                 (int)parsed.size(), sixDigit, dropped ? ", some damaged and dropped" : "");
        Say(b);
    }


    void Predict(const raduk::sky::LunarObserver& site,
                 const raduk::sky::SatPassLimits& lim) {
        const auto tles = ReadElements();

        std::vector<SatPassRow> rows;
        const double now = raduk::sky::PreciseJdNow();
        for (const auto& t : tles) {
            raduk::sky::Sgp4 s;
            if (!s.Init(t)) continue;
            for (const auto& p : raduk::sky::FindPasses(s, site, now,
                                                        kPredictHours, lim)) {
                if (!p.trackable) continue;
                rows.push_back({t.name, t, p});
            }
        }
        std::sort(rows.begin(), rows.end(),
                  [](const SatPassRow& a, const SatPassRow& b) {
                      return a.pass.riseJd < b.pass.riseJd;
                  });
        std::lock_guard<std::mutex> lk(m_mutex);
        m_rows = std::move(rows);
    }

    void TrackLoop(IMount* mount, const TrackSource& src,
                   const raduk::sky::LunarObserver& site,
                   const raduk::sky::SatPassLimits& lim) {
        using namespace raduk::sky;
        const SatPassInfo& win = src.window;
        auto say = [&](const char* s) { Say(src.what + ": " + s); };

        const IMount::TrackingMode restore = mount->GetTrackingMode();

        // Phase 122: the image as the source. Prime it on a few fixes
        // first, while nothing has moved: if there is nothing in the frame
        // the mount is never told to do anything.
        MotionLock motion;
        if (src.imageDriven) {
            {
                std::lock_guard<std::mutex> lk(m_mutex);
                motion.Configure(m_calResp, m_calAlt, m_calRate);
            }
            if (m_tap) m_tap->Arm(true);
            const auto t0 = std::chrono::steady_clock::now();
            while (!motion.Ready() && !m_stop.load() &&
                   std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(1500)) {
                const double s = (PreciseJdNow() - win.trackStartJd) * 86400.0;
                double alt = 0.0, az = 0.0, age = 0.0;
                float fx = 0, fy = 0; int fw = 0, fh = 0;
                const bool okm = mount->GetAltAz(alt, az);
                const bool fix = okm && m_tap && m_tap->TakeTimed(fx, fy, fw, fh, age);
                if (okm) motion.Update(s, alt, az, fix, s - age, fx, fy, fw, fh);
                std::this_thread::sleep_for(std::chrono::milliseconds(kTickMs / 2));
            }
            if (!motion.Ready()) {
                if (m_tap) m_tap->Arm(false);
                say("nothing bright enough in the frame to follow. Nothing moved.");
                SetStatus("Nothing to follow");
                m_outcome.store(SatOutcome::Lost);
                return;
            }
        }
        const double base = win.trackStartJd;
        auto secNow = [&]() { return (PreciseJdNow() - base) * 86400.0; };

        SatTracker::Config c;
        c.startSec = 0.0;
        c.endSec   = (win.trackEndJd - base) * 86400.0;
        c.minAltDeg = lim.minAltDeg;
        c.maxAltDeg = lim.maxAltDeg;
        c.maxRateDeg = lim.maxRateDeg;
        c.skipSlew = src.imageDriven;
        c.sunKeepOutDeg = SunGuardConfig{}.keepOutDeg;
        SatTracker tr;
        tr.Configure(c);
        tr.Start(secNow());

        SatImageLock lock;
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_calValid) lock.Configure(m_calResp, m_calAlt, m_calRate);
        }
        if (!lock.Calibrated())
            say("no guide calibration, so this flies on prediction "
                "alone. Calibrate on a planet or the Moon first.");
        if (m_tap) m_tap->Arm(lock.Calibrated());
        bool wasLocked = false;

        // Phase 118: the number a night plan is built on.
        double fromAlt = 0.0, fromAz = 0.0, slewBegan = 0.0;
        double aimAlt = win.startAlt, aimAz = win.startAz;   // phase 131
        const bool haveFrom = mount->GetAltAz(fromAlt, fromAz);

        bool capturing = false;
        auto send = [&](int axis, double rate) {
            mount->SlewVariable(axis, rate >= 0.0 ? 0 : 1,
                                std::fabs(rate) * 3600.0);
        };
        const auto period = std::chrono::milliseconds(kTickMs);
        auto next = std::chrono::steady_clock::now();
        double lastSaid = -1e9;

        while (tr.Running()) {
            if (m_stop.load()) {
                std::string why;
                { std::lock_guard<std::mutex> lk(m_mutex); why = m_stopWhy; }
                tr.Abort(why.c_str());
            }

            // Where it is now, and the rate it will have when the command
            // takes effect. Phase 122 found these had been one point 0.1 s
            // ahead: the error was then measured against the future, and
            // the correction held the mount 0.1 s in front of the target,
            // 0.08 degrees on the ISS. Position from now, rate from ahead.
            const auto phase = tr.State();
            double alt = 0.0, az = 0.0;
            bool ok = true, slewing = false;
            if (phase == SatTracker::Phase::Slewing)
                slewing = mount->IsSlewing();
            else if (src.imageDriven ||
                     phase == SatTracker::Phase::Acquiring ||
                     phase == SatTracker::Phase::Tracking)
                ok = mount->GetAltAz(alt, az);

            const double now = secNow();

            SatTracker::Sky sky;
            if (src.imageDriven) {
                double age = 0.0;
                float fx = 0, fy = 0; int fw = 0, fh = 0;
                const bool fix = ok && m_tap && m_tap->TakeTimed(fx, fy, fw, fh, age);
                if (ok) motion.Update(now, alt, az, fix, now - age, fx, fy, fw, fh);
                if (motion.Lost(now)) tr.Abort("lost the target in the image");
                sky = motion.SkyAt(now);
                const SatTracker::Sky ahead = motion.SkyAt(now + 0.1);
                sky.azRate = ahead.azRate; sky.altRate = ahead.altRate;
            } else {
            const double jd = PreciseJdNow() + m_timeOffset.load() / 86400.0;
            const SatRates q  = src.rates(jd);
            const SatRates qa = src.rates(jd + 0.1 / 86400.0);
            sky.ok = q.ok && qa.ok; sky.altDeg = q.altDeg; sky.azDeg = q.azDeg;
            sky.altRate = qa.altRate; sky.azRate = qa.azRate;
            }

            // Phase 117: the image moves the aim, and only the aim. The
            // tracker's stops all judge what is left.
            if (phase == SatTracker::Phase::Tracking && !src.imageDriven) {
                float fx = 0.0f, fy = 0.0f;
                int fw = 0, fh = 0;
                const bool fix = m_tap && m_tap->Take(fx, fy, fw, fh);
                lock.Update(now, fix, fx, fy, fw, fh, (float)alt);
                const bool locked = lock.Locked(now);
                if (locked != wasLocked) {
                    wasLocked = locked;
                    say(locked ? "image lock." : "image lost.");
                }
                sky.azDeg  += lock.BiasAzDeg();
                sky.altDeg += lock.BiasAltDeg();
            }

            // Debt S3: how close this comes to the Sun. The target now and
            // three seconds on (what the next rates head for), and the tube
            // itself once it is being flown or read.
            sky.sunSepDeg = -1.0;
            if (phase != SatTracker::Phase::Slewing && SunGuardOn()) {
                const double jdSun = PreciseJdNow();
                double sAlt = 0.0, sAz = 0.0;
                SunAltAzAt(jdSun, site, sAlt, sAz);
                if (sAlt > SunGuardConfig{}.sunUpAltDeg) {
                    double best = 180.0;
                    auto closer = [&](double a, double z) {
                        const double d = sunguard_detail::SepDeg(a, z, sAlt, sAz);
                        if (d < best) best = d;
                    };
                    if (sky.ok) {
                        closer(sky.altDeg, sky.azDeg);
                        closer(sky.altDeg + sky.altRate * 3.0, sky.azDeg + sky.azRate * 3.0);
                    }
                    const bool tube = ok && (src.imageDriven ||
                                             phase == SatTracker::Phase::Acquiring ||
                                             phase == SatTracker::Phase::Tracking);
                    if (tube) closer(alt, az);
                    sky.sunSepDeg = best;
                }
            }

            const SatTracker::Output o = tr.Tick(now, sky, ok, alt, az, slewing);

            if (o.goTo) {
                // Phase 131: aim at where it will be when the mount lands.
                // A pass already under way, or one whose start is closer
                // than the slew, was met at the window's start, which the
                // satellite had long left: the chase started 20 deg or
                // more behind, and a fast pass could not be caught.
                const double jdNow = PreciseJdNow() + m_timeOffset.load() / 86400.0;
                double aimJd = base;
                if (haveFrom && lim.slewDegPerSec > 0.1) {
                    for (int it = 0; it < 4; ++it) {
                        const SatLook a = src.look(aimJd);
                        if (!a.ok) break;
                        const double deg = (std::max)(std::fabs(WrapDeg180(a.azDeg - fromAz)),
                                                      std::fabs(a.altDeg - fromAlt));
                        const double land = jdNow + (deg / lim.slewDegPerSec
                                                     + lim.slewMarginSec) / 86400.0;
                        aimJd = (std::max)(base, land);
                    }
                    // Too late to meet it at all: aim at the start as
                    // before, and let the tracker say the pass ended.
                    if ((win.trackEndJd - aimJd) * 86400.0 < 10.0) aimJd = base;
                }
                const SatLook l = src.look(aimJd);
                aimAlt = l.altDeg; aimAz = l.azDeg;
                // Debt S3: the answer counts. A refusal (the Sun guard, or a
                // mount that would not take it) ends the run with nothing
                // moved; it was ignored, and the pass then flown by rate.
                auto* proxy = dynamic_cast<MountProxy*>(mount);
                const unsigned refusalsBefore = proxy ? proxy->GoToRefusals() : 0u;
                if (!mount->GoToRADec(l.raHours, l.decDeg)) {
                    std::string why;
                    if (proxy && proxy->GoToRefusals() != refusalsBefore)
                        why = proxy->LastGoToRefusal();
                    else
                        mount->CancelGoTo();   // a mount's own "no": in case it moved anyway
                    tr.GoToRefused(why);
                    SetStatus("The slew was refused. Nothing moved.");
                } else {
                    slewBegan = now;
                    if (aimJd > base + 0.5 / 86400.0) {
                        tr.DelayStart((aimJd - base) * 86400.0);
                        char b[160];
                        snprintf(b, sizeof(b), "slewing ahead, to meet it %.0f s into its window.",
                                 (aimJd - base) * 86400.0);
                        say(b);
                    } else {
                        say("slewing to where the window opens.");
                    }
                    SetStatus("Slewing to the start of the pass");
                }
            }
            if (phase == SatTracker::Phase::Slewing &&
                tr.State() == SatTracker::Phase::Holding && haveFrom) {
                const double deg = (std::max)(
                    std::fabs(WrapDeg180(aimAz - fromAz)),
                    std::fabs(aimAlt - fromAlt));
                const double sec = now - slewBegan;
                char b[120];
                snprintf(b, sizeof(b), "%s: slew of %.0f deg took %.0f s "
                         "(SatSlewDegPerSec %.1f here).", src.what.c_str(), deg, sec,
                         sec > 0.0 ? deg / sec : 0.0);
                Say(b);
            }
            if (o.trackingOff) {
                mount->SetTrackingMode(IMount::OFF);
                mount->DriveAltAzAxes(true);
                say("moving.");
            }
            if (o.rates) {
                send(0, o.azRate);
                send(1, o.altRate);
            }
            if (o.beginCapture) {
                capturing = true;
                if (m_begin) m_begin();
                say("on target, recording.");
            }
            if (o.endCapture) {
                capturing = false;
                if (m_end) m_end();
            }

            if (now - lastSaid >= 1.0) {
                lastSaid = now;
                char b[120];
                if (phase == SatTracker::Phase::Holding)
                    snprintf(b, sizeof(b), "Waiting: moves in %.0f s", -now);
                else if (tr.Running() && phase != SatTracker::Phase::Slewing)
                    snprintf(b, sizeof(b), "%s  error %.2f deg%s%s",
                             phase == SatTracker::Phase::Tracking
                                 ? "Tracking" : "Closing in", tr.ErrorDeg(),
                             wasLocked ? "  image lock" : "",
                             tr.Saturated() ? "  at the mount's limit" : "");
                else b[0] = 0;
                if (b[0]) SetStatus(b);
            }

            next += period;
            std::this_thread::sleep_until(next);
        }

        // However it ended. Twice, because a stop that does not arrive
        // leaves a telescope flying with nobody commanding it.
        for (int i = 0; i < 2; ++i) {
            mount->StopSlew(0);
            mount->StopSlew(1);
        }
        if (capturing && m_end) m_end();
        if (m_tap) m_tap->Arm(false);
        mount->DriveAltAzAxes(false);
        mount->SetTrackingMode(restore);

        m_outcome.store(tr.State() == SatTracker::Phase::Complete ? SatOutcome::Complete
                      : tr.State() == SatTracker::Phase::Aborted  ? SatOutcome::Stopped
                      : tr.TelescopeFault() ? SatOutcome::Fault : SatOutcome::Lost);

        char b[220];
        const char* how = tr.State() == SatTracker::Phase::Complete ? "complete"
                        : tr.State() == SatTracker::Phase::Aborted  ? "stopped"
                        : "FAILED";
        if (tr.WasOnTarget())
            snprintf(b, sizeof(b), "%s %s%s%s. Worst error on target "
                     "%.2f deg.", src.what.c_str(), how, tr.Reason().empty() ? "" : ": ",
                     tr.Reason().c_str(), tr.PeakErrorDeg());
        else
            snprintf(b, sizeof(b), "%s %s%s%s. It never reached the target.",
                     src.what.c_str(), how, tr.Reason().empty() ? "" : ": ",
                     tr.Reason().c_str());
        Say(b);
        SetStatus(b);
    }

    mutable std::mutex m_mutex;
    std::vector<SatPassRow> m_rows;
    std::deque<std::string> m_msgs;
    std::string m_status, m_stopWhy;
    std::thread m_worker, m_trackThread;
    std::atomic<bool> m_busy{false}, m_fresh{false};
    std::atomic<bool> m_stop{false}, m_trackRunning{false};
    std::atomic<double> m_timeOffset{0.0};
    std::thread m_fetchThread;
    std::atomic<bool> m_fetching{false};
    std::shared_ptr<raduk::sky::Ephemeris> m_fetched;
    std::atomic<SatOutcome> m_outcome{SatOutcome::None};
    SatFrameTap*  m_tap = nullptr;
    bool          m_calValid = false;
    GuideResponse m_calResp;
    float         m_calAlt = -1.0f, m_calRate = 7.5f;
    std::function<void()> m_begin, m_end;
    std::function<bool()> m_sunGuardOn;   // debt S3; unset means on
    std::string m_launchWhy;              // debt S3: Launch's own words
};

} // namespace raduk::core
