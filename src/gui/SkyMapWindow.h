#pragma once
// ============================================================
// SkyMapWindow.h — Phase 6.1: Interactive Sky Map
//
// Alt-azimuth polar projection centered on zenith.
// Observer: site coordinates come from rig.ini (RigConfig)
//
// Renders:
//  - Horizon circle with N/S/E/W compass labels
//  - Altitude rings at 30°, 60° (zenith = centre)
//  - Planets (coloured, larger dots, labelled)
//  - Messier objects (cyan dots, mag-scaled)
//  - Current telescope position crosshair (from mount RA/Dec)
//  - Click-to-GoTo: click any object → fires GoTo callback
//
// Coordinate math:
//  - LST computed from UTC + observer longitude (no GPS needed)
//  - Alt/Az from RA/Dec + LST + observer latitude
//  - Polar projection: r = (90 - alt) / 90 * R (zenith=0, horizon=R)
//  - Az=0 → North (top), East right (sky/SkyChart.h)
//
// Rendering: D2D on a child HWND, redraws every 30 seconds
// (planet positions change slowly; mount crosshair updates each Tick)
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "BundledFonts.h"
#include "WindowChrome.h"
#include "Theme.h"
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <string>
#include <vector>
#include <algorithm>
#include <functional>
#include <cmath>
#include <cstdio>
#include <chrono>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")

#include "../sky/SkyObject.h"
#include "../sky/SkyChart.h"   // the all-sky projection, East right
#include "../sky/SkyScene.h"   // phase 213.0: the wall view's look
#include "../sky/AircraftSky.h"
#include "../sky/PlanetGlobe.h"   // phase 213.0: the planets as lit globes
#include <map>
#include "SkySceneD2D.h"
#include "../core/IMount.h"
#include "../core/RigConfig.h"
#include "Tooltips.h"   // phase 181.3

namespace raduk::gui {

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ── Observer site — from RigConfig (Phase 55) ──────────────────
// (RigConfig::Get() is a function-local static, so this is safe at
// any static-initialization order.)
static const double OBS_LAT = raduk::core::RigConfig::Get().siteLatDeg;  // degrees N
static const double OBS_LON = raduk::core::RigConfig::Get().siteLonDeg;  // degrees E (negative = W)

class SkyMapWindow {
public:
    SkyMapWindow()  = default;
    ~SkyMapWindow() { Destroy(); }

    SkyMapWindow(const SkyMapWindow&) = delete;
    SkyMapWindow& operator=(const SkyMapWindow&) = delete;

    // Called when user clicks an object — wired to GoToPanel.DoGoTo
    void SetGoToCallback(std::function<void(double raH, double decDeg,
                                            const std::string& name)> cb)
        { m_onGoTo = cb; }

    // ── Phase 128: near-Earth objects ──────────────────────────
    // Where each is now and an hour on (RA/Dec, so the map places both
    // at the current sidereal time and the tick shows motion against
    // the stars), how bright, and what Horizons is asked for to follow
    // it. Set every few seconds by main from NeoDesk.
    struct NeoMark {
        std::string name, target;
        double ra = 0, dec = 0, raNext = 0, decNext = 0;
        float  mag = 99, rateDegPerHour = 0;
        double distAu = 0;
    };
    void SetNeos(std::vector<NeoMark> neos) {
        m_neos = std::move(neos);
        if (m_hwnd) { BuildObjectList(); Redraw(); }
    }
    int NeoCount() const { return (int)m_neos.size(); }
    // How many came back and the limit that hid the rest, for the count
    // line: without it a map with one NEO looks broken, not filtered.
    void SetNeoSummary(int fetched, float magLimit) {
        m_neoFetched = fetched; m_neoMagLimit = magLimit;
    }
    // Phase 223.0: how old each fetched layer is (core/DataAge.h's words),
    // drawn above the counts; amber when any is stale or missing.
    void SetDataAges(std::string text, bool stale) {
        m_dataAges = std::move(text); m_dataAgesStale = stale;
    }
    const std::string& DataAges() const { return m_dataAges; }

    // ── Phase 130: satellites and rocket bodies ────────────────
    // The bright ones in satellites.tle (CelesTrak's visual group), where
    // each is now and 30 s on. Topocentric RA/Dec, so the map places them
    // like everything else. Lit ones are what an eye or camera sees; the
    // rest are in Earth's shadow and drawn dim. Set every second by main.
    struct SatMark {
        std::string name;
        double ra = 0, dec = 0, raNext = 0, decNext = 0;
        float  rangeKm = 0;
        bool   sunlit = false, rocket = false;
    };
    void SetSats(std::vector<SatMark> sats) {
        m_sats = std::move(sats);
        if (m_hwnd) { BuildObjectList(); Redraw(); }
    }
    int SatCount() const { return (int)m_sats.size(); }
    // Phase 131: FOLLOW on a satellite hands its name to the pass list,
    // which flies its next pass that reaches the band.
    void SetSatFollowCallback(std::function<void(const std::string& name)> cb)
        { m_onSatFollow = std::move(cb); }

    // ── Phase 213.0: what else flies over the wall map ─────────
    // Aircraft from phase 204's feed, each as seen from the site now and
    // 15 s on (for the way it points). Set about once a second by main;
    // each call also extends that aircraft's contrail.
    struct PlaneMark {
        std::string hex, label, type;
        double altDeg = 0, azDeg = 0, altNext = 0, azNext = 0;
        double altFt = NAN, rangeKm = 0;
        // Phase 204.1: where it will be over the next 30 s, one point a
        // second (net/FlightWatch.h), for the pass near the scope.
        std::vector<raduk::sky::AirTrackPt> path;
    };
    void SetAircraft(std::vector<PlaneMark> planes, bool feedOn, std::string credit) {
        const double t = (double)GetTickCount64() / 1000.0;
        for (const auto& p : planes) m_trails.Add(p.hex, t, p.altDeg, p.azDeg);
        m_trails.Prune(t);
        m_planes = std::move(planes);
        m_flightsOn = feedOn;
        m_flightCredit = std::move(credit);
    }
    // The Roadster, where JPL's Horizons puts it (core/SkyExtrasDesk.h).
    struct RoadsterMark {
        bool has = false;
        double ra = 0, dec = 0, raNext = 0, decNext = 0, distAu = 0;
    };
    void SetRoadster(const RoadsterMark& r) { m_roadster = r; }
    // A launch near enough to see, by the pad's bearing, and the wall
    // map's card for the next launch anywhere.
    struct LaunchMarkIn { std::string where, countdown, name; double azDeg = 0; bool liftoff = false; };
    void SetLaunches(std::vector<LaunchMarkIn> nearby, const raduk::sky::scene::LaunchCard& card) {
        m_launchMarks = std::move(nearby);
        m_launchCard = card;
    }
    // The wall map (phase 90's "one on the wall") draws the legend and the
    // launch card; the map to drive from keeps to the sky.
    void SetShowcase(bool on) { m_showcase = on; }
    // While recording the map redraws every 2 s, not every 1.
    void SetRecording(bool on) { m_recording = on; }
    // What the draws have cost since the last call, for main's [SKYMAP] line.
    bool TakeDrawStats(double& avgMs, double& maxMs, int& frames) {
        if (m_drawN == 0) return false;
        avgMs = m_drawSumMs / m_drawN; maxMs = m_drawMaxMs; frames = m_drawN;
        m_drawSumMs = m_drawMaxMs = 0; m_drawN = 0;
        return true;
    }
    int PlaneCount() const { return (int)m_planes.size(); }
    // Clicking an NEO follows it through Horizons rather than slewing to
    // where it was: they move too fast for a fixed GoTo.
    void SetFollowCallback(std::function<void(const std::string& target,
                                              const std::string& name)> cb)
        { m_onFollow = std::move(cb); }

    // Phase 50a: right-click on object → show knowledge panel
    // args: name, altDeg, azDeg, mag
    void SetInfoCallback(std::function<void(const std::string&,
                                            float, float, float)> cb)
        { m_onInfo = cb; }

    // Phase 176.4: the alt-az pointing model on the map. The corrector
    // turns the hand control's RA/Dec into where the tube really points,
    // so the crosshair is the corrected position; the points are drawn
    // where they were taken, with each one's residual after the fit.
    //
    // Phase 176.6: the points are a layer, hidden unless asked for (Ctrl+M),
    // because a model that persists across nights fills the map. A new point
    // shows the layer for a minute, the newest one ringed, so the operator
    // sees what was just learned. A muted cross, not a diamond: diamonds are
    // NEOs. Only outliers (residual over twice the rms) are labelled; the
    // rest give theirs on hover. The summary is on the status lines.
    struct ModelPointView { double alt, az, residArcmin; double t; std::string src; };
    void SetMountCorrector(std::function<void(double&, double&)> f) { m_mountCorrect = std::move(f); }
    void SetModelPoints(std::vector<ModelPointView> pts, std::string summary, bool pulse = false) {
        m_modelPts = std::move(pts); m_modelSummary = std::move(summary);
        if (pulse && !m_modelPts.empty()) {
            m_modelPulseUntil = GetTickCount64() + kModelPulseMs;
            if (m_hwnd) SetTimer(m_hwnd, kModelPulseTimer, kModelPulseMs + 250, nullptr);
        }
        Redraw();
    }
    void SetModelLayerShown(bool on) { m_modelShown = on; m_modelPulseUntil = 0; Redraw(); }
    bool ModelLayerShown() const { return m_modelShown; }

    // Feed current mount RA/Dec each Tick() for crosshair display
    void SetMountPosition(double raH, double decDeg, bool valid) {
        m_mountRA    = raH;
        m_mountDec   = decDeg;
        m_mountValid = valid;
        // Phase 121: while a pass flies, a zoomed map keeps the scope in
        // view. Without it a pass carries the scope off the window and
        // the map shows sky the telescope has left.
        if (m_followMount && valid && m_zoom > 1.01f) {
            double alt = 0.0, az = 0.0;
            RADecToAltAz(raH, decDeg, LST(), OBS_LAT, alt, az);
            if (alt > 0.0) {
                m_centerAlt = (float)alt;
                m_centerAz  = (float)az;
            }
        }
    }

    // Set each tick from whether a pass or a followed target is flying.
    void SetFollowMount(bool on) { m_followMount = on; }

    void SetMount(raduk::core::IMount* mount) { m_mount = mount; }

    bool Create(HWND parent, int x, int y, int w, int h) {
        m_w = w; m_h = h;

        // Registered once for the process, not once per window. There
        // are two of these now (phase 90): the big one that stays on a
        // screen other people can see, and a second on the control
        // screen to drive from. A second RegisterClassExW on an
        // existing class fails harmlessly, but the background brush it
        // was handed would be leaked every time.
        static bool s_registered = false;
        if (!s_registered) {
            WNDCLASSEXW wc = {};
            wc.cbSize        = sizeof(wc);
            wc.lpfnWndProc   = WndProc;
            wc.hInstance     = GetModuleHandle(nullptr);
            wc.hCursor       = LoadCursor(nullptr, IDC_CROSS);
            wc.hbrBackground = CreateSolidBrush(Theme::NV(Theme::Rgb::BG_VOID));
            wc.lpszClassName = L"RadukSkyMap";
            RegisterClassExW(&wc);
            s_registered = true;
        }

        // No WS_EX_TOOLWINDOW, and WS_MAXIMIZEBOX added.
        //
        // This window could be dragged to any of the rig's displays but
        // not made to fill one, and the reason was in these two flags:
        // WS_EX_TOOLWINDOW suppresses the minimise and maximise buttons
        // outright, and WS_MAXIMIZEBOX was absent, so the system menu's
        // Maximize was greyed and double-clicking the caption did
        // nothing. There was no "make it fill this screen" anywhere,
        // because Windows had been told not to offer one.
        //
        // With the box present, maximise fills whatever display the
        // window is currently on -- the OS already does the monitor
        // arithmetic, and WM_SIZE resizes the D2D target. Dropping the
        // tool-window bit also puts the map in the taskbar and Alt-Tab,
        // which is wanted once it lives on a screen of its own.
        m_hwnd = CreateWindowExW(
            0,
            L"RadukSkyMap", L"Sky Map",
            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX | WS_MAXIMIZEBOX,
            x, y, w, h,
            parent, nullptr, GetModuleHandle(nullptr), this);
        if (!m_hwnd) return false;
        {
            chrome::Flags cf;
            cf.minimize = false;
            m_chrome.Attach(m_hwnd, cf);
        }

        if (!InitD2D()) { DestroyWindow(m_hwnd); m_hwnd = nullptr; return false; }

        m_catalog.UpdatePlanets();
        BuildObjectList();

        // Redraw timer — every 30 seconds keeps planet positions fresh
        SetTimer(m_hwnd, 1, 30000, nullptr);

        ShowWindow(m_hwnd, SW_SHOW);
        InvalidateRect(m_hwnd, nullptr, FALSE);
        // One decimal place, deliberately. LogInit calls AllocConsole and
        // points stdout at it, so this line is on screen -- and at 4dp it
        // put the observing site on that console to about 11 metres.
        // One decimal is ~11 km: a town, not a house.
        printf("[SkyMap] Created %dx%d  lat=%.1f lon=%.1f\n", w, h, OBS_LAT, OBS_LON);
        // Phase 181.3: what is under the mouse, from the same hit test a
        // click uses; tips from the Help's "Every control, in one line".
        m_tips.Create(m_hwnd);
        m_tips.AddHover([this](POINT p) { return TipKeyAt((float)p.x, (float)p.y - (float)m_chrome.CaptionHeight()); });
        return true;
    }

    void Destroy() {
        ReleaseD2D();
        if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
    }

    bool IsVisible() const { return m_hwnd && IsWindowVisible(m_hwnd); }

    bool IsFullscreen() const { return m_fullscreen; }

    // The rectangle to come back to from full screen, for the saved
    // layout: a full-screen window's own rect is just its monitor.
    RECT WindowedRect() const { return m_fullscreen ? m_windowedRect : CurrentRect(); }
    RECT CurrentRect() const { RECT r = {}; if (m_hwnd) GetWindowRect(m_hwnd, &r); return r; }

    // Fill the display this window is CURRENTLY on, not the primary and
    // not "the second one". The rig has five attached, the map is a
    // window you drag to whichever one you want it on, and the only
    // sensible meaning of full screen is the screen it is already on --
    // which is what MonitorFromWindow answers.
    void ToggleFullscreen() {
        if (!m_hwnd) return;

        if (!m_fullscreen) {
            m_savedPlacement.length = sizeof(WINDOWPLACEMENT);
            GetWindowPlacement(m_hwnd, &m_savedPlacement);
            GetWindowRect(m_hwnd, &m_windowedRect);   // what a saved layout restores

            MONITORINFO mi = { sizeof(mi) };
            if (!GetMonitorInfo(MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST), &mi))
                return;

            // Drop the frame: a caption and a sizing border on a window
            // meant to fill a screen just eat rows and put a title bar
            // across the top of the sky.
            SetWindowLongW(m_hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
            SetWindowPos(m_hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right  - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            m_fullscreen = true;
        } else {
            SetWindowLongW(m_hwnd, GWL_STYLE,
                           WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX |
                           WS_MAXIMIZEBOX | WS_VISIBLE);
            SetWindowPlacement(m_hwnd, &m_savedPlacement);
            SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            m_fullscreen = false;
        }
        SetFocus(m_hwnd);   // keep F11/Esc coming here, not to the main window
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
    void Show()  { if (m_hwnd) { ShowWindow(m_hwnd, SW_SHOW); Redraw(); } }
    void Hide()  { if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE); }
    void Toggle(){ IsVisible() ? Hide() : Show(); }
    HWND Handle() const { return m_hwnd; }

    // Call from main readout loop (~500ms) — updates mount crosshair
    void Tick() {
        if (!IsVisible()) return;

        // Rate-limit redraws — sky objects move slowly, mount updates at 2s.
        // Redraw at most once per second to avoid tanking the render loop FPS.
        auto now = std::chrono::steady_clock::now();
        auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - m_lastTickRedraw).count();
        // Phase 213.0: 1 s, 2 s while recording, doubled after a slow draw.
        if (elapsedMs < raduk::sky::scene::RedrawIntervalMs(m_recording, m_lastDrawMs)) return;
        m_lastTickRedraw = now;

        // Update mount position from cache
        if (m_mount && m_mount->IsConnected()) {
            double ra, dec;
            if (m_mount->GetRADec(ra, dec)) {
                if (m_mountCorrect) m_mountCorrect(ra, dec);   // 176.4
                SetMountPosition(ra, dec, true);
            }
            else
                m_mountValid = false;
        }
        Redraw();
    }

    void Redraw() {
        if (m_hwnd) InvalidateRect(m_hwnd, nullptr, FALSE);
    }

private:
    // ── Coordinate helpers ─────────────────────────────────────

    // Local Sidereal Time from UTC + observer longitude
    static double LST() {
        using namespace raduk::sky;
        double jd   = CurrentJD();
        double T    = JD_to_T(jd);
        double gmst = NormDeg(280.46061837 + 360.98564736629 * (jd - 2451545.0)
                            + 0.000387933 * T * T);
        return NormDeg(gmst + OBS_LON) / 15.0; // hours
    }

    // Alt/Az from RA/Dec + LST + observer lat
    static void RADecToAltAz(double raH, double decDeg, double lstH, double latDeg,
                              double& altDeg, double& azDeg) {
        double ha  = (lstH - raH) * 15.0; // hour angle degrees
        double haR = ha  * M_PI / 180.0;
        double dR  = decDeg * M_PI / 180.0;
        double lR  = latDeg * M_PI / 180.0;

        double sinAlt = sin(lR)*sin(dR) + cos(lR)*cos(dR)*cos(haR);
        altDeg = asin(sinAlt) * 180.0 / M_PI;

        double cosAz = (sin(dR) - sin(lR)*sinAlt) / (cos(lR)*cos(altDeg * M_PI/180.0));
        cosAz = cosAz < -1.0 ? -1.0 : cosAz > 1.0 ? 1.0 : cosAz;
        azDeg = acos(cosAz) * 180.0 / M_PI;
        if (sin(haR) > 0) azDeg = 360.0 - azDeg;
    }

    // Phase 213.0: the dome's centre and radius, in the space above the
    // status lines (sky/SkyScene.h DomeGeometry). Every projection, hit
    // test and zoom uses this one answer.
    void MapGeom(float& cx, float& cy, float& R) const {
        raduk::sky::scene::DomeGeometry((float)m_w, (float)m_h, (std::max)(12.0f, m_fontPx), cx, cy, R);
    }

    // Polar projection with zoom/pan support
    // At zoom=1: full sky, zenith at centre
    // At zoom>1: zoomed into m_centerAlt/Az, FOV = 90/zoom degrees
    void AltAzToXY(double altDeg, double azDeg, float& px, float& py) const {
        float cx, cy, R;
        MapGeom(cx, cy, R);   // 213.0: centred above the status lines

        // Phase 63: all-sky view is a real zenith-centred polar
        // (azimuthal-equidistant) projection.
        //
        // It used to run the rectangular branch below at every zoom,
        // mapping azimuth linearly to x. That is only valid across a
        // narrow field. At zoom 1 the field is the whole sky, so an
        // object due south (az 180) landed at cx + 1.06*R -- off the
        // edge entirely.
        //
        // Convention (2026-12-19, sky/SkyChart.h): zenith at centre,
        // horizon at the rim, North up and East RIGHT, the sky as the
        // ground lies seen from above. Phase 63 drew East left, as a
        // chart read looking up; the owner, facing north with the scope
        // pointing east, saw it on the wrong side.
        if (m_zoom <= 1.01f) {
            raduk::sky::AllSkyToXY(altDeg, azDeg, cx, cy, R, px, py);
            return;
        }

        // Zoomed in: a narrow field, where treating azimuth as a linear
        // axis about the view centre is a fair approximation.
        float dAlt = (float)(altDeg  - m_centerAlt);
        float dAz  = (float)(azDeg   - m_centerAz);
        // Wrap Az difference to [-180, 180]
        while (dAz >  180.0f) dAz -= 360.0f;
        while (dAz < -180.0f) dAz += 360.0f;
        // Correct Az for cos(alt) foreshortening
        float cosAlt = cosf((float)(altDeg * M_PI / 180.0f));
        float scaledDAz = dAz * cosAlt;

        float fov = FOVDeg();
        float scale = R / fov; // pixels per degree

        // Screen x: East = right, West = left
        // Screen y: Up = higher altitude
        px = cx + scaledDAz * scale;
        py = cy - dAlt * scale;
    }

    bool InCircle(float px, float py) const {
        // In zoomed mode, just check within the window with margin
        float margin = 20.0f;
        return px >= margin && px <= m_w - margin
            && py >= margin && py <= m_h - margin;
    }

    // Screen pixel → approximate Alt/Az (for mouse hit test and drag)
    void XYToAltAz(float px, float py, float& altDeg, float& azDeg) const {
        float cx, cy, R;
        MapGeom(cx, cy, R);   // 213.0: centred above the status lines
        float fov = FOVDeg();
        float scale = R / fov;

        if (m_zoom <= 1.01f) {
            // Inverse of the polar branch above.
            raduk::sky::AllSkyFromXY(px, py, cx, cy, R, altDeg, azDeg);
            return;
        }

        float dAlt =  -(py - cy) / scale;
        float altRad = (m_centerAlt + dAlt) * (float)M_PI / 180.0f;
        float cosAlt = cosf(altRad < 0.0f ? 0.0f : altRad);
        float dAz = cosAlt > 0.01f ? (px - cx) / (scale * cosAlt) : 0.0f;

        altDeg = m_centerAlt + dAlt;
        azDeg  = m_centerAz  + dAz;
        // Normalise
        while (azDeg >= 360.0f) azDeg -= 360.0f;
        while (azDeg <    0.0f) azDeg += 360.0f;
    }

    // ── Object list ────────────────────────────────────────────
    struct MapObject {
        std::string  name;
        std::string  type;   // "Planet", "GC", "Gal", "EN", "OC", "PN" etc
        float        mag;
        double       ra, dec;
        float        altDeg, azDeg;
        float        px, py;   // screen coords
        bool         visible;  // above horizon
        // Phase 128, NEOs only (type "NEO").
        std::string  target;
        float        pxNext = 0, pyNext = 0;
        float        rate = 0;
        double       distAu = 0;
        // Phase 130, satellites only (type "SAT").
        bool         lit = false, rocket = false;
        float        rangeKm = 0;
    };

    void BuildObjectList() {
        m_objects.clear();
        double lst = LST();
        float  magLim = MagLimit();

        for (const auto& obj : m_catalog.Objects()) {
            // Planets always shown; others gated by zoom-dependent mag limit
            if (obj.type != "Planet" && obj.type != "Sun" && obj.type != "Moon"
                && obj.magnitude > magLim) continue;

            MapObject mo;
            mo.name = obj.name;
            mo.type = obj.type;
            mo.mag  = obj.magnitude;
            mo.ra   = obj.ra;
            mo.dec  = obj.dec;

            double alt, az;
            RADecToAltAz(obj.ra, obj.dec, lst, OBS_LAT, alt, az);
            mo.altDeg  = (float)alt;
            mo.azDeg   = (float)az;
            mo.visible = alt > -1.0; // 1° below horizon still show faded

            AltAzToXY(alt, az, mo.px, mo.py);
            m_objects.push_back(mo);
        }

        // Phase 128: the NEOs, at this sidereal time.
        for (const auto& n : m_neos) {
            MapObject mo;
            mo.name = n.name;
            mo.type = "NEO";
            mo.mag  = n.mag;
            mo.ra   = n.ra;
            mo.dec  = n.dec;
            mo.target = n.target;
            mo.rate = n.rateDegPerHour;
            mo.distAu = n.distAu;
            double alt, az, altN, azN;
            RADecToAltAz(n.ra, n.dec, lst, OBS_LAT, alt, az);
            RADecToAltAz(n.raNext, n.decNext, lst, OBS_LAT, altN, azN);
            mo.altDeg  = (float)alt;
            mo.azDeg   = (float)az;
            mo.visible = alt > -1.0;
            AltAzToXY(alt, az, mo.px, mo.py);
            AltAzToXY(altN, azN, mo.pxNext, mo.pyNext);
            m_objects.push_back(mo);
        }

        // Phase 130: satellites above the horizon.
        for (const auto& s : m_sats) {
            double alt, az, altN, azN;
            RADecToAltAz(s.ra, s.dec, lst, OBS_LAT, alt, az);
            if (alt < 0.0) continue;
            RADecToAltAz(s.raNext, s.decNext, lst, OBS_LAT, altN, azN);
            MapObject mo;
            mo.name = s.name;
            mo.type = "SAT";
            mo.mag  = 99;
            mo.ra = s.ra; mo.dec = s.dec;
            mo.altDeg = (float)alt; mo.azDeg = (float)az;
            mo.visible = true;
            mo.lit = s.sunlit; mo.rocket = s.rocket; mo.rangeKm = s.rangeKm;
            AltAzToXY(alt, az, mo.px, mo.py);
            AltAzToXY(altN, azN, mo.pxNext, mo.pyNext);
            m_objects.push_back(mo);
        }
    }

    // ── Phase 213.0: the wall view's scene ─────────────────────
    static std::wstring Wide(const std::string& u) {
        wchar_t w[256];
        if (MultiByteToWideChar(CP_UTF8, 0, u.c_str(), -1, w, 256) <= 0) return std::wstring();
        return w;
    }

    raduk::sky::scene::Frame MakeFrame(float cx, float cy, float R, bool allSky) const {
        raduk::sky::scene::Frame f;
        f.w = (float)m_w; f.h = (float)m_h;
        f.cx = cx; f.cy = cy; f.R = R;
        f.fontPx = (std::max)(12.0f, m_fontPx);
        f.allSky = allSky;
        f.showcase = m_showcase;
        f.statusH = 2.0f * (f.fontPx * 0.8f + 6.0f);
        f.sunAltDeg = -90.0;
        for (const auto& o : m_objects)
            if (o.type == "Sun") {
                f.sunAltDeg = o.altDeg;
                AltAzToXY((std::max)(0.0, (double)o.altDeg), o.azDeg, f.sunX, f.sunY);
                break;
            }
        return f;
    }

    // An aircraft within this of where the scope points, now or on its
    // path over the next 30 s (phase 204.1), is ringed amber: about the
    // reach of a crossing over a planet's field in the time it takes to
    // notice, and wider than the internet feed's accuracy (about 0.6 deg
    // at 10 km for a fix 10 s old, inferred).
    static constexpr double kPlaneNearScopeDeg = 3.0;

    void BuildOverScene(const raduk::sky::scene::Frame& f, raduk::sky::scene::Scene& sc) {
        using namespace raduk::sky::scene;
        namespace glyph = raduk::sky::glyph;
        m_extraHits.clear();
        std::vector<SatView> sats;
        Counts n;
        for (const auto& o : m_objects) {
            if (o.type != "SAT") continue;
            ++n.sats; if (o.lit) ++n.satsLit; if (o.rocket) ++n.rocketBodies;
            if (!InCircle(o.px, o.py)) continue;
            SatView v; v.name = o.name; v.x = o.px; v.y = o.py; v.nx = o.pxNext; v.ny = o.pyNext;
            v.lit = o.lit; v.rocket = o.rocket;
            v.iss = o.name.rfind("ISS", 0) == 0 || o.name.find("ZARYA") != std::string::npos;
            sats.push_back(v);
        }

        // Where the scope points, for an aircraft crossing near it.
        double mAlt = -90, mAz = 0;
        if (m_mountValid) RADecToAltAz(m_mountRA, m_mountDec, LST(), OBS_LAT, mAlt, mAz);

        std::vector<raduk::sky::scene::PlaneMark> planes;   // not this class's PlaneMark
        for (const auto& p : m_planes) {
            if (p.altDeg < 0.0) continue;
            ++n.planes;
            raduk::sky::scene::PlaneMark m;
            AltAzToXY(p.altDeg, p.azDeg, m.x, m.y);
            if (!InCircle(m.x, m.y)) continue;
            float x2, y2;
            AltAzToXY(p.altNext, p.azNext, x2, y2);
            m.heading = glyph::HeadingToward(m.x, m.y, x2, y2);
            m.label = p.label; m.altFt = p.altFt;
            if (const auto* tr = m_trails.Get(p.hex))
                for (const auto& q : *tr) {
                    if (q.altDeg < 0.0) continue;
                    glyph::P2 s2; AltAzToXY(q.altDeg, q.azDeg, s2.x, s2.y);
                    m.trail.push_back(s2);
                }
            // The pass: the closest its path comes to where the scope points.
            raduk::sky::AirApproach pass;
            if (m_mountValid && mAlt > 0.0) pass = raduk::sky::ClosestApproach(p.path, mAlt, mAz);
            const bool nowNear = m_mountValid && mAlt > 0.0
                              && raduk::sky::SkySepDeg(p.altDeg, p.azDeg, mAlt, mAz) < kPlaneNearScopeDeg;
            const bool passNear = pass.ok && pass.minSepDeg < kPlaneNearScopeDeg && pass.altAtMinDeg > 0.0;
            m.nearScope = nowNear || passNear;
            planes.push_back(m);
            char b[300];
            std::snprintf(b, sizeof(b), "%s%s%s  %s  \xC2\xB7  %.0f km away, %.0f\xC2\xB0 up", p.label.c_str(),
                          p.type.empty() ? "" : "  ", p.type.c_str(), raduk::sky::FeetText(p.altFt).c_str(),
                          p.rangeKm, p.altDeg);
            std::string tip = b;
            if (p.path.size() >= 2 && p.path[1].t > p.path[0].t) {
                const double rate = raduk::sky::SkySepDeg(p.path[0].altDeg, p.path[0].azDeg,
                                                          p.path[1].altDeg, p.path[1].azDeg)
                                  / (p.path[1].t - p.path[0].t);
                std::snprintf(b, sizeof(b), ", %.1f\xC2\xB0/s", rate);
                tip += b;
            }
            if (passNear && pass.tMinSec >= 1.0) {
                std::snprintf(b, sizeof(b), "  \xC2\xB7  passes %.1f\xC2\xB0 from the scope in %.0f s",
                              pass.minSepDeg, pass.tMinSec);
                tip += b;
            }
            m_extraHits.push_back({ m.x, m.y, Wide(tip) });
        }

        CarMark car;
        if (m_roadster.has) {
            double alt, az, alt2, az2;
            RADecToAltAz(m_roadster.ra, m_roadster.dec, LST(), OBS_LAT, alt, az);
            RADecToAltAz(m_roadster.raNext, m_roadster.decNext, LST(), OBS_LAT, alt2, az2);
            car.above = alt > 0.0;
            // Below the horizon it waits on the rim at its azimuth, faded.
            AltAzToXY(f.allSky ? (std::max)(0.0, alt) : alt, az, car.x, car.y);
            float x2, y2;
            AltAzToXY(f.allSky ? (std::max)(0.0, alt2) : alt2, az2, x2, y2);
            car.heading = glyph::HeadingToward(car.x, car.y, x2, y2, 1.5708f);
            car.distAu = m_roadster.distAu;
            car.has = InCircle(car.x, car.y);
            n.roadster = true; n.roadsterAu = m_roadster.distAu;
            if (car.has) {
                char b[200];
                std::snprintf(b, sizeof(b), "Tesla Roadster  %.3f au (%.1f million km)%s  \xC2\xB7  "
                              "from JPL Horizons; far too faint to see", m_roadster.distAu,
                              m_roadster.distAu * 149.5978707, car.above ? "" : ", below the horizon");
                m_extraHits.push_back({ car.x, car.y, Wide(b) });
            }
        }

        std::vector<LaunchMark> launches;
        for (const auto& L : m_launchMarks) {
            float rx, ry;
            AltAzToXY(0.0, L.azDeg, rx, ry);
            LaunchMark m;
            const float sc2 = f.fontPx * 0.95f;
            const float dx = f.cx - rx, dy = f.cy - ry, d = sqrtf(dx * dx + dy * dy);
            m.x = d > 1.0f ? rx + dx / d * sc2 * 1.3f : rx;
            m.y = d > 1.0f ? ry + dy / d * sc2 * 1.3f : ry;
            if (!InCircle(m.x, m.y)) continue;
            m.heading = glyph::HeadingToward(m.x, m.y, f.cx, f.cy);
            m.where = L.where; m.countdown = L.countdown; m.liftoff = L.liftoff;
            launches.push_back(m);
            m_extraHits.push_back({ m.x, m.y, Wide(L.name + "  " + L.countdown) });
        }

        // The telescope at the centre of the dome (the owner, 2026-12-20:
        // "The map should always be as a view overhead, with the telescope
        // in the middle. Like a planetarium."), pointing where the mount does.
        TelescopeMark scope;
        scope.has = f.allSky;
        if (m_mountValid && mAlt > -5.0) {
            scope.pointing = true;
            scope.altDeg = mAlt; scope.azDeg = mAz;
            AltAzToXY(mAlt, mAz, scope.tx, scope.ty);
        }
        if (scope.has) {
            char b[160];
            if (scope.pointing)
                std::snprintf(b, sizeof(b), "The telescope, at the centre of the sky: pointing %.0f\xC2\xB0 up, azimuth %.0f\xC2\xB0",
                              mAlt, mAz);
            else
                std::snprintf(b, sizeof(b), "The telescope, at the centre of the sky: mount position not known");
            m_extraHits.push_back({ f.cx, f.cy, Wide(b) });
        }

        n.flightsOn = m_flightsOn;
        n.flightCredit = m_flightCredit;
        BuildOver(f, planes, sats, car, launches, m_launchCard, n, sc, scope);
    }

    std::wstring ExtraTipAt(float mx, float my) {
        float best = 16.0f;
        const ExtraHit* hit = nullptr;
        for (const auto& h : m_extraHits) {
            const float d = sqrtf((h.x - mx) * (h.x - mx) + (h.y - my) * (h.y - my));
            if (d < best) { best = d; hit = &h; }
        }
        if (!hit) return std::wstring();
        m_hoverExtraX = hit->x; m_hoverExtraY = hit->y;
        return hit->tip;
    }

    // ── Phase 213.0: the planets, the Moon and the Sun as lit globes ──
    // Rendered once into a sprite (sky/PlanetGlobe.h) and kept as a
    // bitmap until the size, the phase (3 deg) or the side the light
    // comes from (6 deg) changes, so a frame costs one bitmap draw each.
    struct GlobeEntry { ID2D1Bitmap* bmp; float ox, oy; int w, h; };
    void ReleaseGlobes() {
        for (auto& g : m_globes) if (g.second.bmp) g.second.bmp->Release();
        m_globes.clear();
    }
    float GlobeScale() const { return (std::max)(12.0f, m_fontPx) / 14.0f; }
    // The sky's north and east on the map at (raH, decDeg), measured by the
    // map's own projection, for turning a globe as the sky is turned.
    raduk::sky::globe::SkyFrame FrameAt(double raH, double decDeg) const {
        const double lst = LST();
        auto xy = [&](double ra, double dec, float& x, float& y) {
            double alt = 0, az = 0;
            RADecToAltAz(ra, dec, lst, OBS_LAT, alt, az);
            AltAzToXY(alt, az, x, y);
        };
        float x0, y0, xn, yn, xe, ye;
        xy(raH, decDeg, x0, y0);
        xy(raH, (std::min)(89.9, decDeg + 0.2), xn, yn);
        xy(raH + 0.2 / 15.0 / (std::max)(0.05, cos(decDeg * M_PI / 180.0)), decDeg, xe, ye);
        raduk::sky::globe::SkyFrame f;
        const float ln = sqrtf((xn - x0) * (xn - x0) + (yn - y0) * (yn - y0));
        const float le = sqrtf((xe - x0) * (xe - x0) + (ye - y0) * (ye - y0));
        if (ln > 1e-4f) { f.nx = (xn - x0) / ln; f.ny = (yn - y0) / ln; }
        if (le > 1e-4f) { f.ex = (xe - x0) / le; f.ey = (ye - y0) / le; }
        return f;
    }

    bool DrawGlobe(raduk::sky::globe::Body b, float x, float y, float r, double phaseDeg, float opacity,
                   const raduk::sky::globe::Axes& ax = raduk::sky::globe::Axes()) {
        namespace gl = raduk::sky::globe;
        if (!m_rt) return false;
        float ux = 1.0f, uy = 0.0f;
        if (m_sunValid) { ux = m_sunPx - x; uy = m_sunPy - y; }
        const bool nv = Theme::NightVisionOn();
        const gl::Key key = gl::MakeKey(b, r, phaseDeg, atan2f(uy, ux), ax, nv);
        auto it = m_globes.find(key);
        if (it == m_globes.end()) {
            if (m_globes.size() > 48) ReleaseGlobes();
            // Drawn from the key's own steps, so the picture is the key's.
            const float qa = key.angleStep * 6.0f * (float)M_PI / 180.0f;
            gl::Sprite sp = gl::Render(b, (float)key.radiusPx, key.phaseStep * 3.0, cosf(qa), sinf(qa),
                                       gl::AxesFromKey(key, ax));
            if (nv) {
                for (size_t i = 0; i + 3 < sp.bgra.size(); i += 4) {
                    const int lum = Theme::NightLuminance(sp.bgra[i + 2], sp.bgra[i + 1], sp.bgra[i]);
                    sp.bgra[i + 2] = (uint8_t)(std::min)(lum, (int)sp.bgra[i + 3]);
                    sp.bgra[i + 1] = (uint8_t)(std::min)((int)(lum * Theme::kNightGreenFraction), (int)sp.bgra[i + 3]);
                    sp.bgra[i] = 0;
                }
            }
            ID2D1Bitmap* bmp = nullptr;
            m_rt->CreateBitmap(D2D1::SizeU((UINT32)sp.w, (UINT32)sp.h), sp.bgra.data(), (UINT32)sp.w * 4,
                               D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                                                        D2D1_ALPHA_MODE_PREMULTIPLIED)), &bmp);
            if (!bmp) return false;
            it = m_globes.emplace(key, GlobeEntry{ bmp, sp.ox, sp.oy, sp.w, sp.h }).first;
        }
        const GlobeEntry& g = it->second;
        m_rt->DrawBitmap(g.bmp, D2D1::RectF(x - g.ox, y - g.oy, x - g.ox + g.w, y - g.oy + g.h), opacity,
                         D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        return true;
    }

    // ── D2D rendering ──────────────────────────────────────────
    void Draw() {
        if (!m_rt) return;
        LARGE_INTEGER qf{}, q0{};
        QueryPerformanceFrequency(&qf);
        QueryPerformanceCounter(&q0);

        m_rt->BeginDraw();
        m_rt->SetTransform(D2D1::Matrix3x2F::Translation(
            0.0f, (float)m_chrome.CaptionHeight()));
        m_rt->Clear(Theme::Color(Theme::BG_VOID));   // 132.3b: was deep-space blue
        m_labelQ.clear();
        m_queueLabels = true;   // 176.6: placed by FlushLabels below
        // 213.0: where no label may go. The site block is last frame's.
        m_keepOut.clear();
        {
            const float fp = (std::max)(12.0f, m_fontPx);
            m_keepOut.push_back({ 0.0f, (float)m_h - raduk::sky::scene::FooterH(fp), (float)m_w, (float)m_h });
            if (m_siteBox.r > m_siteBox.l) m_keepOut.push_back(m_siteBox);
        }

        float cx, cy, R;
        MapGeom(cx, cy, R);   // 213.0: centred above the status lines

        // ── Phase 213.0: the all-sky view's sky, bezel and rings ──
        // From sky/SkyScene.h; the zoomed view keeps its grid below.
        const bool allSky = m_zoom <= 1.01f;
        raduk::sky::scene::Frame frame = MakeFrame(cx, cy, R, allSky);
        // 213.0: the Sun's place on the map, below the horizon too, for the
        // side each globe is lit from.
        m_sunValid = false;
        for (const auto& o : m_objects)
            if (o.type == "Sun") { AltAzToXY(o.altDeg, o.azDeg, m_sunPx, m_sunPy); m_sunValid = true; break; }
        if (allSky) {
            raduk::sky::scene::Scene under;
            raduk::sky::scene::BuildUnder(frame, under);
            m_scene2d.Draw(m_rt, m_dwrite, under.under, m_fontPx, cx, cy, R);
            m_topItems = std::move(under.top);
            m_keepOut.insert(m_keepOut.end(), under.marks.begin(), under.marks.end());
        } else {
            m_topItems.clear();
        }

        if (!allSky) {
        // ── Horizon circle fill ────────────────────────────────
        ID2D1SolidColorBrush* skyBrush = nullptr;
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::DEEP), &skyBrush);
        if (skyBrush) {
            m_rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx,cy), R, R), skyBrush);
            skyBrush->Release();
        }

        // ── Altitude rings / grid ─────────────────────────────
        ID2D1SolidColorBrush* ringBrush = nullptr;
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::BORDER, 0.9f), &ringBrush);
        if (ringBrush) {
            if (m_zoom <= 1.5f) {
                // Full-sky: draw altitude rings as circles
                for (int alt : {30, 60}) {
                    float r = (float)(90 - alt) / 90.0f * R;
                    m_rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx,cy), r, r),
                                      ringBrush, 0.5f);
                }
            } else {
                // Zoomed: draw degree grid lines (every 10° of alt)
                // Horizontal lines (constant altitude)
                float fov   = FOVDeg();
                float scale = R / fov;
                float altBase = floorf((m_centerAlt - fov) / 10.0f) * 10.0f;
                for (float alt = altBase; alt <= m_centerAlt + fov; alt += 10.0f) {
                    if (alt < 0 || alt > 90) continue;
                    float y0 = cy - (alt - m_centerAlt) * scale;
                    m_rt->DrawLine(D2D1::Point2F(0, y0), D2D1::Point2F((float)m_w, y0),
                                   ringBrush, 0.4f);
                }
            }
            ringBrush->Release();
        }

        // ── Horizon circle border ──────────────────────────────
        ID2D1SolidColorBrush* horizBrush = nullptr;
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::ACCENT, 0.6f), &horizBrush);
        if (horizBrush) {
            m_rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx,cy), R, R),
                              horizBrush, 1.5f);
            horizBrush->Release();
        }

        // ── Cardinal direction lines ───────────────────────────
        ID2D1SolidColorBrush* cardBrush = nullptr;
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::BORDER, 0.7f), &cardBrush);
        if (cardBrush) {
            // N-S line
            m_rt->DrawLine(D2D1::Point2F(cx, cy-R), D2D1::Point2F(cx, cy+R),
                           cardBrush, 0.5f);
            // E-W line
            m_rt->DrawLine(D2D1::Point2F(cx-R, cy), D2D1::Point2F(cx+R, cy),
                           cardBrush, 0.5f);
            cardBrush->Release();
        }

        // ── Cardinal labels ────────────────────────────────────
        DrawCompassLabel(L"N", cx,     cy-R-14);
        DrawCompassLabel(L"S", cx,     cy+R+2);
        // 2026-12-19: East RIGHT, West LEFT, from the same projection as
        // everything else on the map (sky/SkyChart.h CompassDir), so a
        // label can never again sit on the other side from its sky.
        {
            float ex = 0.0f, ey = 0.0f;
            raduk::sky::CompassDir(90.0, ex, ey);    // east: ex = +1
            DrawCompassLabel(L"E", ex > 0.0f ? cx+R+4 : cx-R-14, cy-6);
            DrawCompassLabel(L"W", ex > 0.0f ? cx-R-14 : cx+R+4, cy-6);
        }
        }   // !allSky: phase 213.0 draws the all-sky view's own

        // ── Stars + Messier / DSO objects ─────────────────────
        ID2D1SolidColorBrush* dsoBrush  = nullptr;
        ID2D1SolidColorBrush* starBrush = nullptr;
        ID2D1SolidColorBrush* dsoFade   = nullptr;
        ID2D1SolidColorBrush* starHalo  = nullptr;
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT, 0.12f), &starHalo);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::ACCENT, 0.8f), &dsoBrush);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT, 0.9f), &starBrush);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT_DIM, 0.3f), &dsoFade);

        for (const auto& obj : m_objects) {
            if (obj.type == "Planet" || obj.type == "Sun" || obj.type == "Moon") continue;
            if (!InCircle(obj.px, obj.py)) continue;

            if (obj.type == "Star") {
                // White dots, size by magnitude — more aggressive scaling
                float sz = std::max(0.8f, 4.5f - obj.mag * 0.55f);
                if (!starBrush) continue;
                // Phase 213.0: a soft halo round the bright ones, as a
                // planetarium draws them, so the eye finds them first.
                // 213.0: labels keep off the star dots too.
                if (obj.visible) m_keepOut.push_back({ obj.px - sz - 1.0f, obj.py - sz - 1.0f, obj.px + sz + 1.0f, obj.py + sz + 1.0f });
                if (obj.mag < 2.5f && obj.visible && starHalo)
                    m_rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(obj.px, obj.py), sz * 2.4f, sz * 2.4f), starHalo);
                m_rt->FillEllipse(
                    D2D1::Ellipse(D2D1::Point2F(obj.px, obj.py), sz, sz),
                    obj.visible ? starBrush : dsoFade);
                // Label when zoomed and bright enough
                if (m_zoom >= 4.0f && obj.mag < 2.5f && obj.visible && m_labelFormat)
                    DrawObjectLabel(obj.name.c_str(),
                        obj.px + sz + 2, obj.py - 5, 0.8f, 0.85f, 0.95f);
            } else {
                // Messier / DSO — cyan, more aggressive magnitude scaling
                float sz = std::max(2.0f, 7.0f - obj.mag * 0.55f);
                auto* br = obj.visible ? dsoBrush : dsoFade;
                if (!br) continue;
                if (obj.type == "GC" || obj.type == "OC")
                    m_rt->DrawEllipse(
                        D2D1::Ellipse(D2D1::Point2F(obj.px, obj.py), sz, sz), br, 1.2f);
                else
                    m_rt->FillEllipse(
                        D2D1::Ellipse(D2D1::Point2F(obj.px, obj.py), sz, sz), br);
                // Label Messier at lower zoom threshold — always show M-number
                if (obj.visible && m_zoom >= 1.5f && m_labelFormat)
                    DrawObjectLabel(obj.name.c_str(),
                        obj.px + sz + 3, obj.py - 5, 0.0f, 0.8f, 0.9f);
            }
        }
        if (dsoBrush)  dsoBrush->Release();
        if (starBrush) starBrush->Release();
        if (dsoFade)   dsoFade->Release();
        if (starHalo)  starHalo->Release();

        // ── Sun ───────────────────────────────────────────────
        for (const auto& obj : m_objects) {
            if (obj.type != "Sun") continue;
            if (!InCircle(obj.px, obj.py)) continue;
            // 213.0: a limb-darkened disc in its glow.
            float sz = raduk::sky::globe::BaseRadius(raduk::sky::globe::Body::Sun) * GlobeScale();
            DrawGlobe(raduk::sky::globe::Body::Sun, obj.px, obj.py, sz, 0.0, obj.visible ? 1.0f : 0.3f);
            // Label — use title format (bold)
            if (m_titleFormat) {
                ID2D1SolidColorBrush* lb = nullptr;
                m_rt->CreateSolidColorBrush(Theme::NVf(D2D1::ColorF(1.0f, 0.92f, 0.2f,
                                            obj.visible ? 0.95f : 0.4f)), &lb);
                if (lb) {
                    D2D1_RECT_F r = D2D1::RectF(obj.px+sz+5, obj.py-10, obj.px+sz+80, obj.py+10);
                    m_titleFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    m_rt->DrawText(L"Sun", 3, m_titleFormat, r, lb);
                    m_keepOut.push_back({ r.left, r.top, r.left + m_fontPx * 1.8f, r.bottom });   // 213.0
                    lb->Release();
                }
            }
        }

        // ── Moon ──────────────────────────────────────────────
        for (const auto& obj : m_objects) {
            if (obj.type != "Moon") continue;
            if (!InCircle(obj.px, obj.py)) continue;
            // phase stored in magnitude field by UpdatePlanets
            double phase = obj.mag; // 0=new, 0.5=full
            // 213.0: a lit globe at its real phase (phase 0 new, 0.5 full;
            // phase angle 180 deg at new, 0 at full).
            const float sz = raduk::sky::globe::BaseRadius(raduk::sky::globe::Body::Moon) * GlobeScale();
            const double phaseAngle = acos(-cos(2.0 * M_PI * phase)) * 180.0 / M_PI;
            // Turned as it really is: its maria through the night's libration
            // and pole angle (sky/LunarGeometry.h's body axes).
            raduk::sky::globe::Axes moonAx;
            {
                const raduk::core::RigConfig& rig = raduk::core::RigConfig::Get();
                const raduk::sky::LunarView lv = raduk::sky::LunarViewAt(raduk::sky::CurrentJD(),
                    raduk::sky::LunarObserver{ OBS_LAT, OBS_LON, rig.siteElevationM, true });
                moonAx = raduk::sky::globe::MoonAxes({ lv.axisX.x, lv.axisX.y, lv.axisX.z },
                                                     { lv.axisY.x, lv.axisY.y, lv.axisY.z },
                                                     { lv.axisZ.x, lv.axisZ.y, lv.axisZ.z },
                                                     obj.ra, obj.dec, FrameAt(obj.ra, obj.dec));
            }
            DrawGlobe(raduk::sky::globe::Body::Moon, obj.px, obj.py, sz, phaseAngle, obj.visible ? 1.0f : 0.3f, moonAx);

            // Label
            if (m_titleFormat) {
                ID2D1SolidColorBrush* lb = nullptr;
                m_rt->CreateSolidColorBrush(Theme::NVf(D2D1::ColorF(0.75f,0.80f,0.90f,
                                            obj.visible ? 0.95f : 0.4f)), &lb);
                if (lb) {
                    D2D1_RECT_F r = D2D1::RectF(obj.px+sz+5, obj.py-10, obj.px+sz+80, obj.py+10);
                    m_titleFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                    m_rt->DrawText(L"Moon", 4, m_titleFormat, r, lb);
                    m_keepOut.push_back({ r.left, r.top, r.left + m_fontPx * 2.4f, r.bottom });   // 213.0
                    lb->Release();
                }
            }
        }

        // ── Planet objects ─────────────────────────────────────
        static const struct { const char* name; UINT32 color; float sz; } kPlanetStyle[] = {
            {"Mercury", 0xA0A0B0, 5.0f},
            {"Venus",   0xFFFFCC, 8.0f},
            {"Mars",    0xFF6633, 7.0f},
            {"Jupiter", 0xFFD280, 10.0f},
            {"Saturn",  0xC8A860, 9.0f},
            {"Uranus",  0x7FDFFF, 6.0f},
            {"Neptune", 0x4488FF, 6.0f},
        };

        for (const auto& obj : m_objects) {
            if (obj.type != "Planet") continue;
            if (!InCircle(obj.px, obj.py)) continue;

            UINT32 col  = Theme::ACCENT & 0x00FFFFFFu;
            float  sz   = 7.0f;
            for (auto& ps : kPlanetStyle) {
                if (obj.name == ps.name) { col = ps.color; sz = ps.sz; break; }
            }

            float r = (col >> 16) & 0xFF, g = (col >> 8) & 0xFF, b = col & 0xFF;
            // 213.0: a lit globe at its real phase angle, floating on its
            // shadow; the flat disc below only if a globe cannot be made.
            raduk::sky::globe::Body gb;
            if (raduk::sky::globe::BodyFromName(obj.name, gb)) {
                const float gr = raduk::sky::globe::BaseRadius(gb) * GlobeScale();
                const raduk::sky::PlanetPhase ph = raduk::sky::PlanetPhaseAt(obj.name, raduk::sky::CurrentJD());
                // Turned as it really is: its pole from the IAU elements, so
                // Saturn's rings open by the night's true tilt.
                const raduk::sky::globe::Axes pax = raduk::sky::globe::PlanetAxes(
                    gb, raduk::sky::CurrentJD(), obj.ra, obj.dec, FrameAt(obj.ra, obj.dec));
                if (DrawGlobe(gb, obj.px, obj.py, gr, ph.valid ? ph.phaseAngleDeg : 0.0, obj.visible ? 1.0f : 0.3f, pax)) {
                    sz = gb == raduk::sky::globe::Body::Saturn ? gr * 2.3f : gr * 1.1f;   // labels clear the rings
                    if (obj.visible && m_labelFormat)
                        DrawObjectLabel(obj.name.c_str(), obj.px + sz + 3, obj.py - 6, r/255.f, g/255.f, b/255.f, 0.85f, 0);
                    if (obj.visible) m_keepOut.push_back({ obj.px - sz, obj.py - gr, obj.px + sz, obj.py + gr });
                    continue;
                }
            }
            ID2D1SolidColorBrush* pb = nullptr;
            m_rt->CreateSolidColorBrush(
                Theme::NVf(D2D1::ColorF(r/255.f, g/255.f, b/255.f,
                             obj.visible ? 1.0f : 0.3f)), &pb);
            if (pb) {
                m_rt->FillEllipse(
                    D2D1::Ellipse(D2D1::Point2F(obj.px, obj.py), sz, sz), pb);
                // Glow ring
                ID2D1SolidColorBrush* glow = nullptr;
                m_rt->CreateSolidColorBrush(
                    Theme::NVf(D2D1::ColorF(r/255.f, g/255.f, b/255.f, 0.25f)), &glow);
                if (glow) {
                    m_rt->DrawEllipse(
                        D2D1::Ellipse(D2D1::Point2F(obj.px, obj.py), sz+3, sz+3),
                        glow, 1.5f);
                    glow->Release();
                }
                pb->Release();
            }

            // Planet label
            if (obj.visible && m_labelFormat) {
                DrawObjectLabel(obj.name.c_str(), obj.px + sz + 3, obj.py - 6,
                                r/255.f, g/255.f, b/255.f, 0.85f, 0);
            }
        }

        // ── Phase 128: near-Earth objects ─────────────────────
        // An orange diamond, a line to where it will be in an hour, and
        // its name and predicted magnitude. Faded below the horizon.
        {
            ID2D1SolidColorBrush *neoBr = nullptr, *neoFade = nullptr;
            m_rt->CreateSolidColorBrush(Theme::NVf(D2D1::ColorF(1.0f, 0.62f, 0.15f, 0.95f)), &neoBr);
            m_rt->CreateSolidColorBrush(Theme::NVf(D2D1::ColorF(1.0f, 0.62f, 0.15f, 0.30f)), &neoFade);
            for (const auto& obj : m_objects) {
                if (obj.type != "NEO" || !InCircle(obj.px, obj.py)) continue;
                auto* br = obj.visible ? neoBr : neoFade;
                if (!br) continue;
                m_rt->DrawLine(D2D1::Point2F(obj.px, obj.py),
                               D2D1::Point2F(obj.pxNext, obj.pyNext), br, 1.2f);
                const float s = 5.0f;
                const D2D1_POINT_2F p[4] = { {obj.px, obj.py - s}, {obj.px + s, obj.py},
                                             {obj.px, obj.py + s}, {obj.px - s, obj.py} };
                for (int k = 0; k < 4; ++k)
                    m_rt->DrawLine(p[k], p[(k + 1) % 4], br, 1.6f);
                // Phase 130: always named, like the planets, so someone
                // passing the screen can read what each diamond is.
                if (m_labelFormat) {
                    char lbl[96];
                    snprintf(lbl, sizeof(lbl), "%s  %.1f", obj.name.c_str(), obj.mag);
                    // Below the horizon it is still named, but faded like
                    // its diamond, so the ones up now stand out.
                    DrawObjectLabel(lbl, obj.px + s + 3, obj.py - 6, 1.0f, 0.7f, 0.3f,
                                    obj.visible ? 0.85f : 0.35f, obj.visible ? 2 : 5);
                }
            }
            if (neoBr)   neoBr->Release();
            if (neoFade) neoFade->Release();
        }

        // ── Phase 213.0: satellites, rocket bodies, launches, the
        // Roadster and aircraft, and on the wall map the legend and the
        // launch card (sky/SkyScene.h). Phase 130's satellites keep their
        // rules: sunlit ones are drawn and named, the shadowed a dim dot.
        {
            raduk::sky::scene::Scene over;
            BuildOverScene(frame, over);
            m_scene2d.Draw(m_rt, m_dwrite, over.over, m_fontPx, cx, cy, R);
            for (const auto& it : over.over)
                if (it.type == raduk::sky::scene::Item::Type::Panel)
                    m_keepOut.push_back({ it.x, it.y, it.x + it.x2, it.y + it.y2 });
            m_keepOut.insert(m_keepOut.end(), over.marks.begin(), over.marks.end());
            for (const auto& l : over.labels)
                DrawObjectLabel(l.text.c_str(), l.x, l.y, l.c.r, l.c.g, l.c.b, l.c.a, l.priority);
            m_scene2d.Draw(m_rt, m_dwrite, m_topItems, m_fontPx, cx, cy, R);   // the compass, on top
        }

        // ── Mount crosshair ────────────────────────────────────
        if (m_mountValid) {
            double lst = LST();
            double alt, az;
            RADecToAltAz(m_mountRA, m_mountDec, lst, OBS_LAT, alt, az);
            if (alt > -5.0) {
                float mx, my;
                AltAzToXY(alt, az, mx, my);

                ID2D1SolidColorBrush* xhBrush = nullptr;
                m_rt->CreateSolidColorBrush(Theme::Color(Theme::GREEN, 0.9f), &xhBrush);
                if (xhBrush) {
                    float arm = 12.0f;
                    m_rt->DrawLine(D2D1::Point2F(mx-arm, my), D2D1::Point2F(mx+arm, my),
                                   xhBrush, 1.5f);
                    m_rt->DrawLine(D2D1::Point2F(mx, my-arm), D2D1::Point2F(mx, my+arm),
                                   xhBrush, 1.5f);
                    m_rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(mx,my), 6, 6),
                                      xhBrush, 1.0f);
                    xhBrush->Release();
                }
                // FOV circle: half the sensor's diagonal field, from the
                // imaging train (phase 149.0), not one camera's 0.13 deg.
                const double halfDiagDeg = raduk::core::RigConfig::Get().Train().FovDiagDeg() * 0.5;
                float fovPx = (float)(halfDiagDeg / 90.0) * R * 2;
                ID2D1SolidColorBrush* fovBrush = nullptr;
                m_rt->CreateSolidColorBrush(Theme::Color(Theme::GREEN, 0.2f), &fovBrush);
                if (fovBrush) {
                    m_rt->DrawEllipse(
                        D2D1::Ellipse(D2D1::Point2F(mx,my), fovPx, fovPx),
                        fovBrush, 0.8f);
                    fovBrush->Release();
                }
            }
        }

        // ── Phase 176.4/176.6: pointing-model points ───────────
        if (ModelLayerVisible()) {
            ID2D1SolidColorBrush* mb = nullptr;
            m_rt->CreateSolidColorBrush(Theme::Color(Theme::AMBER, 0.55f), &mb);
            const double rms = ModelRms();
            const bool pulsing = GetTickCount64() < m_modelPulseUntil;
            if (mb) {
                for (size_t i = 0; i < m_modelPts.size(); ++i) {
                    const auto& p = m_modelPts[i];
                    if (p.alt < -5.0) continue;
                    float px, py;
                    AltAzToXY(p.alt, p.az, px, py);
                    if (!InCircle(px, py)) continue;
                    const float s = 4.0f;
                    m_rt->DrawLine(D2D1::Point2F(px - s, py), D2D1::Point2F(px + s, py), mb, 1.2f);
                    m_rt->DrawLine(D2D1::Point2F(px, py - s), D2D1::Point2F(px, py + s), mb, 1.2f);
                    // The newest is last (the model keeps them in order).
                    if (pulsing && i + 1 == m_modelPts.size())
                        m_rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(px, py), 9, 9), mb, 1.2f);
                    if (ModelOutlier(p.residArcmin, rms)) {
                        char lab[24];
                        std::snprintf(lab, sizeof lab, "%.1f'", p.residArcmin);
                        DrawObjectLabel(lab, px + 6, py - 6, 1.0f, 0.75f, 0.3f, 0.85f, 4);
                    }
                }
                mb->Release();
            }
        }

        FlushLabels();

        // ── Hover highlight ────────────────────────────────────
        if (m_hoverIdx >= 0 && m_hoverIdx < (int)m_objects.size()) {
            const auto& ho = m_objects[m_hoverIdx];
            ID2D1SolidColorBrush* hBrush = nullptr;
            m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT, 0.15f), &hBrush);
            if (hBrush) {
                m_rt->DrawEllipse(
                    D2D1::Ellipse(D2D1::Point2F(ho.px, ho.py), 12, 12),
                    hBrush, 1.0f);
                hBrush->Release();
            }
            // Tooltip: name + alt
            wchar_t tip[128];
            MultiByteToWideChar(CP_UTF8, 0, ho.name.c_str(), -1, tip, 128);
            wchar_t full[160];
            swprintf(full, 160, L"%s  %.0f°", tip, ho.altDeg);
            DrawTooltip(full, ho.px, ho.py);
        }

        // 176.6: a model point's own residual, on hover.
        if (m_hoverIdx < 0 && m_hoverModel >= 0 && m_hoverModel < (int)m_modelPts.size()
            && ModelLayerVisible()) {
            const auto& p = m_modelPts[m_hoverModel];
            float px, py;
            AltAzToXY(p.alt, p.az, px, py);
            const double ageH = p.t > 0 ? ((double)time(nullptr) - p.t) / 3600.0 : -1.0;
            wchar_t src[16]; MultiByteToWideChar(CP_UTF8, 0, p.src.c_str(), -1, src, 16);
            wchar_t tip[128];
            if (ageH >= 0) swprintf(tip, 128, L"Model point (%s): %.1f' after fit, %.1f h old", src, p.residArcmin, ageH);
            else           swprintf(tip, 128, L"Model point (%s): %.1f' after fit", src, p.residArcmin);
            DrawTooltip(tip, px, py);
        }

        // 213.0: an aircraft, the Roadster or a launch, on hover.
        if (m_hoverIdx < 0 && !m_hoverExtra.empty())
            DrawTooltip(m_hoverExtra.c_str(), m_hoverExtraX, m_hoverExtraY);

        // ── Status bar ─────────────────────────────────────────
        {
            time_t t = time(nullptr);
            struct tm lt{};
            localtime_s(&lt, &t);
            wchar_t status[256];
            if (m_zoom <= 1.0f) {
                // The site used to lead this line. It now has its own
                // block in the upper-left corner -- see DrawSitePanel.
                swprintf(status, 256,
                    L"%02d:%02d LT   "
                    L"Left-click to GoTo  \u00B7  Right-click object for Info  \u00B7  Right-click sky to reset",
                    lt.tm_hour, lt.tm_min);
            } else {
                swprintf(status, 256,
                    L"%.1f\u00D7 zoom  \u00B7  FOV %.1f\u00B0  \u00B7  Alt %.0f\u00B0 Az %.0f\u00B0   "
                    L"Left-click to GoTo  \u00B7  Right-click object for Info  \u00B7  Right-click sky to reset",
                    m_zoom, FOVDeg(), m_centerAlt, m_centerAz);
            }
            if (m_statusFormat) {
                ID2D1SolidColorBrush* sb = nullptr;
                m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT_DIM, 0.9f), &sb);
                if (sb) {
                    // Height from the font, not a constant 18: the status
                    // text scales with the window now, and at 30px labels
                    // an 18px strip clipped it.
                    const float sh = m_fontPx * 0.8f + 6.0f;
                    D2D1_RECT_F sr = D2D1::RectF(4, m_h - sh, m_w - 4.0f, (float)m_h);
                    m_statusFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                    m_rt->DrawText(status, (UINT32)wcslen(status), m_statusFormat, sr, sb);
                    // Phase 130: what moving things are up, and why there
                    // are not more, one line above.
                    int up = 0, lit = 0, neoUp = 0;
                    for (const auto& o : m_objects) {
                        if (o.type == "SAT") { ++up; if (o.lit) ++lit; }
                        else if (o.type == "NEO" && o.altDeg > 0.0f) ++neoUp;
                    }
                    wchar_t counts[400];
                    swprintf(counts, 400,
                        L"Satellites up: %d (%d visible)   ·   NEOs: %d brighter than mag %.0f of %d, %d up",
                        up, lit, (int)m_neos.size(), m_neoMagLimit, m_neoFetched, neoUp);
                    // 176.6: the pointing model's summary, here rather than
                    // under the site panel where it was drawn before.
                    if (!m_modelSummary.empty()) {
                        wchar_t ms[200];
                        MultiByteToWideChar(CP_UTF8, 0, m_modelSummary.c_str(), -1, ms, 200);
                        const size_t n = wcslen(counts);
                        swprintf(counts + n, 400 - n, L"   ·   %s%s", ms,
                                 ModelLayerVisible() ? L"" : L" (Ctrl+M shows)");
                    }
                    D2D1_RECT_F cr = D2D1::RectF(4, m_h - 2 * sh, m_w - 4.0f, m_h - sh);
                    m_rt->DrawText(counts, (UINT32)wcslen(counts), m_statusFormat, cr, sb);
                    // Phase 223.0: the fetched layers' ages, one line above.
                    if (!m_dataAges.empty()) {
                        wchar_t ages[400];
                        if (MultiByteToWideChar(CP_UTF8, 0, m_dataAges.c_str(), -1, ages, 400) <= 0) ages[0] = 0;
                        ID2D1SolidColorBrush* ab = nullptr;
                        m_rt->CreateSolidColorBrush(m_dataAgesStale ? Theme::Color(Theme::AMBER, 0.95f)
                                                                    : Theme::Color(Theme::TEXT_DIM, 0.9f), &ab);
                        D2D1_RECT_F ar = D2D1::RectF(4, m_h - 3 * sh, m_w - 4.0f, m_h - 2 * sh);
                        // One line always: a narrow map clips its end
                        // (from the left, so "Fetched" stays) rather than
                        // wrapping it over the counts.
                        const bool fits = TextWidth(ages, m_statusFormat) <= m_w - 8.0f;
                        m_statusFormat->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                        if (!fits) m_statusFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
                        m_rt->DrawText(ages, (UINT32)wcslen(ages), m_statusFormat, ar, ab ? ab : sb,
                                       D2D1_DRAW_TEXT_OPTIONS_CLIP);
                        m_statusFormat->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
                        m_statusFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                        if (ab) ab->Release();
                    }
                    sb->Release();
                }
            }
        }

        // ── Observing site, upper-left ─────────────────────────
        DrawSitePanel();

        // ── Click-to-confirm popup ─────────────────────────────
        if (m_confirmActive)
            DrawConfirmPopup();

        m_rt->SetTransform(D2D1::Matrix3x2F::Identity());
        m_chrome.Draw(m_rt, m_dwrite, m_w);
        HRESULT hr = m_rt->EndDraw();
        if (hr == D2DERR_RECREATE_TARGET) { ReleaseD2D(); InitD2D(); }
        LARGE_INTEGER q1{};
        QueryPerformanceCounter(&q1);
        if (qf.QuadPart > 0) {
            m_lastDrawMs = (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart;
            m_drawSumMs += m_lastDrawMs; ++m_drawN;
            if (m_lastDrawMs > m_drawMaxMs) m_drawMaxMs = m_lastDrawMs;
        }
    }

    // ── Observing site ─────────────────────────────────────────
    //
    // Upper-left, not the status bar. The status line sits on the last
    // few pixels of the window, and on this desk the map's bottom edge
    // can fall past the bottom of the monitor -- which left the one line
    // naming where the chart was drawn for somewhere unreadable. The
    // top-left corner of a window is on screen whenever any of it is.
    //
    // Full precision, as asked. Six decimal places is the app's own
    // ceiling: RigConfig::Save() writes the ini with "%.6f", so that is
    // about 11 cm here, and further digits would print only the binary
    // rounding of a value the file does not carry. Both forms are given
    // -- decimal degrees is what rig.ini and a phone GPS speak, DMS is
    // what the hand controller and most planetarium software want typed
    // in.
    //
    // Taken from OBS_LAT/OBS_LON rather than re-read from RigConfig, so
    // the label always describes the sky actually plotted beneath it.
    void DrawSitePanel() {
        if (!m_rt || !m_siteFormat || !m_labelFormat) return;
        const auto& rig = raduk::core::RigConfig::Get();

        wchar_t body[4][128];
        int n = 0;

        // Phase 130: the date and the time to the second, local and UT,
        // so anyone watching can see how fast the satellites move. The
        // map redraws every second while satellites are being placed.
        {
            SYSTEMTIME lt{}, ut{};
            GetLocalTime(&lt);
            GetSystemTime(&ut);
            static const wchar_t* kDay[7] = { L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat" };
            swprintf(body[n++], 128, L"%s %04d-%02d-%02d  %02d:%02d:%02d   UT %02d:%02d:%02d",
                     kDay[lt.wDayOfWeek % 7], lt.wYear, lt.wMonth, lt.wDay,
                     lt.wHour, lt.wMinute, lt.wSecond, ut.wHour, ut.wMinute, ut.wSecond);
        }

        if (!rig.SiteIsSet()) {
            swprintf(body[n++], 128, L"rig.ini carries no site");
            swprintf(body[n++], 128, L"the chart is drawn for 0° 0°");
        } else {
            wchar_t latDMS[64], lonDMS[64];
            ToDMS(OBS_LAT, L"N", L"S", latDMS, 64);
            ToDMS(OBS_LON, L"E", L"W", lonDMS, 64);
            swprintf(body[n++], 128, L"lat  %+11.6f°   %s", OBS_LAT, latDMS);
            swprintf(body[n++], 128, L"lon  %+11.6f°   %s", OBS_LON, lonDMS);

            wchar_t src[48] = L"";
            if (!rig.siteSource.empty())
                MultiByteToWideChar(CP_UTF8, 0, rig.siteSource.c_str(), -1, src, 48);
            // An unset elevation is not an elevation of zero. Windows
            // location gives latitude and longitude and no height, and
            // printing "0.0 m" for that reads as a site at sea level.
            if (rig.siteElevationM != 0.0)
                swprintf(body[n++], 128, L"elev %8.1f m    %s%s",
                         rig.siteElevationM, src[0] ? L"source: " : L"", src);
            else
                swprintf(body[n++], 128, L"elev   not set    %s%s",
                         src[0] ? L"source: " : L"", src);
        }

        const wchar_t* head = L"OBSERVING SITE";

        // Measured, not estimated. The panel has to fit the longest line
        // it actually renders; guessing a monospace advance is how the
        // help window ended up two columns short of its own text.
        m_labelFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        m_siteFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);

        const float headPx = m_fontPx;
        const float bodyPx = m_fontPx * 0.95f;
        float textW = TextWidth(head, m_labelFormat);
        for (int i = 0; i < n; i++)
            textW = (std::max)(textW, TextWidth(body[i], m_siteFormat));

        const float pad   = 9.0f;
        const float lineH = bodyPx * 1.40f;
        const float x0    = 12.0f;
        const float y0    = 10.0f;
        const float w     = textW + pad * 2.0f + 4.0f;
        const float h     = pad * 2.0f + headPx * 1.35f + lineH * n;
        m_siteBox = { x0, y0, x0 + w, y0 + h };   // 213.0: labels keep off it

        ID2D1SolidColorBrush* b = nullptr;
        m_rt->CreateSolidColorBrush(
            Theme::Color(Theme::DEEP, 0.85f), &b);
        if (b) {
            m_rt->FillRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(x0, y0, x0 + w, y0 + h), 4.0f, 4.0f), b);
            b->Release();
        }
        m_rt->CreateSolidColorBrush(
            Theme::Color(Theme::BORDER), &b);
        if (b) {
            m_rt->DrawRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(x0, y0, x0 + w, y0 + h), 4.0f, 4.0f),
                b, 1.0f);
            b->Release();
        }

        float y = y0 + pad;
        m_rt->CreateSolidColorBrush(
            Theme::Color(Theme::TEXT_DIM), &b);   // 132.3b: a legend, so dim
        if (b) {
            m_rt->DrawText(head, (UINT32)wcslen(head), m_labelFormat,
                           D2D1::RectF(x0 + pad, y, x0 + w, y + headPx * 1.35f), b);
            b->Release();
        }
        y += headPx * 1.35f;

        // Amber when the site is missing: a chart quietly drawn for the
        // Gulf of Guinea should not look like a reading.
        m_rt->CreateSolidColorBrush(
            rig.SiteIsSet() ? Theme::Color(Theme::TEXT, 0.95f)
                            : Theme::Color(Theme::AMBER, 0.95f), &b);   // no site: caution
        if (b) {
            for (int i = 0; i < n; i++) {
                m_rt->DrawText(body[i], (UINT32)wcslen(body[i]), m_siteFormat,
                               D2D1::RectF(x0 + pad, y, x0 + w, y + lineH), b);
                y += lineH;
            }
            b->Release();
        }
    }

    // Degrees to d m s, rounded at the seconds and carried properly:
    // 59.996 seconds must not print as 60.00.
    static void ToDMS(double deg, const wchar_t* pos, const wchar_t* neg,
                      wchar_t* out, size_t cap) {
        const wchar_t* hemi = (deg >= 0.0) ? pos : neg;
        double a  = fabs(deg);
        int    d  = (int)a;
        double mf = (a - d) * 60.0;
        int    mi = (int)mf;
        double se = (mf - mi) * 60.0;
        if (se >= 59.995) { se = 0.0; if (++mi == 60) { mi = 0; d++; } }
        swprintf(out, cap, L"%3d° %02d' %05.2f\" %s", d, mi, se, hemi);
    }

    // DWrite will not report a width without a layout object.
    float TextWidth(const wchar_t* s, IDWriteTextFormat* f) {
        if (!m_dwrite || !f || !s) return 0.0f;
        IDWriteTextLayout* tl = nullptr;
        if (FAILED(m_dwrite->CreateTextLayout(s, (UINT32)wcslen(s), f,
                                              8192.0f, 256.0f, &tl)) || !tl)
            return 0.0f;
        DWRITE_TEXT_METRICS tm = {};
        float w = SUCCEEDED(tl->GetMetrics(&tm))
                    ? tm.widthIncludingTrailingWhitespace : 0.0f;
        tl->Release();
        return w;
    }

    void DrawCompassLabel(const wchar_t* text, float x, float y) {
        if (!m_labelFormat) return;
        ID2D1SolidColorBrush* b = nullptr;
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT_DIM), &b);   // 132.3b: a legend
        if (b) {
            D2D1_RECT_F r = D2D1::RectF(x-10, y, x+10, y+14);
            m_labelFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_rt->DrawText(text, (UINT32)wcslen(text), m_labelFormat, r, b);
            b->Release();
        }
    }

    // 176.6: while the map draws, labels are queued (prio: 0 planets and the
    // Moon, 1 deep sky and stars, 2 NEOs, 3 satellites, 4 model outliers)
    // and FlushLabels places them; outside Draw they are drawn at once.
    void DrawObjectLabel(const char* name, float x, float y, float r, float g, float b,
                         float a = 0.85f, int prio = 1) {
        if (!m_labelFormat) return;
        if (m_queueLabels) {
            m_labelQ.push_back({name, x, y, r, g, b, a, prio, (int)m_labelQ.size()});
            return;
        }
        DrawLabelNow(name, x, y, r, g, b, a);
    }

    void FlushLabels() {
        m_queueLabels = false;
        // Phase 213.0: each label is moved to a clear spot near its mark
        // before any is dropped (sky/SkyScene.h PlaceLabels), and none is
        // put under the site block, the legend, the launch card, the Sun's
        // and Moon's names or the status lines.
        std::vector<raduk::sky::scene::Label> in;
        in.reserve(m_labelQ.size());
        for (const auto& q : m_labelQ) in.push_back({ q.text, q.x, q.y, { q.r, q.g, q.b, q.a }, q.prio });
        const auto placed = raduk::sky::scene::PlaceLabels(in, (std::max)(12.0f, m_fontPx),
                                                           (float)m_w, (float)m_h, m_keepOut);
        const float fp = (std::max)(12.0f, m_fontPx);
        for (const auto& p : placed) {
            const auto& q = m_labelQ[p.idx];
            float x0, y0, x1, y1;
            if (m_rt && raduk::sky::scene::LeaderLine(in[p.idx], p, fp, x0, y0, x1, y1)) {
                ID2D1SolidColorBrush* lb = nullptr;
                m_rt->CreateSolidColorBrush(Theme::NVf(D2D1::ColorF(q.r, q.g, q.b, q.a * 0.45f)), &lb);
                if (lb) { m_rt->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x1, y1), lb, 1.0f); lb->Release(); }
            }
            DrawLabelNow(q.text.c_str(), p.x, p.y, q.r, q.g, q.b, q.a);
        }
        m_labelQ.clear();
    }

    // An estimate, not a text layout: Barlow Condensed averages about
    // 0.45 of its size per character, and a layout per label per frame
    // is not worth it for a yes/no on overlap.
    D2D1_RECT_F LabelRect(const std::string& text, float x, float y) const {
        int chars = 0;
        for (unsigned char c : text) if ((c & 0xC0) != 0x80) ++chars;   // UTF-8 code points
        const float w = chars * m_fontPx * 0.45f + 2.0f;
        return D2D1::RectF(x, y, x + w, y + m_fontPx * 1.05f);
    }

    void DrawLabelNow(const char* name, float x, float y, float r, float g, float b, float a) {
        if (!m_labelFormat) return;
        wchar_t wname[64]; MultiByteToWideChar(CP_UTF8, 0, name, -1, wname, 64);
        ID2D1SolidColorBrush* br = nullptr;
        m_rt->CreateSolidColorBrush(Theme::NVf(D2D1::ColorF(r, g, b, a)), &br);
        if (br) {
            // Phase 128: 220, not 80. An NEO's label, "2026 VW2  20.5",
            // wrapped onto a second line on a large map and ran into the
            // next one; short labels are drawn exactly as before.
            D2D1_RECT_F rect = D2D1::RectF(x, y, x+220, y+12);
            m_labelFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            m_rt->DrawText(wname, (UINT32)wcslen(wname), m_labelFormat, rect, br);
            br->Release();
        }
    }

    void DrawConfirmPopup() {
        if (!m_rt || !m_confirmActive) return;
        // Phase 57 (review G5): draw from the SNAPSHOT taken at click time —
        // m_objects is rebuilt by the 30s timer / zoom / pan while the popup
        // is open, so an index could point at a different (or out-of-range)
        // object by the time the user confirms the slew.
        const auto& obj = m_confirmObj;
        bool belowHorizon = obj.altDeg < 15.0f;

        // Popup dims
        // Phase 128: an NEO can be followed while low -- FOLLOW waits for
        // its window -- so its popup keeps the button.
        // Phase 131: a satellite is gone from that spot in seconds, so it
        // is never SLEWed to; FOLLOW flies its next pass from the pass
        // list, which waits for the window like an NEO's FOLLOW does.
        const bool isSat = obj.type == "SAT";
        const bool isNeo = obj.type == "NEO";
        if (isSat) belowHorizon = true;
        const bool hasButton = !belowHorizon || isNeo || isSat;
        const float PW = 200, PH = hasButton ? 76 : 56;
        // Anchor near the object, keep on screen
        float px = m_confirmPx + 14;
        float py = m_confirmPy - PH / 2;
        if (px + PW > m_w - 4) px = m_confirmPx - PW - 8;
        if (py < 4)              py = 4;
        if (py + PH > m_h - 22) py = m_h - 22 - PH;
        D2D1_RECT_F popR = D2D1::RectF(px, py, px+PW, py+PH);

        // Background + border
        ID2D1SolidColorBrush *bgBr = nullptr, *borderBr = nullptr,
                             *titleBr = nullptr, *altBr = nullptr,
                             *slewBr = nullptr, *cancelBr = nullptr;
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::PANEL, 0.97f), &bgBr);
        m_rt->CreateSolidColorBrush(
            (belowHorizon && !isSat) ? Theme::Color(Theme::RED, 0.9f)
                         : Theme::Color(Theme::BORDER),
            &borderBr);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT),  &titleBr);
        m_rt->CreateSolidColorBrush(
            (belowHorizon && !isSat) ? Theme::Color(Theme::RED)
                         : Theme::Color(Theme::TEXT_DIM),
            &altBr);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::GREEN),  &slewBr);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT_DIM),  &cancelBr);   // cancelling is not a fault

        if (bgBr)     m_rt->FillRectangle(popR, bgBr);
        if (borderBr) m_rt->DrawRectangle(popR, borderBr, 1.5f);

        if (m_labelFormat && titleBr) {
            // Object name
            wchar_t wname[64]; MultiByteToWideChar(CP_UTF8, 0, obj.name.c_str(), -1, wname, 64);
            D2D1_RECT_F nr = D2D1::RectF(px+6, py+5, px+PW-6, py+21);
            m_labelFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            m_rt->DrawText(wname, (UINT32)wcslen(wname), m_labelFormat, nr, titleBr);

            // Altitude / horizon warning
            if (altBr) {
                wchar_t altStr[64];
                if (obj.type == "NEO")
                    swprintf(altStr, 64, L"mag %.1f  %.2f°/h  %.3f au  Alt %.0f°",
                             obj.mag, obj.rate, obj.distAu, obj.altDeg);
                else if (isSat)
                    swprintf(altStr, 64, L"%s%s  %.0f km  Alt %.0f°",
                             obj.rocket ? L"rocket body, " : L"",
                             obj.lit ? L"visible" : L"not visible", obj.rangeKm, obj.altDeg);
                else if (belowHorizon)
                    swprintf(altStr, 64, L"BELOW HORIZON (Alt %.0f°)", obj.altDeg);
                else
                    swprintf(altStr, 64, L"Alt %.0f°  Az %.0f°", obj.altDeg, obj.azDeg);
                D2D1_RECT_F ar = D2D1::RectF(px+6, py+22, px+PW-6, py+36);
                m_rt->DrawText(altStr, (UINT32)wcslen(altStr), m_labelFormat, ar, altBr);
            }

            // Buttons
            if (hasButton && slewBr) {
                // ✓ SLEW button (FOLLOW for an NEO or a satellite: it
                // waits for its window)
                m_btnSlewRect = D2D1::RectF(px+6, py+40, px+PW/2-4, py+PH-6);
                ID2D1SolidColorBrush* slewBg = nullptr;
                m_rt->CreateSolidColorBrush(Theme::Color(Theme::GREEN, 0.18f), &slewBg);
                if (slewBg) { m_rt->FillRectangle(m_btnSlewRect, slewBg); slewBg->Release(); }
                m_rt->DrawRectangle(m_btnSlewRect, slewBr, 1.0f);
                D2D1_RECT_F st = D2D1::RectF(m_btnSlewRect.left+2, m_btnSlewRect.top+2,
                                              m_btnSlewRect.right-2, m_btnSlewRect.bottom-2);
                m_labelFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                if (isNeo || isSat) m_rt->DrawText(L"\u2713 FOLLOW", 8, m_labelFormat, st, slewBr);
                else       m_rt->DrawText(L"\u2713 SLEW", 7, m_labelFormat, st, slewBr);
            } else {
                m_btnSlewRect = {};  // disabled
            }

            // ✗ CANCEL button
            if (cancelBr) {
                // Beside the button when there is one. A low NEO used to
                // put CANCEL on top of FOLLOW here.
                float cancelLeft = hasButton ? px+PW/2+4 : px+6;
                m_btnCancelRect = D2D1::RectF(cancelLeft, py+40, px+PW-6, py+PH-6);
                ID2D1SolidColorBrush* cancelBg = nullptr;
                m_rt->CreateSolidColorBrush(Theme::Color(Theme::BORDER, 0.9f), &cancelBg);
                if (cancelBg) { m_rt->FillRectangle(m_btnCancelRect, cancelBg); cancelBg->Release(); }
                m_rt->DrawRectangle(m_btnCancelRect, cancelBr, 1.0f);
                D2D1_RECT_F ct = D2D1::RectF(m_btnCancelRect.left+2, m_btnCancelRect.top+2,
                                              m_btnCancelRect.right-2, m_btnCancelRect.bottom-2);
                m_labelFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                m_rt->DrawText(L"\u2716 CANCEL", 9, m_labelFormat, ct, cancelBr);
            }
        }

        auto rel = [](ID2D1SolidColorBrush* b) { if (b) b->Release(); };
        rel(bgBr); rel(borderBr); rel(titleBr); rel(altBr);
        rel(slewBr); rel(cancelBr);
    }

    void DrawTooltip(const wchar_t* text, float ox, float oy) {
        if (!m_statusFormat) return;
        float tx = ox + 14, ty = oy - 20;
        // Keep on screen
        if (tx + 150 > m_w) tx = ox - 155;
        if (ty < 0)          ty = oy + 14;
        D2D1_RECT_F tr = D2D1::RectF(tx-4, ty-2, tx+155, ty+14);

        ID2D1SolidColorBrush* bg = nullptr, *fg = nullptr;
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::PANEL, 0.95f), &bg);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT, 0.95f), &fg);
        if (bg) { m_rt->FillRectangle(tr, bg); bg->Release(); }
        if (fg) {
            m_statusFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            m_rt->DrawText(text, (UINT32)wcslen(text), m_statusFormat,
                           D2D1::RectF(tx, ty, tx+150, ty+14), fg);
            fg->Release();
        }
    }

    // 176.6: the model layer is up when asked for, or for a minute after a
    // new point.
    bool ModelLayerVisible() const {
        return !m_modelPts.empty() && (m_modelShown || GetTickCount64() < m_modelPulseUntil);
    }
    double ModelRms() const {
        if (m_modelPts.empty()) return 0.0;
        double s2 = 0;
        for (const auto& p : m_modelPts) s2 += p.residArcmin * p.residArcmin;
        return std::sqrt(s2 / m_modelPts.size());
    }
    // Worth a label: over twice the rms, and over half an arcminute so a
    // tight model does not label its noise.
    static bool ModelOutlier(double resid, double rms) { return resid > 2.0 * rms && resid > 0.5; }
    int ModelHit(float mx, float my) const {
        if (!ModelLayerVisible()) return -1;
        for (size_t i = 0; i < m_modelPts.size(); ++i) {
            const auto& p = m_modelPts[i];
            if (p.alt < -5.0) continue;
            float px, py;
            AltAzToXY(p.alt, p.az, px, py);
            const float dx = px - mx, dy = py - my;
            if (dx * dx + dy * dy <= 64.0f) return (int)i;
        }
        return -1;
    }

    // Phase 181.3: the tip for a point on the map, in map coordinates.
    const char* TipKeyAt(float mx, float my) const {
        if (m_dragging || m_confirmActive) return nullptr;
        const int idx = HitTest(mx, my);
        if (idx >= 0) {
            const std::string& t = m_objects[idx].type;
            if (t == "Planet")  return Tooltips::TipKey("sky.planet");
            if (t == "Moon")    return Tooltips::TipKey("sky.moon");
            if (t == "Sun")     return Tooltips::TipKey("sky.sun");
            if (t == "Star")    return Tooltips::TipKey("sky.star");
            if (t == "SAT")     return Tooltips::TipKey("sky.satellite");
            if (t == "NEO")     return Tooltips::TipKey("sky.jpl");
            return Tooltips::TipKey("sky.deep_sky");
        }
        auto within = [&](double alt, double az, float r) {   // not "near": a windows.h macro
            float px, py;
            AltAzToXY(alt, az, px, py);
            const float dx = px - mx, dy = py - my;
            return dx * dx + dy * dy <= r * r;
        };
        if (m_mountValid) {
            double alt, az;
            RADecToAltAz(m_mountRA, m_mountDec, LST(), OBS_LAT, alt, az);
            if (alt > -5.0 && within(alt, az, 14.0f)) return Tooltips::TipKey("sky.mount");
        }
        if (ModelHit(mx, my) >= 0) return Tooltips::TipKey("sky.model_point");
        return Tooltips::TipKey("sky.map");
    }

    // The object last picked on the map (a click or a right-click on it),
    // where it is now. Zoom centres on it (the owner, 2026-11-29). Cleared
    // by a click or right-click on empty sky.
    bool FocusAltAz(float& alt, float& az) const {
        if (!m_focusValid) return false;
        double a = 0, z = 0;
        RADecToAltAz(m_focusRA, m_focusDec, LST(), OBS_LAT, a, z);
        if (a < -5.0) return false;   // set since it was picked: zoom on the mouse instead
        alt = (float)a; az = (float)z;
        return true;
    }
    void SetZoomTarget(const MapObject& o) { m_focusValid = true; m_focusRA = o.ra; m_focusDec = o.dec; }

    // ── Hit testing — find object nearest to click ─────────────
    int HitTest(float mx, float my) const {
        float bestDist = 18.0f; // pixels, click radius
        int   bestIdx  = -1;
        for (int i = 0; i < (int)m_objects.size(); i++) {
            const auto& o = m_objects[i];
            // Phase 130: satellites sweep across everything, so one in
            // shadow never takes a click, and a lit one only wins when
            // nothing fixed is as close.
            if (o.type == "SAT" && !o.lit) continue;
            float dx = o.px - mx, dy = o.py - my;
            float d  = sqrtf(dx*dx + dy*dy) + (o.type == "SAT" ? 8.0f : 0.0f);
            if (d < bestDist) { bestDist = d; bestIdx = i; }
        }
        return bestIdx;
    }

    // ── D2D lifecycle ──────────────────────────────────────────
    bool InitD2D() {
        ID2D1Factory* factory = nullptr;
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory)))
            return false;

        RECT rc; GetClientRect(m_hwnd, &rc);
        m_w = rc.right; m_h = rc.bottom - m_chrome.CaptionHeight();

        HRESULT hr = factory->CreateHwndRenderTarget(
            D2D1::RenderTargetProperties(),
            D2D1::HwndRenderTargetProperties(m_hwnd,
                D2D1::SizeU(rc.right, rc.bottom)),
            &m_rt);
        factory->Release();
        if (FAILED(hr)) return false;

        IDWriteFactory* dw = nullptr;
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory), (IUnknown**)&dw);
        if (dw) {
            m_dwrite = dw;          // kept: the formats are rebuilt on resize
            MakeFonts();
        }
        return true;
    }

    // ── Fonts sized from the window ───────────────────────────
    //
    // They used to be created once at 14/11/15px and never touched
    // again, so the map could fill a 1920x1080 screen and still letter
    // its stars at the size it used in a 600px window. More sky at the
    // same unreadable label size is not what "larger" was asking for.
    //
    // Off HEIGHT: the map is a projection, so width buys sky rather
    // than text, and it is the height that says how far away the
    // reader is.
    void MakeFonts() {
        if (!m_dwrite) return;
        const float px = (std::max)(12.0f,
                         (std::min)(30.0f, (float)m_h / 44.0f));
        if (m_labelFormat && px == m_fontPx) return;
        m_fontPx = px;

        if (m_labelFormat)  { m_labelFormat->Release();  m_labelFormat  = nullptr; }
        if (m_statusFormat) { m_statusFormat->Release(); m_statusFormat = nullptr; }
        if (m_titleFormat)  { m_titleFormat->Release();  m_titleFormat  = nullptr; }
        if (m_siteFormat)   { m_siteFormat->Release();   m_siteFormat   = nullptr; }

        m_dwrite->CreateTextFormat(raduk::gui::Fonts::FamilyFor(L"Barlow Condensed"), raduk::gui::Fonts::CollectionFor(L"Barlow Condensed"),
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, px, L"en-us", &m_labelFormat);
        // The status line stays the smallest of the three: it is read
        // once, not scanned, and at full size it competes with the sky.
        m_dwrite->CreateTextFormat(raduk::gui::Fonts::FamilyFor(L"Space Mono"), raduk::gui::Fonts::CollectionFor(L"Space Mono"),
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, px * 0.8f, L"en-us", &m_statusFormat);
        m_dwrite->CreateTextFormat(raduk::gui::Fonts::FamilyFor(L"Barlow Condensed"), raduk::gui::Fonts::CollectionFor(L"Barlow Condensed"),
            DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, px * 1.08f, L"en-us", &m_titleFormat);
        // The site block is monospace and near full size: it is a column
        // of digits to be read off and typed in somewhere else, which is
        // the one thing on this window that wants figures lining up.
        m_dwrite->CreateTextFormat(raduk::gui::Fonts::FamilyFor(L"Space Mono"), raduk::gui::Fonts::CollectionFor(L"Space Mono"),
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, px * 0.95f, L"en-us", &m_siteFormat);
    }

    void ReleaseD2D() {
        m_scene2d.Release();   // 213.0: its brushes and geometries belong to this target
        ReleaseGlobes();
        if (m_labelFormat)  { m_labelFormat->Release();  m_labelFormat  = nullptr; }
        if (m_statusFormat) { m_statusFormat->Release(); m_statusFormat = nullptr; }
        if (m_titleFormat)  { m_titleFormat->Release();  m_titleFormat  = nullptr; }
        if (m_siteFormat)   { m_siteFormat->Release();   m_siteFormat   = nullptr; }
        if (m_rt)           { m_rt->Release();           m_rt           = nullptr; }
        // Released last: MakeFonts() creates the formats through it
        // and must never see it null while they are being rebuilt.
        if (m_dwrite)       { m_dwrite->Release();       m_dwrite       = nullptr; }
        m_fontPx = 0.0f;
    }

    void OnResize(int w, int h) {
        // m_h is what there is to draw in: the target spans the bar too.
        m_w = w; m_h = h - m_chrome.CaptionHeight();
        if (m_rt) m_rt->Resize(D2D1::SizeU(w, h));
        MakeFonts();
        BuildObjectList();
        Redraw();
    }

    // ── Window proc ────────────────────────────────────────────
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        SkyMapWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCT*>(lParam);
            self = static_cast<SkyMapWindow*>(cs->lpCreateParams);
            SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)self);
            self->m_hwnd = hwnd;
        } else {
            self = reinterpret_cast<SkyMapWindow*>(
                       GetWindowLongPtr(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

        LRESULT chromeResult = 0;
        if (self->m_chrome.Filter(hwnd, msg, wParam, lParam, chromeResult))
            return chromeResult;

        switch (msg) {
            case WM_PAINT: {
                PAINTSTRUCT ps;
                BeginPaint(hwnd, &ps);
                self->Draw();
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_SIZE:
                self->OnResize(LOWORD(lParam), HIWORD(lParam));
                return 0;

            // ── Claiming F11 ──────────────────────────────────
            //
            // This handler has been dead since Phase 60. RouteThreadKey
            // intercepts every key message in the thread before
            // dispatch so the app's hotkeys work from any window --
            // right, and deliberate -- but it also means F11 pressed
            // with the map focused went to the MAIN window's fullscreen
            // toggle and this case never ran. It was verified with
            // SendMessage at the time, which bypasses the pump, so the
            // test passed and the feature did not work.
            //
            // The escape hatch is the one edit boxes already use:
            // answer WM_GETDLGCODE for the key we own, and only that
            // key, so every other hotkey still reaches the main window
            // from here.
            //
            // Escape is NOT claimed. It is the emergency stop and must
            // reach the mount from every window; the branch below that
            // used it to leave fullscreen is gone, since F11 toggles
            // both ways and hiding the map is what M is for.
            case WM_GETDLGCODE:
                if (lParam && wParam == VK_F11) return DLGC_WANTMESSAGE;
                return 0;

            case WM_KEYDOWN:
                if (wParam == VK_F11) { self->ToggleFullscreen(); return 0; }
                break;

            case WM_TIMER:
                // 176.6: the minute after a new model point is up.
                if (wParam == kModelPulseTimer) {
                    KillTimer(hwnd, kModelPulseTimer);
                    self->Redraw();
                    return 0;
                }
                // Rebuild object positions every 30s
                self->m_catalog.UpdatePlanets();
                self->BuildObjectList();
                self->Redraw();
                return 0;

            case WM_MOUSEWHEEL: {
                // The owner, 2026-11-29: zoom on what is targeted, not on the
                // middle of the map. The first zoom in from the all-sky view
                // used to skip re-centring (it ran only when already zoomed),
                // so every zoom started on the zenith. Now: the object last
                // picked on the map, if there is one, is put in the middle;
                // otherwise the point under the mouse stays under it.
                // WM_MOUSEWHEEL carries screen coordinates.
                POINT pt = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
                ScreenToClient(hwnd, &pt);
                pt.y -= self->m_chrome.CaptionHeight();
                const float mxc = (float)pt.x, myc = (float)pt.y;
                const int   delta = GET_WHEEL_DELTA_WPARAM(wParam);

                // What is being zoomed on, found at the zoom we are leaving.
                float fAlt = 90.0f, fAz = 0.0f;
                const bool onTarget = self->FocusAltAz(fAlt, fAz);
                if (!onTarget) self->XYToAltAz(mxc, myc, fAlt, fAz);

                const float oldZoom = self->m_zoom;
                const float factor  = (delta > 0) ? 1.25f : 0.8f;
                self->m_zoom = std::max(1.0f, std::min(32.0f, self->m_zoom * factor));

                if (self->m_zoom <= 1.0f) {
                    // All the way out: the all-sky view is always zenith-centred.
                    self->m_centerAlt = 90.0f;
                    self->m_centerAz  =  0.0f;
                } else if (self->m_zoom != oldZoom) {
                    float offX = 0.0f, offY = 0.0f;   // where the focus should sit, from the middle
                    float gcx, gcy, R;
                    self->MapGeom(gcx, gcy, R);
                    if (!onTarget) {
                        offX = mxc - gcx;
                        offY = myc - gcy;
                    }
                    const float scale = R / self->FOVDeg();                // pixels per degree, new zoom
                    const float cosA  = cosf(fAlt * (float)M_PI / 180.0f);
                    const float dAlt  = -offY / scale;
                    const float dAz   = cosA > 0.01f ? offX / (scale * cosA) : 0.0f;
                    self->m_centerAlt = std::max(0.0f, std::min(90.0f, fAlt - dAlt));
                    self->m_centerAz  = fAz - dAz;
                    while (self->m_centerAz >= 360.0f) self->m_centerAz -= 360.0f;
                    while (self->m_centerAz <    0.0f) self->m_centerAz += 360.0f;
                }

                self->BuildObjectList();
                self->Redraw();
                return 0;
            }
            case WM_RBUTTONDOWN: {
                float mx = (float)LOWORD(lParam);
                float my = (float)HIWORD(lParam) - (float)self->m_chrome.CaptionHeight();
                // Dismiss any confirm popup first
                self->m_confirmActive = false;
                // Check if right-click landed on an object
                int idx = self->HitTest(mx, my);
                if (idx >= 0) self->SetZoomTarget(self->m_objects[idx]);   // zoom centres on it
                else          self->m_focusValid = false;
                if (idx >= 0 && self->m_onInfo) {
                    // Fire info callback — caller shows ObjectInfoPanel
                    const auto& obj = self->m_objects[idx];
                    self->m_onInfo(obj.name,
                                   obj.altDeg, obj.azDeg,
                                   obj.mag);
                } else {
                    // Empty space — reset zoom to full sky
                    self->m_zoom      = 1.0f;
                    self->m_centerAlt = 90.0f;
                    self->m_centerAz  =  0.0f;
                    self->BuildObjectList();
                    self->Redraw();
                }
                return 0;
            }
            case WM_MOUSEMOVE: {
                float mx = (float)LOWORD(lParam);
                float my = (float)HIWORD(lParam) - (float)self->m_chrome.CaptionHeight();

                if (self->m_dragging) {
                    // Pan: move centre so drag-start point follows mouse
                    float fov   = self->FOVDeg();
                    float cx, cy, R;
                    self->MapGeom(cx, cy, R);
                    float scale = R / fov;
                    float dx = mx - self->m_dragStartX;
                    float dy = my - self->m_dragStartY;
                    float cosAlt = cosf(self->m_dragStartAlt * (float)M_PI / 180.0f);
                    float dAlt =  dy / scale;
                    float dAz  = cosAlt > 0.01f ? -dx / (scale * cosAlt) : 0.0f;
                    self->m_centerAlt = std::max(0.0f,
                        std::min(90.0f, self->m_dragStartAlt + dAlt));
                    self->m_centerAz  = self->m_dragStartAz + dAz;
                    while (self->m_centerAz >= 360.0f) self->m_centerAz -= 360.0f;
                    while (self->m_centerAz <    0.0f) self->m_centerAz += 360.0f;
                    self->Redraw();
                    return 0;
                }

                int idx = self->HitTest(mx, my);
                if (idx != self->m_hoverIdx) {
                    self->m_hoverIdx = idx;
                    self->Redraw();
                    SetCursor(LoadCursor(nullptr, idx >= 0 ? IDC_HAND : IDC_CROSS));
                }
                const int mi = idx < 0 ? self->ModelHit(mx, my) : -1;   // 176.6
                if (mi != self->m_hoverModel) { self->m_hoverModel = mi; self->Redraw(); }
                // 213.0: aircraft, the Roadster and launches answer a hover,
                // never a click: none of them is a GoTo.
                const std::wstring ex = idx < 0 && mi < 0 ? self->ExtraTipAt(mx, my) : std::wstring();
                if (ex != self->m_hoverExtra) { self->m_hoverExtra = ex; self->Redraw(); }
                return 0;
            }
            case WM_LBUTTONDOWN: {
                float mx = (float)LOWORD(lParam);
                float my = (float)HIWORD(lParam) - (float)self->m_chrome.CaptionHeight();

                // If popup is showing, check button hits first
                if (self->m_confirmActive) {
                    auto hit = [](float x, float y, const D2D1_RECT_F& r) {
                        return x >= r.left && x <= r.right
                            && y >= r.top  && y <= r.bottom;
                    };
                    if (hit(mx, my, self->m_btnSlewRect)) {
                        // ✓ SLEW confirmed — slew to the object SNAPSHOTTED at
                        // click time (review G5: the live list may have been
                        // rebuilt under the popup)
                        const auto obj = self->m_confirmObj;
                        if (obj.type == "SAT") {
                            if (self->m_onSatFollow) self->m_onSatFollow(obj.name);
                            self->m_confirmActive = false;
                            self->Redraw();
                            return 0;
                        }
                        if (obj.type == "NEO") {
                            if (self->m_onFollow) self->m_onFollow(obj.target, obj.name);
                            self->m_confirmActive = false;
                            self->Redraw();
                            return 0;
                        }
                        printf("[SkyMap] GoTo confirmed: %s  RA=%.4fh Dec=%.4f°\n",
                               obj.name.c_str(), obj.ra, obj.dec);
                        if (self->m_onGoTo)
                            self->m_onGoTo(obj.ra, obj.dec, obj.name);
                        self->m_confirmActive = false;
                        self->Redraw();
                        return 0;
                    }
                    // ✗ CANCEL or click outside — dismiss popup
                    self->m_confirmActive = false;
                    self->Redraw();
                    return 0;
                }

                // No popup — first click: show confirmation
                int idx = self->HitTest(mx, my);
                if (idx >= 0) {
                    self->m_confirmObj    = self->m_objects[idx];
                    self->SetZoomTarget(self->m_objects[idx]);   // zoom centres on it
                    self->m_confirmActive = true;
                    self->m_confirmPx  = mx;
                    self->m_confirmPy  = my;
                    self->Redraw();
                } else {
                    self->m_focusValid = false;   // empty sky: zoom follows the mouse again
                    if (self->m_zoom > 1.0f) {
                        // Start drag pan (only when zoomed, no object hit)
                        self->m_dragging = true;
                        self->m_dragStartX   = mx;
                        self->m_dragStartY   = my;
                        self->m_dragStartAlt = self->m_centerAlt;
                        self->m_dragStartAz  = self->m_centerAz;
                        SetCapture(hwnd);
                    }
                }
                return 0;
            }
            case WM_LBUTTONUP: {
                if (self->m_dragging) {
                    self->m_dragging = false;
                    ReleaseCapture();
                    self->BuildObjectList();
                    self->Redraw();
                }
                return 0;
            }
            case WM_CLOSE:
                ShowWindow(hwnd, SW_HIDE);
                return 0;

            case WM_DESTROY:
                self->ReleaseD2D();
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    // ── Members ────────────────────────────────────────────────
    HWND   m_hwnd  = nullptr;
    bool            m_fullscreen = false;
    WINDOWPLACEMENT m_savedPlacement = {};
    RECT            m_windowedRect = {};   // screen rect before going full screen
    bool   m_followMount = false;
    int    m_w     = 600;
    int    m_h     = 600;

    // D2D
    WindowChrome m_chrome;
    ID2D1HwndRenderTarget* m_rt           = nullptr;
    IDWriteFactory*        m_dwrite       = nullptr;
    float                  m_fontPx       = 0.0f;
    IDWriteTextFormat*     m_labelFormat  = nullptr;
    IDWriteTextFormat*     m_statusFormat = nullptr;
    IDWriteTextFormat*     m_titleFormat  = nullptr;  // bold, larger — Sun/Moon/bright planets
    IDWriteTextFormat*     m_siteFormat   = nullptr;  // monospace — the site block's digits

    // Sky data
    raduk::sky::SkyObjectCatalog m_catalog;
    std::vector<MapObject>       m_objects;

    // Mount
    raduk::core::IMount* m_mount     = nullptr;
    double               m_mountRA   = 0.0;
    std::function<void(double&, double&)> m_mountCorrect;      // 176.4
    std::vector<ModelPointView>           m_modelPts;          // 176.4
    std::string                           m_modelSummary;      // 176.4
    bool                                  m_modelShown = false;  // 176.6: Ctrl+M
    ULONGLONG                             m_modelPulseUntil = 0; // 176.6
    int                                   m_hoverModel = -1;     // 176.6
    static constexpr UINT_PTR  kModelPulseTimer = 2;
    static constexpr ULONGLONG kModelPulseMs    = 60000;
    // 176.6: labels are queued while the map draws and placed at the end,
    // most important first; one that would overlap a placed label is
    // dropped. Lower prio wins.
    struct QueuedLabel { std::string text; float x, y, r, g, b, a; int prio; int seq; };
    std::vector<QueuedLabel>              m_labelQ;
    bool                                  m_queueLabels = false;
    double               m_mountDec  = 0.0;
    bool                 m_mountValid = false;

    // Interaction
    int m_hoverIdx    = -1;
    Tooltips m_tips;   // phase 181.3

    // Click-to-confirm popup state (Phase 6.5.1)
    bool        m_confirmActive = false; // popup visible
    MapObject   m_confirmObj;         // snapshot at click time (review G5)
    bool        m_focusValid = false; // the zoom's target (2026-11-29)
    double      m_focusRA = 0, m_focusDec = 0;
    float       m_confirmPx   = 0;    // popup anchor screen coords
    float       m_confirmPy   = 0;
    D2D1_RECT_F m_btnSlewRect   = {};
    D2D1_RECT_F m_btnCancelRect = {};

    // Rate limiting for Tick() redraws — max once per second
    std::chrono::steady_clock::time_point m_lastTickRedraw{};

    // ── Zoom / pan state ───────────────────────────────────────
    // m_zoom: 1.0 = full sky, higher = zoomed in
    // m_centerAz/Alt: centre of the zoomed view in degrees
    // At zoom=1: centre is zenith (alt=90, az=0)
    float  m_zoom      = 1.0f;
    float  m_centerAlt = 90.0f; // degrees — zenith by default
    float  m_centerAz  =  0.0f; // degrees
    bool   m_dragging  = false;
    float  m_dragStartX = 0, m_dragStartY = 0;
    float  m_dragStartAlt = 90.0f, m_dragStartAz = 0.0f;

    // Mag limit by zoom level — reveals more objects as you zoom in
    float MagLimit() const {
        // zoom 1.0 = 4.5 (planets + bright Messier only in overview)
        // zoom 3.0 = 5.5 (more Messier + brightest stars)
        // zoom 6.0 = 6.5 (all naked-eye stars)
        // zoom 12.0+ = 8.0 (faint Messier, all stars to limit)
        if (m_zoom < 2.0f)  return 4.5f;
        if (m_zoom < 4.0f)  return 5.5f;
        if (m_zoom < 8.0f)  return 6.5f;
        return 8.5f;
    }

    // Field of view in degrees at current zoom
    float FOVDeg() const { return 90.0f / m_zoom; }

    // Callback
    std::function<void(double, double, const std::string&)> m_onGoTo;
    std::function<void(const std::string&, const std::string&)> m_onFollow;
    std::vector<NeoMark> m_neos;
    int   m_neoFetched = 0;
    float m_neoMagLimit = 16.0f;
    std::vector<SatMark> m_sats;
    std::function<void(const std::string&)> m_onSatFollow;

    // Phase 213.0
    SkySceneD2D                     m_scene2d;
    std::vector<PlaneMark>          m_planes;
    raduk::sky::PlaneTrails         m_trails;
    bool                            m_flightsOn = false;
    std::string                     m_flightCredit;
    std::string                     m_dataAges;        // 223.0
    bool                            m_dataAgesStale = false;
    RoadsterMark                    m_roadster;
    std::vector<LaunchMarkIn>       m_launchMarks;
    raduk::sky::scene::LaunchCard   m_launchCard;
    bool                            m_showcase = false;
    bool                            m_recording = false;
    double                          m_lastDrawMs = 0, m_drawSumMs = 0, m_drawMaxMs = 0;
    int                             m_drawN = 0;
    // Where the last draw put each hoverable extra, and its tip.
    struct ExtraHit { float x, y; std::wstring tip; };
    std::vector<ExtraHit>           m_extraHits;
    std::vector<raduk::sky::scene::Box> m_keepOut;   // where labels may not go, this frame
    std::vector<raduk::sky::scene::Item> m_topItems; // the compass letters, drawn last
    std::map<raduk::sky::globe::Key, GlobeEntry> m_globes;
    bool                            m_sunValid = false;
    float                           m_sunPx = 0, m_sunPy = 0;
    raduk::sky::scene::Box          m_siteBox;
    std::wstring                    m_hoverExtra;
    float                           m_hoverExtraX = 0, m_hoverExtraY = 0;
    std::function<void(const std::string&, float, float, float)> m_onInfo;
};

} // namespace raduk::gui
