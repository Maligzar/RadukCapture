#pragma once
// ============================================================
// GoToPanel.h — Phase 6: GoTo tab replacing CPWI
//
// A Win32 child window that provides:
//  - Object catalog list (planets + Messier, sorted by altitude)
//  - Search box for quick object lookup
//  - GoTo button → NexStar 'r' command
//  - Plate Solve button → ASTAP → sync to solved position
//  - Slew status display
//  - Alignment point counter
//
// Rendered as a Win32 HWND (GDI) — no D2D needed for this tab.
// Attaches alongside the ControlPanel.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <string>
#include <vector>
#include <functional>
#include <cstdio>
#include <cmath>
#include <mutex>
#include <atomic>
#include <algorithm>
#include <ctime>

#include "../sky/SkyObject.h"
#include "../sky/ASTAPSolver.h"
#include "../sky/PlateScaleCheck.h"
#include "../sky/PushTo.h"
#include "../sky/SolveFrame.h"   // phase 209.0
#include "../sky/MosaicPlan.h"
#include "../sky/MosaicRunner.h"
#include "../core/SatDesk.h"
#include "../core/TransitDesk.h"    // phase 190.1
#include "../core/NightPlan.h"          // phase 163
#include "../app/NightPlanController.h" // phase 163
#include <chrono>
#include "../sky/PointingModel.h"
#include "../core/IMount.h"
#include "../core/SlewWatch.h"   // phase 157.0b
#include "../core/CoreLog.h"
#include "../core/TestProbe.h"
#include "../core/FrameSlot.h"
#include "WindowChrome.h"
#include "Theme.h"
#include "FlatButton.h"
#include "Tooltips.h"   // phase 181.2
#include "../core/SkyMath.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "uxtheme.lib")

namespace raduk::gui {

class GoToPanel {
public:
    GoToPanel() = default;
    ~GoToPanel() { if (m_hwnd) DestroyWindow(m_hwnd); }

    GoToPanel(const GoToPanel&) = delete;
    GoToPanel& operator=(const GoToPanel&) = delete;

    // ── Setup ─────────────────────────────────────────────────
    void SetMount(raduk::core::IMount* mount) { m_mount = mount; }

    // Observer location for altitude sorting (set via SetLocation from RigConfig)
    void SetLocation(double lat, double lon) {
        m_lat = lat; m_lon = lon;
        RefreshSky();
    }

    // Phase 115: the catalogue is reported from the site, because the
    // Moon's position depends on where you stand by up to a degree.
    // Read fresh each time: the site can arrive after startup.
    void RefreshSky() {
        m_catalog.SetObserver(SiteObserver());
        m_catalog.UpdatePlanets();
    }

    static raduk::sky::LunarObserver SiteObserver() {
        const auto& r = raduk::core::RigConfig::Get();
        raduk::sky::LunarObserver o;
        o.latDeg = r.siteLatDeg;
        o.lonDeg = r.siteLonDeg;
        o.elevM  = r.siteElevationM;
        o.set    = r.SiteIsSet();
        return o;
    }

    // Called when GoTo is issued — main.cpp uses this to auto-load
    // the matching camera profile (e.g. GoTo Jupiter → load Jupiter profile)
    // Phase 6.6: so the pointing correction is visible. printf reaches
    // nothing in a GUI build, which is how the guide-rate warning in
    // CentroidTracker stayed invisible for its whole life.
    void SetLogCallback(std::function<void(const std::string&)> cb)
        { m_onLog = cb; }

    // Phase 190.1: the Transits tab hands main the row to arm (main runs
    // the countdown, because it owns the camera, AE and retro-record) and
    // gets back "" or why not. main reports the countdown back through
    // SetTransitState once a second. Opening a map is main's too, so a
    // scenario logs the link instead of starting a browser.
    using TransitArmFn = std::function<std::string(const raduk::core::TransitRow&)>;
    void SetTransitHandlers(TransitArmFn arm, std::function<void()> cancel,
                            std::function<void(const std::string&)> openUrl) {
        m_onTransitArm = std::move(arm);
        m_onTransitCancel = std::move(cancel);
        m_onOpenUrl = std::move(openUrl);
    }
    void SetTransitState(bool armed, const std::string& text) {
        if (armed != m_transitArmedShown && m_btnTransitArm) {
            m_transitArmedShown = armed;
            SetWindowTextW(m_btnTransitArm, armed ? L"DISARM TRANSIT" : L"ARM SELECTED TRANSIT");
        }
        m_transitRunText = text;
    }
    // The emulator's made-up transit (RADUK_EMU_TRANSIT_IN), kept at the
    // top of the list across searches.
    void AddStandInTransit(const raduk::core::TransitRow& r) {
        m_transitStandIn.push_back(r);
        PopulateTransits();
    }
    // From the camera, not a literal. Zero until one is connected.
    // Atomic because the solve callbacks read it on a worker thread.
    void SetPixelSizeUm(double um) { m_pixelUm.store(um); }

    void SetProfileAutoLoadCallback(std::function<void(const std::string&)> cb)
        { m_onProfileAutoLoad = cb; }

    // Called when GoTo completes (to trigger plate solve)
    void SetGoToCompleteCallback(std::function<void(const std::string&)> cb)
        { m_onGoToComplete = cb; }

    // Phase 182.1 (the owner, 2026-11-30): GOTO + RUNS. The session's
    // bound as the GoTo tab's RUNS row has it: rule 0 N runs, 1 for N
    // minutes, 2 until a clock time (value "HH:MM", local), 3 until the
    // sky window falls to `window` (SkyWindow as int: 2 MARGINAL, 3 POOR,
    // 4 TOO LOW). `value` is the text as typed; main.cpp parses it.
    struct RunsBound { int rule = 0; std::string value; int window = 3; bool seeing = false; };
    RunsBound GetRunsBound() const {
        RunsBound b;
        if (m_comboRunsRule) {
            const LRESULT r = SendMessageW(m_comboRunsRule, CB_GETCURSEL, 0, 0);
            b.rule = r >= 0 ? (int)r : 0;
        }
        if (m_editRunsValue) {
            wchar_t w[32] = {};
            GetWindowTextW(m_editRunsValue, w, 32);
            char a[64] = {};
            WideCharToMultiByte(CP_UTF8, 0, w, -1, a, 63, nullptr, nullptr);
            b.value = a;
        }
        if (m_comboRunsWindow) {
            const LRESULT r = SendMessageW(m_comboRunsWindow, CB_GETCURSEL, 0, 0);
            b.window = r >= 0 ? 2 + (int)r : 3;
        }
        if (m_chkRunsSeeing) b.seeing = SendMessageW(m_chkRunsSeeing, BM_GETCHECK, 0, 0) == BST_CHECKED;
        return b;
    }
    // GOTO + RUNS pressed with an object selected: the GoTo is under way,
    // and main.cpp starts PLANET LOCK and the bounded RUNS when it lands.
    void SetGoToRunsCallback(std::function<void(const std::string& target, const RunsBound&)> cb)
        { m_onGoToRuns = std::move(cb); }
    // Phase 176.0: every GoTo as it is sent, with the coordinates asked for.
    void SetGoToStartCallback(std::function<void(double raH, double decDeg, const std::string&)> cb)
        { m_onGoToStart = std::move(cb); }

    // Called when sync is performed (notify status bar etc.)
    // Phase 67 step 5: asked before a user-initiated slew. Return
    // false to abort. Lets the cord-wrap check live in main.cpp, where
    // the tracker and the window are, without GoToPanel knowing
    // anything about cables.
    void SetPreSlewCheck(std::function<bool(double,double)> cb) { m_preSlew = cb; }

    // ── Phase 97.5: mosaic execution ───────────────────────────
    //
    // The panel drives the mount; main.cpp owns the recorder, so the
    // two capture edges come back out as callbacks. Supplying them is
    // what ENABLES mosaics: without them StartMosaic refuses rather
    // than slewing eighteen times and recording nothing.
    void SetMosaicCapture(std::function<bool(int ordinal, int total)> begin,
                          std::function<void()> end) {
        m_mosaicBegin = begin;
        m_mosaicEnd   = end;
    }

    // Phase 176.2: the alt-az pointing model. SetAltAzGoTo rewrites a GoTo's
    // RA/Dec (J2000) to the command that lands on the target, and returns
    // true when it did; the RA/Dec map is then not applied. SetSyncOverride
    // is asked before every plate-solve sync: true means the app kept the
    // solve as a model point instead, and the hand control is not synced
    // (a sync changes the hand control's model under the points already
    // fitted). May be called from the solve worker thread.
    void SetAltAzGoTo(std::function<bool(double&, double&)> cb) { m_altAzGoTo = std::move(cb); }
    void SetSyncOverride(std::function<bool(double, double, const char*)> cb) { m_syncOverride = std::move(cb); }
    void SetSyncCallback(std::function<void(double,double)> cb)
        { m_onSync = cb; }

    // Phase 47b. Every successful solve, with the frame it was of,
    // so the preview can name the pixel under the cursor.
    //
    // Fired from Tick() rather than from the solver callback: the
    // solver runs on a worker and the receiver draws, which is the
    // same rule the rest of this file follows. A solve the panel
    // used for something else still goes out, because the question
    // "what is under the cursor" does not care why the frame was
    // solved.
    void SetWcsCallback(
        std::function<void(const raduk::sky::SolveResult&, int, int)> cb)
        { m_onWcs = cb; }

    // ── Lifecycle ──────────────────────────────────────────────
    bool Create(HWND parent, int x, int y, int w, int h) {
        m_parent = parent;

        WNDCLASSEXW wc = {};
        wc.cbSize       = sizeof(wc);
        wc.lpfnWndProc  = WndProc;
        wc.hInstance    = GetModuleHandle(nullptr);
        wc.hCursor      = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(Theme::NV(Theme::Rgb::PANEL));
        wc.lpszClassName = L"RadukGoToPanel";
        RegisterClassExW(&wc);

        m_hwnd = CreateWindowExW(
            WS_EX_TOOLWINDOW,
            L"RadukGoToPanel", L"GoTo",
            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX,
            x, y, w, h,
            parent, nullptr, GetModuleHandle(nullptr), this);

        if (!m_hwnd) return false;

        BuildControls(w - 20, h);
        {
            chrome::Flags cf;
            cf.minimize = false;
            cf.maximize = false;
            WindowChrome::Install(m_hwnd, cf, {});
        }
        m_catalog.UpdatePlanets();
        PopulateList("");

        ShowWindow(m_hwnd, SW_HIDE); // hidden by default
        printf("[GoToPanel] Created\n");
        return true;
    }

    // Show centered on the primary monitor — called when GOTO button pressed
    void ShowCentered() {
        if (!m_hwnd) return;
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        RECT r; GetWindowRect(m_hwnd, &r);
        int w = r.right - r.left;
        int h = r.bottom - r.top;
        int x = (sw - w) / 2;
        int y = (sh - h) / 2;
        SetWindowPos(m_hwnd, HWND_TOP, x, y, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
    }

    HWND Handle() const { return m_hwnd; }
    bool IsVisible() const { return m_hwnd && IsWindowVisible(m_hwnd); }

    void Show()  { if (m_hwnd) ShowWindow(m_hwnd, SW_SHOW); }
    void Hide()  { if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE); }
    void Toggle(){ IsVisible() ? Hide() : Show(); }

    // ── Phase 14: PlannerEntry — public so AIContextBuilder can reference it ──
    struct PlannerEntry {
        std::string name;
        std::string type;
        float       mag;
        float       altNow;     // degrees, current altitude
        float       azDeg;      // degrees, current azimuth
        float       peakAlt;    // max altitude tonight
        int         minsLeft;   // imaging minutes remaining (alt > 30°)
        std::string windowStr;  // e.g. "21:15–02:40"
        double      ra, dec;
    };

    // ── Phase 14 / Phase 50 AI integration ────────────────────
    // Returns the last-built planner list (from most recent Tonight tab visit).
    // If the list is empty (tab never opened), builds it fresh.
    // AIContextBuilder calls this to inject tonight's imaging windows into the
    // AI system prompt so it can reason about urgency and recommend targets.
    const std::vector<PlannerEntry>& GetPlannerData() {
        if (m_plannerItems.empty())
            m_plannerItems = BuildPlannerList();
        return m_plannerItems;
    }

    // Force a fresh rebuild — call before each AI query to ensure data is current.
    const std::vector<PlannerEntry>& RefreshPlannerData() {
        m_catalog.UpdatePlanets();
        m_plannerItems = BuildPlannerList();
        return m_plannerItems;
    }

    // Expose LST publicly for AI session state injection in main.cpp
    double ApproximateLSTPublic() const { return ApproximateLST(); }

    // Phase 13: Survey — called by main.cpp to deliver a frame for plate-solving
    // Wire: window.SetSurveyFrameCallback([&]{ gotoPanel.SurveyFrameReady(data,w,h); });
    void SetSurveyFrameCallback(std::function<void()> cb) { m_onSurveyNeedFrame = cb; }
    // Phase 162b: MOON MAP beside GOTO SELECTED opens the Moon map.
    void SetMoonMapCallback(std::function<void()> cb) { m_onMoonMap = cb; }

    // Call from main.cpp when a fresh frame is ready during a survey solve request
    void SurveyProvideFrame(const uint8_t* data, uint32_t w, uint32_t h,
                             float tempC, float seeingScore) {
        if (!m_surveyRunning.load()) return;
        // Build a position label for this survey point
        char label[32];
        snprintf(label, 32, "Survey_%02d", m_surveyIdx);
        // Set a flag so the AutoSolveOnLock completion can signal the thread
        m_surveySolveReady.store(false);
        m_surveyLastSolved = false;
        // Wire a one-shot completion hook via m_onAutoSolveComplete override
        auto prevHook = m_onAutoSolveComplete;
        m_onAutoSolveComplete = [this, prevHook](bool ok, const std::string& msg,
                                                  double ra, const std::string& obj) {
            m_surveyLastSolved = ok;
            m_surveySolveReady.store(true);
            if (prevHook) prevHook(ok, msg, ra, obj);
        };
        AutoSolveOnLock(data, w, h, label, tempC, seeingScore);
    }

    bool IsSurveying() const { return m_surveyRunning.load(); }

    // Phase 50a: double-click in Tonight list → show knowledge panel
    // args: name, altDeg, azDeg, mag
    void SetInfoCallback(std::function<void(const std::string&,
                                            float, float, float)> cb)
        { m_onInfo = cb; }

    // Public GoTo entry point — used by SkyMapWindow click-to-GoTo
    // Fires profile auto-load + mount slew + status updates
    // Fired whenever a slew to a named object is requested, from any
    // route. Hooked here rather than at the call sites because DoGoTo
    // has seven of them -- the sky map, the object info panel, this
    // panel's own two lists, the APEX remote command and the
    // auto-acquire path -- and a sync that covers six of seven is
    // worse than none, since you would learn to trust it.
    void SetTargetChangedCallback(std::function<void(const std::string&)> cb) {
        m_onTargetChanged = std::move(cb);
    }

    void RequestGoTo(double raH, double decDeg, const std::string& name) {
        DoGoTo(raH, decDeg, name);
    }

    // Phase 86: the last target actually slewed to. The AI context was
    // reporting the capture file prefix as both the target and the
    // profile name, with the comment "best available" -- so an
    // assistant asked "what am I pointing at" answered with a filename.
    const std::string& CurrentTarget() const { return m_currentTarget; }

    // The planet (or Moon) the mount is pointing at, or "" if none is
    // within a degree. For naming what is in the frame when no GoTo has
    // been made this session: 2026-11-07, the scope was on Saturn after a
    // restart and the info panel said Jupiter, the default profile.
    // A degree, because the catalogue is J2000 and the mount reports the
    // equinox of date -- about 0.36 deg apart in 2026 -- and planets are
    // the targets this is for.
    std::string PlanetAtMount() const {
        double ra = 0, dec = 0;
        if (!m_mount || !m_mount->IsConnected() || !m_mount->GetRADec(ra, dec))
            return std::string();
        const double d2r = 3.14159265358979 / 180.0;
        std::string best; double bestSep = 1.0;
        for (const auto& o : m_catalog.Objects()) {
            if (!o.isPlanet() && o.name != "Moon") continue;
            const double c = std::sin(dec * d2r) * std::sin(o.dec * d2r)
                           + std::cos(dec * d2r) * std::cos(o.dec * d2r)
                             * std::cos((ra - o.ra) * 15.0 * d2r);
            const double sep = std::acos((std::max)(-1.0, (std::min)(1.0, c))) / d2r;
            if (sep < bestSep) { bestSep = sep; best = o.name; }
        }
        return best;
    }

    // ── Phase 30: push-to assistant ────────────────────────────
    bool PushToActive() const { return m_pushToActive.load(); }

    // Begin guiding the observer to a target by eye. Safe to call
    // with no mount: that is the case it exists for.
    void StartPushTo(double raHours, double decDeg, const std::string& name) {
        m_pushToTargetRA  = raHours;
        m_pushToTargetDec = decDeg;
        m_pushToName      = name;
        {
            std::lock_guard<std::mutex> lk(m_pushToMutex);
            m_pushToHint = raduk::sky::PushToHint{};
            m_pushToLine.clear();
        }
        m_pushToLastKickMs = 0;          // solve immediately
        m_pushToActive.store(true);
        if (m_btnPushTo) SetWindowTextW(m_btnPushTo, L"PUSH-TO: ON");
        wchar_t msg[160];
        swprintf(msg, 160, L"Push-to: %hs — solving...", name.c_str());
        SetStatus(msg);
    }

    // Where push-to gets its target. Mirrors the two GOTO buttons
    // in the same order they sit on the panel: a selected object
    // first, then the typed coordinates. Deliberately not a third
    // way of naming a target -- one more place to type RA would be
    // one more place for the two to disagree.
    bool ResolveCurrentTarget(double& raHours, double& decDeg, std::string& name) {
        if (m_listObjects) {
            const int sel = ListView_GetNextItem(m_listObjects, -1, LVNI_SELECTED);
            if (sel >= 0 && sel < (int)m_listItems.size()) {
                const auto* obj = m_listItems[sel];
                raHours = obj->ra;
                decDeg  = obj->dec;
                name    = obj->name;
                return true;
            }
        }
        if (m_editRA && m_editDec) {
            wchar_t raBuf[32] = {}, decBuf[32] = {};
            GetWindowTextW(m_editRA,  raBuf,  32);
            GetWindowTextW(m_editDec, decBuf, 32);
            const double ra  = _wtof(raBuf);
            const double dec = _wtof(decBuf);
            if (ra > 0 || dec != 0) {
                raHours = ra;
                decDeg  = dec;
                name    = "Manual coords";
                return true;
            }
        }
        return false;
    }

    // The button. Uses whatever the GoTo side already resolved as
    // the current target, so push-to is not a second place to type
    // coordinates.
    void TogglePushTo() {
        if (m_pushToActive.load()) { StopPushTo(); return; }

        if (!m_solver.IsAvailable()) {
            SetStatus(L"ASTAP not found - push-to needs a plate solver");
            return;
        }
        if (m_lastFrameData.empty()) {
            SetStatus(L"No frame yet - wait for the camera to stream");
            return;
        }
        double ra = 0.0, dec = 0.0;
        std::string name;
        if (!ResolveCurrentTarget(ra, dec, name)) {
            SetStatus(L"Pick a target first, or type RA/Dec");
            return;
        }
        StartPushTo(ra, dec, name);
    }

    void StopPushTo() {
        if (!m_pushToActive.exchange(false)) return;
        if (m_btnPushTo) SetWindowTextW(m_btnPushTo, L"PUSH-TO: OFF");
        SetStatus(L"Push-to stopped");
    }

    // Search catalog by name (case-insensitive), slew to first match.
    // Used by APEX remote commands and sky map auto-GoTo.
    // 2026-11-15: main.cpp sends a lunar feature to the Moon's profile.
    bool TargetIsLunarFeature(const std::string& name) const { return IsLunarFeature(name); }
    // Phase 216: where a lunar feature is, for the Moon anchor's hold.
    bool LunarFeaturePlace(const std::string& name, double& latDeg, double& lonDeg) const {
        for (const auto& o : m_catalog.Objects())
            if (o.name == name && o.isLunarFeature()) {
                latDeg = o.lunarLatDeg; lonDeg = o.lunarLonDeg;
                return true;
            }
        return false;
    }

    void RequestGoToByName(const std::string& name) {
        RefreshSky();
        auto results = m_catalog.Search(name.c_str());
        if (results.empty()) {
            printf("[GoToPanel] RequestGoToByName: '%s' not found in catalog\n",
                   name.c_str());
            return;
        }
        const auto* obj = results[0];
        printf("[GoToPanel] RequestGoToByName: '%s' -> RA=%.4fh Dec=%.4f°\n",
               obj->name.c_str(), obj->ra, obj->dec);
        DoGoTo(obj->ra, obj->dec, obj->name);
    }

    // Phase 48: where a named object is NOW. Exact name only, case
    // aside -- RequestGoToByName's substring search would send a recall
    // of "Mars" to whichever brighter object happens to contain it.
    // Planets are recomputed first, because a recall is usually of a
    // planet, and a planet's position from the night it was recorded
    // is a position it has since left.
    // Phase 156.2a: the sky run's GoTo. Exact name (LookupNow), then the
    // panel's own DoGoTo, so the run slews by the same path as a person:
    // profile load, pointing map, SlewWatch. The run has checked the
    // limits before calling.
    bool GoToNow(const std::string& name) {
        double ra = 0, dec = 0;
        if (!m_mount || !m_mount->IsConnected() || !LookupNow(name, ra, dec)) return false;
        DoGoTo(ra, dec, name);
        return true;
    }
    bool SolverAvailable() { return m_solver.IsAvailable(); }

    bool LookupNow(const std::string& name, double& raH, double& decDeg) {
        if (name.empty()) return false;
        RefreshSky();
        for (const auto& obj : m_catalog.Objects()) {
            if (_stricmp(obj.name.c_str(), name.c_str()) == 0) {
                raH = obj.ra; decDeg = obj.dec;
                return true;
            }
        }
        return false;
    }

    // ── Alignment state ────────────────────────────────────────
    enum class AlignState {
        Unknown,      // just started, haven't checked yet
        Unaligned,    // HC reports not aligned
        Aligning,     // StarSense scan in progress
        Aligned,      // HC reports aligned — GoTo enabled
        PlateSynced   // user has plate-solved and synced — GoTo enabled
    };

    // Phase 48: synced by a plate solve, which enables GoTo without the
    // hand control reporting aligned. Read on its own because the align
    // state above is only refreshed while the panel is open.
    bool IsPlateSynced() const { return m_alignState == AlignState::PlateSynced; }

    bool IsGoToEnabled() const {
        return m_alignState == AlignState::Aligned
            || m_alignState == AlignState::PlateSynced;
    }

    void UpdateAlignmentState() {
        if (!m_mount || !m_mount->IsConnected()) return;

        // Poll IsAligned() — runs on background poll thread cache, instant
        bool aligned = m_mount->IsAligned();

        AlignState prev = m_alignState;

        if (aligned) {
            m_alignState = AlignState::Aligned;
        } else if (m_alignState == AlignState::PlateSynced) {
            // Keep PlateSynced even if HC reports unaligned
            // (user plate-solved their way to alignment)
        } else if (m_alignState == AlignState::Aligning) {
            // Still waiting for StarSense
        } else {
            m_alignState = AlignState::Unaligned;
        }

        if (m_alignState != prev) {
            UpdateAlignmentUI();
            // Enable/disable GoTo button
            if (m_btnGoTo)
                EnableWindow(m_btnGoTo, IsGoToEnabled() ? TRUE : FALSE);
            if (m_btnGoToRuns)
                EnableWindow(m_btnGoToRuns, IsGoToEnabled() ? TRUE : FALSE);   // 182.1
            if (m_btnGoToCoord)
                EnableWindow(m_btnGoToCoord, IsGoToEnabled() ? TRUE : FALSE);
        }
    }

    void UpdateAlignmentUI() {
        if (!m_lblAlignState) return;
        switch (m_alignState) {
            case AlignState::Unknown:
                SetWindowTextW(m_lblAlignState,
                    L"⏳ Checking alignment...");
                break;
            case AlignState::Unaligned:
                SetWindowTextW(m_lblAlignState,
                    L"NOT ALIGNED  |  Point at Jupiter/Saturn/bright star "
                    L"\u2192 SOLVE TO ALIGN  |  or press ALIGN on HC");
                break;
            case AlignState::Aligning:
                SetWindowTextW(m_lblAlignState,
                    L"🔄 StarSense aligning... (~3 min)");
                break;
            case AlignState::Aligned:
                SetWindowTextW(m_lblAlignState,
                    L"✅ ALIGNED (StarSense) — GoTo enabled");
                break;
            case AlignState::PlateSynced:
                SetWindowTextW(m_lblAlignState,
                    L"✅ ALIGNED (plate solve) — GoTo enabled");
                break;
        }
    }

    // Slew-completion detection must run even while the panel is hidden —
    // the sky-map-click GoTo flow relies on m_onGoToComplete to arm the
    // post-slew acquisition sequence, and the panel is hidden by default.
    // main.cpp calls this every readout tick when the panel is not visible.
    void TickSlewStatus() { UpdateSlewStatus(); SatTick(); DeliverSolveOutcomes(); }

    // ── Phase 116: satellite passes ────────────────────────────
    raduk::core::SatDesk& Satellites() { return m_sat; }

    // Whatever may veto a pass the panel cannot see for itself: a
    // sequence running, the cord. Returns why not, or empty.
    void SetSatPreflight(std::function<std::string(const raduk::sky::SatPassInfo&)> cb) {
        m_satPreflight = std::move(cb);
    }

    // Escape, a jog, the stop button. Does not return until the axes
    // have been told to stop.
    void StopSatellite(const char* why) {
        // The plan first, so nothing starts in the gap this leaves.
        if (m_plan.Running()) {
            m_plan.Abort(why);
            if (m_onLog) m_onLog(std::string("Satellite plan stopped: ") +
                                 (why ? why : "stopped"));
        }
        if (m_sat.Tracking()) m_sat.StopTrack(why);
    }

    static raduk::sky::SatPassLimits SatLimits() {
        const auto& r = raduk::core::RigConfig::Get();
        raduk::sky::SatPassLimits l;
        l.minAltDeg  = r.satMinAltDeg;
        l.maxAltDeg  = r.satMaxAltDeg;
        l.maxRateDeg = r.satMaxRateDeg;
        if (r.satSlewDegPerSec > 0.1) l.slewDegPerSec = r.satSlewDegPerSec;
        l.slewMarginSec = r.satSettleSec;   // what the night plan allows too
        return l;
    }

    // Call every ~2s to refresh planet positions and list altitude
    void Tick() {
        RefreshSky();
        UpdateSlewStatus();
        SatTick();
        UpdateAlignmentState();
        DeliverSolveOutcomes();

        // Apply any sync results posted from the solver worker thread
        // All Win32 UI calls must happen here on the main thread
        if (m_pendingSyncSuccess.exchange(false)) {
            m_alignState = AlignState::PlateSynced;
            UpdateAlignmentUI();
            if (m_btnGoTo)      EnableWindow(m_btnGoTo,      TRUE);
            if (m_btnGoToRuns)  EnableWindow(m_btnGoToRuns,  TRUE);   // 182.1
            if (m_btnGoToCoord) EnableWindow(m_btnGoToCoord, TRUE);
            wchar_t alnMsg[32];
            swprintf(alnMsg, 32, L"Alignment points: %d", m_alignPoints);
            if (m_lblAlign) SetWindowTextW(m_lblAlign, alnMsg);
        }

        PushToTick();
        WcsTick();
        MosaicTick();
    }

    // ── Phase 97.5: the mosaic loop ────────────────────────────
    //
    // Driven from Tick() like everything else on this panel, so it
    // runs on the UI thread and needs no synchronisation with the
    // slew status it reads.
    //
    // The runner itself is a pure state machine in
    // src/sky/MosaicRunner.h and is fully tested there. This is only
    // the plumbing: a clock, the target's live position, the mount's
    // own slewing answer, and the two capture edges.
    void MosaicTick() {
        if (!m_mosaic.Running()) {
            // Report the ending once, then stop talking about it.
            if (m_mosaicWasRunning) {
                m_mosaicWasRunning = false;
                if (m_onLog) {
                    char b[200];
                    const char* how =
                        m_mosaic.State() == raduk::sky::MosaicRunner::Phase::Complete
                            ? "complete"
                        : m_mosaic.State() == raduk::sky::MosaicRunner::Phase::Aborted
                            ? "stopped" : "FAILED";
                    snprintf(b, sizeof(b), "Mosaic %s: %d of %d panels%s%s",
                             how, m_mosaic.Captured(), m_mosaic.Total(),
                             m_mosaic.Reason().empty() ? "" : " - ",
                             m_mosaic.Reason().c_str());
                    m_onLog(b);
                }
                SetStatus(L"Mosaic finished");
            }
            return;
        }
        if (!m_mount) { m_mosaic.Abort("mount went away"); return; }

        // The target's position NOW, not where it was when the mosaic
        // started. This is the whole design of the runner: with it the
        // last panel is aimed at where the Moon is, and the 272 arcsec
        // of cumulative drift phase 97 measured simply does not
        // accumulate.
        double ra = m_mosaicRa, dec = m_mosaicDec;
        const auto live = raduk::sky::PlanetApparentSizeAt(
                              m_mosaicTarget, raduk::sky::CurrentJD());
        if (live.valid) LiveTargetRaDec(m_mosaicTarget, ra, dec);

        const double now = NowSeconds();
        const auto a = m_mosaic.Tick(now, ra, dec, m_mount->IsSlewing());

        using A = raduk::sky::MosaicRunner::Action;
        switch (a.kind) {
        case A::Slew:
            // The cord-wrap veto applies to every slew a mosaic makes,
            // not only the first. Eighteen unattended slews is exactly
            // the situation phase 67's guard was written for, and a
            // mosaic that ignored it would be the one caller allowed
            // to wrap the cord.
            if (m_preSlew && !m_preSlew(a.raHours, a.decDeg)) {
                m_mosaic.Abort("slew cancelled (Sun, keep-out or cord wrap)");
                break;
            }
            if (!m_mount->GoToRADec(a.raHours, a.decDeg)) {
                // Phase 184.0: a tile the Sun guard refuses stops the
                // mosaic rather than recording a frame where it never went.
                m_mosaic.Abort("slew refused (Sun guard or mount)");
                break;
            }
            break;
        case A::BeginCapture: {
            if (!m_mosaicBegin || !m_mosaicBegin(a.ordinal, m_mosaic.Total())) {
                m_mosaic.Abort("could not start recording");
                break;
            }
            wchar_t w[96];
            swprintf(w, 96, L"Mosaic panel %d of %d",
                     a.ordinal, m_mosaic.Total());
            SetStatus(w);
            break;
        }
        case A::EndCapture:
            if (m_mosaicEnd) m_mosaicEnd();
            break;
        default: break;
        }
    }

    // Start a mosaic of the named target. Refuses rather than
    // half-starting: every reason it can decline is reported, because
    // a mosaic that silently does not begin looks exactly like one
    // that is about to.
    bool StartMosaic(const std::string& requested) {
        // A place on the Moon has no disc of its own; the mosaic is of
        // the Moon it is on.
        const std::string name = IsLunarFeature(requested) ? "Moon" : requested;
        auto decline = [&](const char* why) {
            if (m_onLog) {
                char b[200];
                snprintf(b, sizeof(b), "Mosaic not started: %s", why);
                m_onLog(b);
            }
            return false;
        };
        if (m_mosaic.Running())        return decline("one is already running");
        if (!m_mount || !m_mount->IsConnected()) return decline("no mount");
        if (!m_mosaicBegin || !m_mosaicEnd)
            return decline("no recorder wired up");
        if (m_lastFrameW == 0 || m_lastFrameH == 0)
            return decline("no frame yet, so no field of view");

        const auto sz = raduk::sky::PlanetApparentSizeAt(
                            name, raduk::sky::CurrentJD());
        if (!sz.valid) return decline("target has no measurable disc");

        raduk::sky::MosaicRunner::Config c;
        c.fov = raduk::sky::FrameFov((int)m_lastFrameW, (int)m_lastFrameH,
                    raduk::core::RigConfig::Get().plateScaleArcsecPx);
        c.targetArcmin = sz.framingArcsec / 60.0;
        c.plan = raduk::sky::PlanMosaic(c.targetArcmin, c.fov, MOSAIC_OVERLAP);
        c.captureSec = MOSAIC_CAPTURE_SEC;
        c.settleSec  = MOSAIC_SETTLE_SEC;
        m_mosaic.Configure(c);
        if (m_mosaic.Total() <= 0) return decline("nothing to capture");

        m_mosaicTarget = name;
        LiveTargetRaDec(name, m_mosaicRa, m_mosaicDec);
        m_mosaic.Start(NowSeconds());
        if (m_mosaic.State() == raduk::sky::MosaicRunner::Phase::Failed)
            return decline(m_mosaic.Reason().c_str());

        m_mosaicWasRunning = true;
        // The framing report, so the operator sees what they are
        // committing to at the moment they commit to it.
        ReportFraming(name);
        if (m_onLog) {
            char b[160];
            snprintf(b, sizeof(b), "Mosaic started: %d panels, at least"
                     " %.1f minutes.", m_mosaic.Total(),
                     m_mosaic.SecondsRemaining(NowSeconds()) / 60.0);
            m_onLog(b);
        }
        return true;
    }

    void AbortMosaic() {
        if (m_mosaic.Running()) m_mosaic.Abort("stopped by the operator");
    }
    bool MosaicRunning() const { return m_mosaic.Running(); }
    // 2026-12-12: the emergency stop ends a running survey too. The
    // survey thread sees the flag on its next step and exits.
    void AbortSurvey() { if (m_surveyRunning.load()) StopSurvey(); }

private:
    // A monotonic second count. steady_clock, not the wall clock: a
    // mosaic is a stopwatch and an NTP correction mid-run must not
    // make a settle last an hour or end instantly.
    static double NowSeconds() {
        using namespace std::chrono;
        return duration<double>(
            steady_clock::now().time_since_epoch()).count();
    }

    // Where the target is now. The catalogue is updated every Tick by
    // UpdatePlanets, so this reads the same position everything else
    // on the panel does.
    void LiveTargetRaDec(const std::string& name, double& ra, double& dec) {
        for (const auto& o : m_catalog.Objects())
            if (o.name == name) { ra = o.ra; dec = o.dec; return; }
    }

public:

    // Phase 47b: hand the last solve to whoever draws the cursor.
    void WcsTick() {
        if (!m_wcsFresh.exchange(false)) return;
        if (!m_onWcs) return;
        // An unsolved result is the invalidation; the receiver treats
        // it the same way it treats a solve that failed.
        raduk::sky::SolveResult r;
        int w = 0, h = 0;
        {
            std::lock_guard<std::mutex> lk(m_wcsMutex);
            r = m_wcsResult;
            w = m_wcsW;
            h = m_wcsH;
        }
        m_onWcs(r, w, h);
    }

    // Phase 30. Two jobs, both on the main thread: show whatever
    // the last solve concluded, and start the next one.
    void PushToTick() {
        if (m_pushToFresh.exchange(false)) {
            std::string line;
            bool centred = false;
            {
                std::lock_guard<std::mutex> lk(m_pushToMutex);
                line    = m_pushToLine;
                centred = m_pushToHint.centred;
            }
            wchar_t wbuf[256];
            MultiByteToWideChar(CP_UTF8, 0, line.c_str(), -1, wbuf, 256);
            SetStatus(wbuf);

            // Centred is the end of the job, not a reason to keep
            // solving. Leaving it running would burn a solve every
            // half minute telling somebody what they can already
            // see, and would eventually drift back to "move" as the
            // sky turns, which reads like a fault.
            if (centred) StopPushTo();
        }

        if (!m_pushToActive.load())      return;
        if (m_solver.IsSolving())        return;
        if (m_lastFrameData.empty())     return;

        const uint64_t now = GetTickCount64();
        if (now - m_pushToLastKickMs < PUSHTO_MIN_GAP_MS) return;
        m_pushToLastKickMs = now;

        // Hint the solver with the TARGET rather than the mount's
        // idea of where it is. In the case this feature exists for
        // the mount is wrong or absent, so its position is the one
        // number not worth trusting; the target is where the user
        // is trying to get, and after the first nudge it is close.
        m_solver.SetHint(m_pushToTargetRA, m_pushToTargetDec);

        const double tgtRA  = m_pushToTargetRA;
        const double tgtDec = m_pushToTargetDec;
        const uint32_t fw = m_lastFrameW, fh = m_lastFrameH;
        const int gen = WcsGen();

        m_solver.SolveAsync(m_lastFrameData.data(), fw, fh,
            [this, tgtRA, tgtDec, fw, fh, gen](raduk::sky::SolveResult result) {
                // WORKER THREAD. No Win32 UI here; PushToTick picks
                // this up on the next pass.
                std::string line;
                raduk::sky::PushToHint hint;

                if (result.solved) {
                    ReportPlateScale(result, fw);
                    // The tolerance rule lives in PushTo.h so it can
                    // be gated; see tests/push_to.cpp.
                    const double tol =
                        raduk::sky::CentredToleranceDeg(result.fovW);
                    hint = raduk::sky::ComputePushTo(result.ra, result.dec,
                                                     tgtRA, tgtDec, tol);
                    line = "Push-to: " + raduk::sky::FormatPushTo(hint);
                } else {
                    // A failed solve is normal while the target is
                    // far off and the field holds nothing known. Say
                    // so and keep going rather than stopping.
                    line = "Push-to: no solve (" + result.error +
                           ") - try a wider view or a brighter field";
                }

                {
                    std::lock_guard<std::mutex> lk(m_pushToMutex);
                    m_pushToHint = hint;
                    m_pushToLine = line;
                }
                m_pushToFresh.store(true);
                PublishWcs(result, (int)fw, (int)fh, gen);
            });
    }

    // A solve knows the true field width, so it knows the true plate
    // scale. Called from all four solve callbacks rather than from
    // PublishWcs, which AutoSolveOnLock does not use and which drops a
    // solve that a slew overtook: the frame moved, the scale did not.
    void ReportPlateScale(const raduk::sky::SolveResult& r, uint32_t frameW) {
        const std::string line = raduk::sky::FormatPlateScale(
            raduk::sky::CheckPlateScale(
                r, frameW, raduk::core::RigConfig::Get().plateScaleArcsecPx,
                m_pixelUm.load()));
        if (!line.empty() && m_onLog) m_onLog(line);
    }

    // Called from whichever worker thread finished a solve. Stores
    // and flags; Tick() delivers it. Deliberately takes the frame
    // size alongside: a solve that finishes after a ROI change
    // describes the frame it was given, not the one on screen now.
    // A slew means the solved frame is no longer the frame. Sent as
    // an unsolved result, because "forget it" and "here is a new
    // one" are the same event to the receiver and splitting them
    // into two callbacks is two chances to wire only one up.
    //
    // Lives here rather than at main.cpp's call sites so the panel's
    // own GOTO buttons are covered along with everything that drives
    // them from outside.
    void InvalidateWcs() {
        // Bump first. A solve already in flight captured the old
        // generation and will now be dropped when it lands, which is
        // the point: a solve of a frame from before the slew is not a
        // description of where the scope is pointing now, and it would
        // arrive looking exactly like a fresh one.
        //
        // Same idea as main.cpp's jogGeneration guarding the tracker
        // resume timer, and for the same reason: the thing that
        // finishes last is not the thing that is true.
        m_wcsGen.fetch_add(1);
        {
            std::lock_guard<std::mutex> lk(m_wcsMutex);
            m_wcsResult = raduk::sky::SolveResult{};
            m_wcsW = m_wcsH = 0;
        }
        m_wcsFresh.store(true);
    }

    // The generation to stamp a solve with, read when it is SUBMITTED.
    int WcsGen() const { return m_wcsGen.load(); }

    void PublishWcs(const raduk::sky::SolveResult& r, int w, int h, int gen) {
        if (!r.solved) return;
        if (gen != m_wcsGen.load()) return;      // the mount moved meanwhile
        {
            std::lock_guard<std::mutex> lk(m_wcsMutex);
            m_wcsResult = r;
            m_wcsW = w;
            m_wcsH = h;
        }
        m_wcsFresh.store(true);
    }

    // Submit current frame for plate solving (called every render tick when visible)
    void SubmitFrame(const uint8_t* data, uint32_t w, uint32_t h) {
        m_lastFrameData.assign(data, data + w * h);
        m_lastFrameW = w;
        m_lastFrameH = h;
    }

    // ── Phase 6.6: Auto solve+sync on Stage 3 lock ─────────────
    // Called from main.cpp ROILock callback. Runs ASTAP in a
    // background thread — never blocks the capture pipeline.
    // On success: syncs mount, records to pointing_model.csv,
    // fires m_onAutoSolveComplete with the result summary.
    void AutoSolveOnLock(const uint8_t* frameData, uint32_t w, uint32_t h,
                         const std::string& objectName,
                         float camTempC, float seeingScore) {
        if (!m_solver.IsAvailable()) {
            printf("[GoToPanel] AutoSolveOnLock: ASTAP not available — skipping\n");
            return;
        }
        if (m_solver.IsSolving() || m_autoSolving.load()) {
            printf("[GoToPanel] AutoSolveOnLock: solve already running — skipping\n");
            return;
        }

        // Hint solver with current mount position (tight hint — we just locked)
        double hintRA = 0.0, hintDec = 0.0;
        bool hasHint = false;
        if (m_mount && m_mount->IsConnected()) {
            if (m_mount->GetRADec(hintRA, hintDec)) {
                m_solver.SetHint(hintRA, hintDec);
                m_solver.SetSearchRadius(1.0f);  // tight: we know we're close
                hasHint = true;
            }
        }

        printf("[GoToPanel] AutoSolveOnLock: solving for '%s' (hint=%s)\n",
               objectName.c_str(), hasHint ? "yes" : "no");

        m_autoSolving.store(true);
        std::string objCopy = objectName;

        // Snapshot mount Az/Alt for pointing model (may be slightly stale — that's fine)
        double az = 0.0, alt = 0.0;
        if (m_mount && m_mount->IsConnected())
            m_mount->GetAltAz(alt, az);

        m_solver.SolveAsync(frameData, w, h,
            [this, objCopy, hintRA, hintDec, az, alt, w,
             camTempC, seeingScore](raduk::sky::SolveResult result) {
                m_autoSolving.store(false);

                if (!result.solved) {
                    printf("[GoToPanel] AutoSolveOnLock: solve failed — %s\n",
                           result.error.c_str());
                    if (m_onAutoSolveComplete)
                        m_onAutoSolveComplete(false, objCopy, 0.0, "");
                    return;
                }

                // Compute pointing error
                double errArcsec = raduk::sky::AngularSeparationArcsec(
                    hintRA, hintDec, result.ra, result.dec);

                printf("[GoToPanel] AutoSolveOnLock: %s  RA=%.4fh Dec=%.4f°  "
                       "error=%.1f\"\n",
                       objCopy.c_str(), result.ra, result.dec, errArcsec);

                // Sync mount (serial mutex protects this — safe from worker thread)
                if (m_mount && m_mount->IsConnected()) {
                    if (!(m_syncOverride && m_syncOverride(result.ra, result.dec, "solve")))
                        m_mount->SyncRADec(result.ra, result.dec);
                    m_alignPoints++;
                }

                ReportPlateScale(result, w);

                // Phase 123: before it is kept, ask the map what it would
                // have predicted here and grade it against this solve.
                {
                    raduk::sky::PointingEntry pe;
                    pe.az_deg = az; pe.alt_deg = alt;
                    pe.ra_expected = hintRA; pe.dec_expected = hintDec;
                    pe.ra_actual = result.ra; pe.dec_actual = result.dec;
                    raduk::sky::PointingObs o = raduk::sky::PointingModel::ToObs(pe);
                    o.t = (double)std::time(nullptr);
                    std::string line, verdict;
                    {
                        std::lock_guard<std::mutex> lk(m_scoreMutex);
                        EnsureScoreLocked();
                        line = m_pointingScore.Observe(o);
                        verdict = m_pointingScore.Verdict();
                    }
                    if (m_onLog) { m_onLog(line); m_onLog(verdict); }
                }

                // Record to pointing model
                m_pointingModel.Record(
                    hintRA, hintDec,
                    result.ra, result.dec,
                    az, alt,
                    camTempC, seeingScore,
                    objCopy);

                // Build status string for sidebar flash
                char statusBuf[64];
                sprintf_s(statusBuf, "SYNC \u2713  %.0f\"  (#%d)",
                          errArcsec, m_alignPoints);

                if (m_onAutoSolveComplete)
                    m_onAutoSolveComplete(true, objCopy, errArcsec, statusBuf);
            });
    }

    // Callback: fires on auto-solve completion (from worker thread — no Win32 UI)
    // Args: success, objectName, errorArcsec, statusMessage
    // Phase 102. The control panel's POINT SOLVE -> SYNC button was
    // wired to a callback nobody ever set, so pressing it did nothing
    // at all -- not even the "Plate solving..." status, because that
    // sits inside the null check. This is the same solve the SOLVE TO
    // ALIGN button here runs; DoPlateSolveAndSync guards its own
    // preconditions (no frame yet, ASTAP missing, solve already
    // running) and reports each one through SetStatus, so a second
    // entry point needs no checks of its own.
    void PlateSolveAndSync() { DoPlateSolveAndSync(); }

    // Phase 209.0. That was true of the checks and false of the frame:
    // the frame came from SubmitFrame, which main.cpp calls only while
    // this window is open, so a press with it closed solved whatever
    // was left from the last time it was open -- on 2026-12-19 a
    // 640x480 frame from seven minutes before, taken mid-slew. Main
    // now hands over its own copy of the newest frame on every solve.
    //
    // The provider runs on the UI thread, at the press. It fills an
    // 8-bit mono copy of the newest frame (SolveFrame.h's ToMono8),
    // its size, when it was taken on the GetTickCount64 clock, and
    // the exposure, and returns false if there is no frame at all.
    using FrameProvider = std::function<bool(std::vector<uint8_t>& mono8,
                                             uint32_t& w, uint32_t& h,
                                             uint64_t& takenMs, double& exposureMs)>;
    void SetFrameProvider(FrameProvider fn) { m_frameProvider = std::move(fn); }

    // Every solve's answer, on the UI thread: Started at the press,
    // then Solved or Failed. Main shows it on the notification bar and
    // logs it, so the answer is seen with this window closed too.
    enum class SolveOutcome { Started, Refused, Solved, Failed };
    using SolveOutcomeFn = std::function<void(SolveOutcome, const std::string&)>;
    void SetSolveOutcomeCallback(SolveOutcomeFn fn) { m_onSolveOutcome = std::move(fn); }

    // A GoTo has been sent and has not arrived.
    bool GoToInFlight() const { return m_lastSlewing; }
    bool SolveRunning() const { return m_solver.IsSolving(); }

    // Phase 209.1: POINT SOLVE's own long frame. When set, SOLVE TO ALIGN
    // and POINT SOLVE ask main to take that frame (SolveShotController)
    // instead of solving the live one; main returns false when it is off
    // (rig.ini SolveExposureMs=0) and the live frame is solved as before.
    // Main hands the frame back through PlateSolveAndSyncWith.
    void SetSolveShotRequest(std::function<bool()> fn) { m_solveShotRequest = std::move(fn); }

    // The solve frame main took, already one byte per pixel; the camera is
    // back on the operator's settings by now. Same solve and sync as the
    // button, same answers.
    void PlateSolveAndSyncWith(std::vector<uint8_t>&& mono8, uint32_t w, uint32_t h, double exposureMs) {
        if (m_solver.IsSolving()) { SayRefused("a solve is already running"); return; }
        if (!m_solver.IsAvailable()) {
            SayRefused("ASTAP not found. Install it from hnsky.org/astap.htm");
            return;
        }
        if (mono8.size() != (size_t)w * h || w == 0 || h == 0) { SayRefused("the solve frame was empty"); return; }
        m_lastFrameData.swap(mono8);
        m_lastFrameW = w;
        m_lastFrameH = h;
        m_solveExposureMs = exposureMs;
        m_solveFrameAgeMs = 0;
        SayStarted();
        RunSolveAndSync();
    }

    void SetAutoSolveCallback(
        std::function<void(bool, const std::string&, double, const std::string&)> cb) {
        m_onAutoSolveComplete = cb;
    }

    // Number of auto-syncs recorded this session
    int AutoSyncCount() const { return m_alignPoints; }

    // Last pointing error (arcseconds) from PointingModel
    double LastPointingError() const { return m_pointingModel.LastError(); }

    // Total historical entries in pointing model
    int PointingModelSize() const { return m_pointingModel.EntryCount(); }

    // Phase 123: the map's prediction at az/alt, as sky arcseconds of
    // truth minus reported. Tonight's map or every night's.
    bool PredictPointing(double az_deg, double alt_deg, bool tonight,
                         double& eastArcsec, double& northArcsec) {
        std::lock_guard<std::mutex> lk(m_scoreMutex);
        EnsureScoreLocked();
        return m_pointingScore.Predict(az_deg, alt_deg, (double)std::time(nullptr),
            tonight ? raduk::sky::PointingScore::Tonight : raduk::sky::PointingScore::All,
            eastArcsec, northArcsec);
    }

    std::string PointingVerdict() {
        std::lock_guard<std::mutex> lk(m_scoreMutex);
        EnsureScoreLocked();
        return m_pointingScore.Verdict();
    }

private:
    // ── Control IDs ───────────────────────────────────────────
    enum {
        ID_EDIT_SEARCH    = 2001,
        ID_LIST_OBJECTS   = 2002,
        ID_BTN_GOTO       = 2003,
        ID_BTN_SOLVE      = 2004,
        ID_BTN_SYNC       = 2005,
        ID_BTN_STOP       = 2006,
        ID_LBL_STATUS     = 2007,
        ID_LBL_ALIGN      = 2008,
        ID_EDIT_RA        = 2009,
        ID_EDIT_DEC       = 2010,
        ID_BTN_GOTO_COORD = 2011,
        ID_LBL_ALIGN_STATE = 2012,
        ID_BTN_SOLVE_ALIGN = 2013,
        ID_BTN_PUSHTO      = 2014,  // Phase 30: push-to assistant
        ID_TAB_MAIN        = 2020,  // Phase 14: tab control
        ID_LIST_TONIGHT    = 2021,  // Phase 14: tonight's planner list
        ID_BTN_GOTO_TONIGHT= 2022,  // Phase 14: GoTo selected from planner
        // Phase 127: 2033, not 2023. It shared 2023 with the Tonight
        // header label.
        ID_LIST_PASSES     = 2033,  // Phase 116
        ID_BTN_PASS_UPDATE = 2024,
        ID_BTN_PASS_TRACK  = 2025,
        ID_BTN_PASS_PLAN   = 2026,
        ID_BTN_PASS_RUN    = 2027,
        ID_EDIT_JPL_TARGET = 2028,  // Phase 121
        ID_BTN_FOLLOW      = 2029,
        // Phase 127: 2032, not 2030. Phase 122 gave it the sky survey's
        // ID, and the click handler checks this one first, so SKY SURVEY
        // started image-only tracking and the survey never ran.
        ID_BTN_MOTION      = 2032,  // Phase 122
        ID_LBL_TONIGHT_HDR = 2023,  // Phase 14: header label
        ID_BTN_SURVEY      = 2030,  // Phase 13: start/stop sky survey
        ID_LBL_SURVEY      = 2031,  // Phase 13: survey progress label
        ID_BTN_MOON_MAP    = 2034,  // Phase 162b: open the Moon map
        // Phase 182.1: a RUNS session started from GoTo, and how it ends.
        ID_COMBO_RUNS_RULE   = 2050,
        ID_EDIT_RUNS_VALUE   = 2051,
        ID_COMBO_RUNS_WINDOW = 2052,
        ID_CHK_RUNS_SEEING   = 2053,
        ID_BTN_GOTO_RUNS     = 2054,
        ID_BTN_NIGHT_PLAN  = 2038,  // Phase 163: the Tonight tab's plan
        ID_BTN_NIGHT_RUN   = 2039,
        ID_LIST_NIGHT_PLAN = 2040,
        ID_LBL_NIGHT_STATE = 2041,
        ID_BTN_NIGHT_PAUSE = 2042,  // Phase 163b
        // Phase 182.2: the plan edited from here.
        ID_EDIT_NIGHT_LEN    = 2055,  // default visit length, for PLAN TONIGHT
        ID_EDIT_NIGHT_VISIT  = 2056,  // the selected visit's length or end
        ID_BTN_NIGHT_SET     = 2057,
        ID_BTN_NIGHT_REMOVE  = 2058,
        // Phase 190.1: the Transits tab.
        ID_LIST_TRANSITS     = 2035,
        ID_BTN_TRANSIT_FIND  = 2036,
        ID_BTN_TRANSIT_ARM   = 2037,
        ID_BTN_TRANSIT_MAP   = 2043,
        ID_LBL_TRANSIT_STATE = 2044,
    };

    // ── Phase 14: Session Planner ──────────────────────────────

    // Astronomical dusk JD: first time tonight the sun drops BELOW -18°.
    // If already below -18° (i.e. it's nighttime), returns nowJD immediately.
    double AstroDuskJD() const {
        using namespace raduk::sky;
        double jd = CurrentJD();
        // Check if already dark
        {
            double sunRA, sunDec;
            SunRADec(jd, sunRA, sunDec);
            double lst = LSTFromJD(jd);
            double alt = SkyObjectCatalog::CalcAlt(sunRA, sunDec, lst, m_lat);
            if (alt <= -18.0) return jd; // already astronomical night
        }
        // Scan forward up to 24h for sun to drop below -18°
        for (int i = 1; i <= 1440; i++) {
            double testJD = jd + i / 1440.0;
            double sunRA, sunDec;
            SunRADec(testJD, sunRA, sunDec);
            double lst = LSTFromJD(testJD);
            double alt = SkyObjectCatalog::CalcAlt(sunRA, sunDec, lst, m_lat);
            if (alt <= -18.0) return testJD;
        }
        return jd + 0.5; // fallback (polar summer — no true night)
    }

    // Astronomical dawn JD: first time the sun rises ABOVE -18° after dusk.
    double AstroDawnJD(double duskJD) const {
        using namespace raduk::sky;
        // Scan forward from dusk up to 16 hours
        for (int i = 1; i <= 960; i++) {
            double testJD = duskJD + i / 1440.0;
            double sunRA, sunDec;
            SunRADec(testJD, sunRA, sunDec);
            double lst = LSTFromJD(testJD);
            double alt = SkyObjectCatalog::CalcAlt(sunRA, sunDec, lst, m_lat);
            if (alt > -18.0) return testJD;
        }
        return duskJD + 0.55; // fallback ~8h
    }

    double LSTFromJD(double jd) const {
        using namespace raduk::sky;
        double T = JD_to_T(jd);
        double gmst = 280.46061837 + 360.98564736629 * (jd - 2451545.0)
                    + 0.000387933 * T * T;
        return NormDeg(gmst + m_lon) / 15.0;
    }

    std::vector<PlannerEntry> BuildPlannerList() {
        using namespace raduk::sky;
        double nowJD  = CurrentJD();
        double duskJD = AstroDuskJD();
        double dawnJD = AstroDawnJD(duskJD);

        // Scan starts at the later of now or astronomical dusk
        double scanStart = (nowJD > duskJD) ? nowJD : duskJD;

        m_catalog.UpdatePlanets();
        const auto& objects = m_catalog.Objects();

        std::vector<PlannerEntry> entries;
        entries.reserve(objects.size());

        for (const auto& obj : objects) {
            // Skip very faint objects and Sun (daytime only)
            if (obj.magnitude > 9.5f) continue;
            if (obj.type == "Sun") continue;

            PlannerEntry e;
            e.name = obj.name;
            e.type = obj.type;
            e.mag  = obj.magnitude;
            e.ra   = obj.ra;
            e.dec  = obj.dec;

            // Current altitude and azimuth (always from right now, even if daytime)
            double lstNow = LSTFromJD(nowJD);
            e.altNow = (float)SkyObjectCatalog::CalcAlt(obj.ra, obj.dec, lstNow, m_lat);
            // Compute azimuth
            {
                using namespace raduk::sky;
                double ha  = Rad((lstNow - obj.ra) * 15.0);
                double dec = Rad(obj.dec);
                double lat = Rad(m_lat);
                double sinAlt = sin(lat)*sin(dec) + cos(lat)*cos(dec)*cos(ha);
                double cosAlt = sqrt(1.0 - sinAlt*sinAlt);
                double az = 0.0;
                if (cosAlt > 1e-6) {
                    double cosAz = (sin(dec) - sin(lat)*sinAlt) / (cos(lat)*cosAlt);
                    cosAz = cosAz < -1.0 ? -1.0 : (cosAz > 1.0 ? 1.0 : cosAz);
                    az = Deg(acos(cosAz));
                    if (sin(ha) > 0) az = 360.0 - az;
                }
                e.azDeg = (float)az;
            }

            // Scan from dusk (or now if already dark) to dawn in 10-min steps
            int    minsAbove  = 0;
            float  peakAlt    = -90.0f;
            double winStartJD = 0, winEndJD = 0;
            bool   inWindow   = false;

            double stepJD = 10.0 / 1440.0; // 10 minutes
            // Peak scan covers full dusk→dawn regardless of current time
            for (double t = duskJD; t < dawnJD; t += stepJD) {
                double lst = LSTFromJD(t);
                double alt = SkyObjectCatalog::CalcAlt(obj.ra, obj.dec, lst, m_lat);
                if ((float)alt > peakAlt) peakAlt = (float)alt;
            }
            // Remaining time scan starts from now (or dusk if not yet dark)
            for (double t = scanStart; t < dawnJD; t += stepJD) {
                double lst = LSTFromJD(t);
                double alt = SkyObjectCatalog::CalcAlt(obj.ra, obj.dec, lst, m_lat);
                if (alt >= 30.0) {
                    minsAbove += 10;
                    if (!inWindow) { winStartJD = t; inWindow = true; }
                    winEndJD = t + stepJD;
                }
            }
            e.peakAlt  = peakAlt;
            e.minsLeft = minsAbove;

            // Format imaging window as local time strings (UTC-7)
            if (minsAbove > 0) {
                auto jdToLocal = [](double jd, wchar_t* buf, int bufLen) {
                    double dayFrac = fmod(jd + 0.5 - 7.0/24.0, 1.0);
                    if (dayFrac < 0) dayFrac += 1.0;
                    int h = (int)(dayFrac * 24) % 24;
                    int m = (int)(dayFrac * 1440) % 60;
                    swprintf(buf, bufLen, L"%02d:%02d", h, m);
                };
                wchar_t s1[8], s2[8];
                jdToLocal(winStartJD, s1, 8);
                jdToLocal(winEndJD,   s2, 8);
                wchar_t win[20]; swprintf(win, 20, L"%s\u2013%s", s1, s2);
                char winA[24] = {};
                WideCharToMultiByte(CP_UTF8, 0, win, -1, winA, 24, nullptr, nullptr);
                e.windowStr = winA;
            } else {
                e.windowStr = "—";
            }

            entries.push_back(e);
        }

        // Sort: objects with time remaining first (most minutes first),
        // then planets always at top within their group
        std::sort(entries.begin(), entries.end(),
            [](const PlannerEntry& a, const PlannerEntry& b) {
                bool aP = (a.type == "Planet" || a.type == "Moon");
                bool bP = (b.type == "Planet" || b.type == "Moon");
                if (aP != bP) return aP > bP; // planets first
                return a.minsLeft > b.minsLeft;
            });

        return entries;
    }

    void PopulateTonightList() {
        if (!m_listTonight) return;
        m_tonightFilling = true;   // phase 163: these check changes are not the operator's
        ListView_DeleteAllItems(m_listTonight);
        m_plannerItems.clear();
        m_plannerItems = BuildPlannerList();

        for (int i = 0; i < (int)m_plannerItems.size(); i++) {
            const auto& e = m_plannerItems[i];

            // Col 0: name
            LVITEMW lvi = {};
            lvi.mask    = LVIF_TEXT;
            lvi.iItem   = i;
            lvi.iSubItem = 0;
            wchar_t wname[64];
            MultiByteToWideChar(CP_ACP, 0, e.name.c_str(), -1, wname, 64);
            lvi.pszText = wname;
            SendMessageW(m_listTonight, LVM_INSERTITEMW, 0, (LPARAM)&lvi);

            // Col 1: Alt now
            wchar_t alt[16];
            if (e.altNow < -5.0f) swprintf(alt, 16, L"below");
            else                   swprintf(alt, 16, L"%d°", (int)e.altNow);
            LVITEMW sub = {}; sub.mask = LVIF_TEXT; sub.iItem = i;
            sub.iSubItem = 1; sub.pszText = alt;
            SendMessageW(m_listTonight, LVM_SETITEMW, 0, (LPARAM)&sub);

            // Col 2: Best window
            wchar_t win[24];
            MultiByteToWideChar(CP_UTF8, 0, e.windowStr.c_str(), -1, win, 24);
            sub.iSubItem = 2; sub.pszText = win;
            SendMessageW(m_listTonight, LVM_SETITEMW, 0, (LPARAM)&sub);

            // Col 3: Mins left
            wchar_t mins[12];
            if (e.minsLeft == 0) swprintf(mins, 12, L"—");
            else                  swprintf(mins, 12, L"%dh%02d", e.minsLeft/60, e.minsLeft%60);
            sub.iSubItem = 3; sub.pszText = mins;
            SendMessageW(m_listTonight, LVM_SETITEMW, 0, (LPARAM)&sub);

            // Col 4: Peak alt
            // Phase 175.3: a target that passes within 3 degrees of the
            // zenith, where PLANET LOCK stops making image corrections.
            wchar_t peak[24];
            if (e.peakAlt >= 87.0) swprintf(peak, 24, L"%d° ZENITH", (int)e.peakAlt);
            else                   swprintf(peak, 24, L"%d°", (int)e.peakAlt);
            sub.iSubItem = 4; sub.pszText = peak;
            SendMessageW(m_listTonight, LVM_SETITEMW, 0, (LPARAM)&sub);

            // Col 5: Mag
            wchar_t magW[10]; swprintf(magW, 10, L"%.1f", e.mag);
            sub.iSubItem = 5; sub.pszText = magW;
            SendMessageW(m_listTonight, LVM_SETITEMW, 0, (LPARAM)&sub);

            if (IsNightTicked(e.name)) ListView_SetCheckState(m_listTonight, i, TRUE);
        }
        m_tonightFilling = false;
    }

    // ── P3.3: one place that decides where everything goes ────
    //
    // This panel had WS_SIZEBOX and no WM_SIZE handler, so it could be
    // dragged larger and every control stayed exactly where it was:
    // at 1000x1000 the whole interface sat in the left half of an
    // otherwise empty window. Being resizable into a broken state is
    // worse than not being resizable.
    //
    // The layout was already parameterised -- BuildControls takes a
    // width and a height and walks a single vertical column -- it was
    // simply only ever called once. So the arithmetic moves here and
    // BuildControls calls it, which means creation and resize cannot
    // drift apart: there is one copy and both paths use it.
    //
    // Everything stretches to the width. The object list takes
    // whatever height is left over, because that is where the content
    // is and the rest of the stack is fixed-height furniture.
    void LayoutControls(int w, int h) {
        if (!m_hwnd || w <= 0 || h <= 0) return;

        const int x  = 8;
        const int cw = w - 16;                  // the column's width
        if (cw < 120) return;                   // too narrow to mean anything

        // Row heights with room for descenders. m_fontPx + 3 was
        // enough at 12 px and clipped the bottom off "Alignment
        // points: 0" at 22, which is the sort of thing that only shows
        // up once the font actually starts moving.
        auto rowH = [](int px) { return (px * 3) / 2; };
        auto btnH = [](int px) { return px * 2; };

        // The stack has a natural minimum height, and taller rows made
        // it taller: at 464x661 the START SURVEY button went 29 px off
        // the bottom. Rather than refuse to be that small -- the saved
        // workspace already has it at 487x711 -- step the type down
        // until the fixed furniture fits. Twelve is the floor, below
        // which this stops being readable at all and the window is
        // simply too short for its contents.
        int px = h / 40;
        if (px < 15) px = 15;
        if (px > 24) px = 24;
        while (px > 12 && FixedStackHeight(px) > h) px--;
        ApplyFontPx(px);

        const int SH = rowH(m_fontPx);          // a label row
        const int BH = btnH(m_fontPx);          // a button
        const int TABH = BH + 4;

        auto place = [](HWND c, int px, int py, int pw, int ph) {
            if (c) SetWindowPos(c, nullptr, px, py, pw, ph,
                                SWP_NOZORDER | SWP_NOACTIVATE);
        };

        // ── Tab 0: GoTo ──
        int y = 4 + WindowChrome::CaptionFor(m_hwnd);
        place(m_tabCtrl, x, y, cw, TABH);
        y += TABH + 4;

        const int tabTop = y;

        place(m_hdrAlign, x, y, cw, SH);              y += SH + 2;
        place(m_lblAlignState, x, y, cw, SH * 2);     y += SH * 2 + 2;
        place(m_btnSolveAlign, x, y, cw, BH);         y += BH + 6;
        place(m_hdrCatalog, x, y, cw, SH);            y += SH + 4;

        const int searchLabW = m_fontPx * 4;
        place(m_lblSearch, x, y, searchLabW, SH);
        place(m_editSearch, x + searchLabW + 4, y - 2,
              cw - searchLabW - 4, BH);
        y += BH + 4;

        // Everything from here down is fixed height. Measure it, then
        // give the list the remainder -- a taller window should mean
        // more objects visible, not more empty space under the last
        // button.
        const bool goRuns = raduk::core::RigConfig::Get().goToRunsShown;   // 2026-12-06
        const int below = BH + 4 + 8            // GOTO SELECTED
                        + (goRuns ? BH + 4 : 0)          // RUNS row (182.1)
                        + (goRuns ? BH + 4 + 8 : 0)      // seeing, GOTO + RUNS
                        + SH + 4                // MANUAL COORDS
                        + BH + 4                // RA / DEC row
                        + BH + 8                // GOTO COORDS
                        + SH + 4                // PLATE SOLVE
                        + BH + 4 + 8            // SOLVE / SYNC
                        + SH + 4                // alignment points
                        + BH + 4                // STOP SLEW
                        + SH * 2 + 6            // status
                        + SH + 4                // SKY SURVEY
                        + SH * 2 + 4            // survey state
                        + BH + 8;               // START SURVEY
        int listH = h - y - below;
        if (listH < m_fontPx * 6) listH = m_fontPx * 6;
        place(m_listObjects, x, y, cw, listH);
        y += listH + 6;

        {
            const int mw = cw / 3;
            place(m_btnGoTo,    x, y, cw - mw - 4, BH + 4);
            place(m_btnMoonMap, x + cw - mw, y, mw, BH + 4);
        }
        y += BH + 4 + 8;
        if (goRuns) {   // Phase 182.1: the RUNS row, then the seeing option and GOTO + RUNS.
            const int rw = cw * 2 / 5, vw = cw / 5;
            place(m_comboRunsRule,   x, y - 2, rw, BH * 8);
            place(m_editRunsValue,   x + rw + 4, y - 2, vw - 4, BH);
            place(m_comboRunsWindow, x + rw + vw + 4, y - 2, cw - rw - vw - 4, BH * 8);
            y += BH + 4;
            const int sw = cw * 2 / 5;
            place(m_chkRunsSeeing, x, y, sw, BH);
            place(m_btnGoToRuns, x + sw + 4, y - 2, cw - sw - 4, BH + 4);
            y += BH + 4 + 8;
        }
        place(m_hdrManual, x, y, cw, SH);             y += SH + 4;

        const int coordLabW = m_fontPx * 4 + 6;
        const int halfW     = (cw - 6) / 2;
        place(m_lblRA,   x, y, coordLabW, SH);
        place(m_editRA,  x + coordLabW, y - 2, halfW - coordLabW, BH);
        place(m_lblDec,  x + halfW + 6, y, coordLabW, SH);
        place(m_editDec, x + halfW + 6 + coordLabW, y - 2,
              halfW - coordLabW, BH);
        y += BH + 4;

        place(m_btnGoToCoord, x, y, cw, BH);          y += BH + 8;
        place(m_hdrSolve, x, y, cw, SH);              y += SH + 4;

        const int hw = (cw - 4) / 2;
        place(m_btnSolve, x,          y, hw, BH + 4);
        place(m_btnSync,  x + hw + 4, y, hw, BH + 4);
        y += BH + 4 + 8;
        place(m_btnPushTo, x, y, cw, BH + 4);
        y += BH + 4 + 8;

        place(m_lblAlign, x, y, cw, SH);              y += SH + 4;

        // The stop button. Checked explicitly below, because a control
        // that moves off the bottom of its own window is the one defect
        // in this panel that would matter at the telescope.
        place(m_btnStop, x, y, cw, BH);               y += BH + 4;
        place(m_lblStatus, x, y, cw, SH * 2);         y += SH * 2 + 6;

        place(m_hdrSurvey, x, y, cw, SH);             y += SH + 4;
        place(m_lblSurvey, x, y, cw, SH * 2);         y += SH * 2 + 4;
        place(m_btnSurvey, x, y, cw, BH);

        // ── Tab 1: Tonight ──
        int ty = tabTop;
        const int passTopY = ty;
        place(m_lblTonightHdr, x, ty, cw, SH);        ty += SH + 4;
        // Phase 163: the list, GOTO, the two plan buttons, the plan and its
        // state line. The two lists share what is left, the objects more.
        {
            const int fixedBelow = (BH + 4) + 6 + (BH + 4) + 6 + 4 + (BH + 4) + 4 + SH + 8;   // 182.2: the edit row
            int both = h - ty - fixedBelow;
            if (both < m_fontPx * 12) both = m_fontPx * 12;
            const int tonightListH = both * 3 / 5;
            const int planListH = both - tonightListH;
            place(m_listTonight, x, ty, cw, tonightListH);
            ty += tonightListH + 4;
            place(m_btnGoToTonight, x, ty, cw, BH + 4);   ty += BH + 4 + 6;
            // 182.2: the default visit length, then the three plan buttons.
            const int lw = m_fontPx * 4;
            const int bx = x + lw + 6, bw = cw - lw - 6;
            const int hw3 = (bw - 12) / 3;
            place(m_editNightLen,  x, ty + 2, lw, BH);
            place(m_btnNightPlan,  bx, ty, hw3, BH + 4);
            place(m_btnNightRun,   bx + hw3 + 6, ty, hw3, BH + 4);
            place(m_btnNightPause, bx + 2 * (hw3 + 6), ty, bw - 2 * (hw3 + 6), BH + 4);
            ty += BH + 4 + 6;
            place(m_listNightPlan, x, ty, cw, planListH);   ty += planListH + 4;
            {   // 182.2: the selected visit's length or end, SET, REMOVE.
                const int ew = cw * 2 / 5, sw = (cw - ew - 12) / 2;
                place(m_editNightVisit,   x, ty + 2, ew, BH);
                place(m_btnNightSet,      x + ew + 6, ty, sw, BH + 4);
                place(m_btnNightRemove,   x + ew + sw + 12, ty, cw - ew - sw - 12, BH + 4);
                ty += BH + 4 + 4;
            }
            place(m_lblNightState, x, ty, cw, SH);
        }

        // Phase 116: the same stretch of panel as the Tonight tab.
        {
            int py = passTopY;
            place(m_lblPassHdr, x, py, cw, SH);      py += SH + 4;
            const int foot = 6 * (BH + 8) + SH + 8;
            int lh = h - 8 - py - foot;
            if (lh < 100) lh = 100;
            place(m_listPasses, x, py, cw, lh);      py += lh + 4;
            place(m_btnPassUpdate, x, py, cw, BH + 4); py += BH + 8;
            place(m_btnPassPlan,   x, py, cw, BH + 4); py += BH + 8;
            place(m_btnPassRun,    x, py, cw, BH + 4); py += BH + 8;
            place(m_btnPassTrack,  x, py, cw, BH + 4); py += BH + 8;
            {
                const int fw = m_fontPx * 7;
                place(m_editTarget, x, py, cw - fw - 4, BH + 4);
                place(m_btnFollow, x + cw - fw, py, fw, BH + 4);
                py += BH + 8;
                place(m_btnMotion, x, py, cw, BH + 4);
                py += BH + 8;
            }
            place(m_lblPassState,  x, py, cw, SH);
        }

        // Phase 190.1: the Transits tab, the same stretch again.
        {
            int py = passTopY;
            place(m_lblTransitHdr, x, py, cw, SH);     py += SH + 4;
            const int foot = 3 * (BH + 8) + 2 * SH + 8;
            int lh = h - 8 - py - foot;
            if (lh < 100) lh = 100;
            place(m_listTransits, x, py, cw, lh);      py += lh + 4;
            place(m_btnTransitFind, x, py, cw, BH + 4); py += BH + 8;
            place(m_btnTransitArm,  x, py, cw, BH + 4); py += BH + 8;
            place(m_btnTransitMap,  x, py, cw, BH + 4); py += BH + 8;
            place(m_lblTransitState, x, py, cw, 2 * SH);
        }

        ScaleListColumns(cw);

        // Repaint the background. Static controls do not erase behind
        // themselves when they move, so the old text stays on the
        // parent and the heading reads as two overlapping copies of
        // itself -- which is exactly what the first pass looked like.
        InvalidateRect(m_hwnd, nullptr, TRUE);
    }

    // List columns in proportion to the width. The object name is what
    // the list is read for, so it takes the slack -- at the old fixed
    // 160 px a wider window just left dead space to the right of Dec.
    void ScaleListColumns(int cw) {
        if (m_listObjects) {
            const int fixed[] = { 0, 50, 40, 70, 70 };
            const double k = (double)m_fontPx / 12.0;
            int used = 0;
            for (int i = 1; i < 5; i++) used += (int)(fixed[i] * k);
            int name = cw - used - 24;             // 24: scrollbar + edges
            if (name < (int)(90 * k)) name = (int)(90 * k);
            ListView_SetColumnWidth(m_listObjects, 0, name);
            for (int i = 1; i < 5; i++)
                ListView_SetColumnWidth(m_listObjects, i, (int)(fixed[i] * k));
        }
        // Phase 163: the plan. Times and state fixed, the reason takes the rest.
        if (m_listNightPlan) {
            const int fixed[] = { 44, 80, 70, 110 };
            const double k = (double)m_fontPx / 12.0;
            int used = 0;
            for (int i = 0; i < 4; i++) {
                ListView_SetColumnWidth(m_listNightPlan, i, (int)(fixed[i] * k));
                used += (int)(fixed[i] * k);
            }
            int why = cw - used - 24;
            if (why < (int)(160 * k)) why = (int)(160 * k);
            ListView_SetColumnWidth(m_listNightPlan, 4, why);
        }
        if (m_listTonight) {
            const int fixed[] = { 0, 38, 90, 48, 40, 36 };
            const double k = (double)m_fontPx / 12.0;
            int used = 0;
            for (int i = 1; i < 6; i++) used += (int)(fixed[i] * k);
            int name = cw - used - 24;
            if (name < (int)(90 * k)) name = (int)(90 * k);
            ListView_SetColumnWidth(m_listTonight, 0, name);
            for (int i = 1; i < 6; i++)
                ListView_SetColumnWidth(m_listTonight, i, (int)(fixed[i] * k));
        }
    }

    // What the stack needs vertically at a given type size, with the
    // object list at its minimum. Kept beside LayoutControls and in
    // the same terms, because the two disagreeing is how a button ends
    // up off the bottom of the window.
    int FixedStackHeight(int px) const {
        const int SH = (px * 3) / 2;
        const int BH = px * 2;
        const int top = 4 + (BH + 4) + 4        // tab strip
                      + SH + 2                  // ALIGNMENT
                      + SH * 2 + 2              // align state
                      + BH + 6                  // solve-to-align
                      + SH + 4                  // OBJECT CATALOG
                      + BH + 4;                 // search row
        const int below = (BH + 4 + 8)          // GOTO SELECTED
                        + (SH + 4)              // MANUAL COORDS
                        + (BH + 4)              // RA / DEC
                        + (BH + 8)              // GOTO COORDS
                        + (SH + 4)              // PLATE SOLVE
                        + (BH + 4 + 8)          // SOLVE / SYNC
                        + (SH + 4)              // alignment points
                        + (BH + 4)              // STOP SLEW
                        + (SH * 2 + 6)          // status
                        + (SH + 4)              // SKY SURVEY
                        + (SH * 2 + 4)          // survey state
                        + (BH + 8);             // START SURVEY
        return top + (px * 6) + 6 + below;      // + the list's minimum
    }

    // One font for every control, scaled off the window height, the
    // same way Help and the AI panel do it.
    void ApplyFontPx(int px) {
        if (m_uiFont && px == m_fontPx) return;
        m_fontPx = px;

        HFONT old = m_uiFont;
        m_uiFont = CreateFontW(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        if (!m_uiFont) { m_uiFont = old; return; }

        EnumChildWindows(m_hwnd, [](HWND c, LPARAM lp) -> BOOL {
            SendMessageW(c, WM_SETFONT, (WPARAM)lp, TRUE);
            return TRUE;
        }, (LPARAM)m_uiFont);

        // After the controls have taken the new one, never before.
        if (old) DeleteObject(old);
    }

    void ShowTab(int tab) {
        m_activeTab = tab;
        // Tab 0: GoTo controls
        bool g = (tab == 0);
        auto setVis = [](HWND h, bool v) { if (h) ShowWindow(h, v ? SW_SHOW : SW_HIDE); };
        setVis(m_editSearch,    g);
        setVis(m_listObjects,   g);
        setVis(m_btnGoTo,       g);
        setVis(m_btnMoonMap,    g);
        // 2026-12-06: hidden unless rig.ini GoToRunsShown=1 (RUN on the
        // OUTPUT tab needs no GoTo, and no alignment).
        const bool gr = g && raduk::core::RigConfig::Get().goToRunsShown;
        for (HWND h : { m_comboRunsRule, m_editRunsValue, m_comboRunsWindow, m_chkRunsSeeing, m_btnGoToRuns })
            setVis(h, gr);   // phase 182.1
        setVis(m_editRA,        g);
        setVis(m_editDec,       g);
        setVis(m_btnGoToCoord,  g);
        setVis(m_btnSolve,      g);
        setVis(m_btnPushTo,     g);
        setVis(m_btnSync,       g);
        setVis(m_btnStop,       g);
        setVis(m_lblStatus,     g);
        setVis(m_lblAlign,      g);
        setVis(m_lblAlignState, g);
        setVis(m_btnSolveAlign, g);
        // Phase 163: the labels and the survey too. They were never
        // hidden; the Tonight list used to cover them, and the night
        // plan's layout no longer does.
        for (HWND h : { m_hdrAlign, m_hdrCatalog, m_lblSearch, m_hdrManual, m_lblRA, m_lblDec,
                        m_hdrSolve, m_hdrSurvey, m_lblSurvey, m_btnSurvey })
            setVis(h, g);
        // Tab 1: Tonight planner
        bool t = (tab == 1);
        setVis(m_listTonight,      t);
        setVis(m_btnGoToTonight,   t);
        setVis(m_lblTonightHdr,    t);
        setVis(m_btnNightPlan,     t);   // phase 163
        for (HWND hh : { m_editNightLen, m_editNightVisit, m_btnNightSet, m_btnNightRemove })
            setVis(hh, t);               // phase 182.2
        setVis(m_btnNightRun,      t);
        setVis(m_btnNightPause,    t);
        setVis(m_listNightPlan,    t);
        setVis(m_lblNightState,    t);
        if (t) { PopulateTonightList(); RefreshNightPlan(); }
        // Tab 2: Satellite passes
        bool p = (tab == 2);
        setVis(m_lblPassHdr,  p);
        setVis(m_listPasses,  p);
        setVis(m_btnPassUpdate, p);
        setVis(m_btnPassTrack,  p);
        setVis(m_btnPassPlan,   p);
        setVis(m_btnPassRun,    p);
        setVis(m_editTarget,    p);
        setVis(m_btnFollow,     p);
        setVis(m_btnMotion,     p);
        setVis(m_lblPassState,  p);
        if (p && m_sat.Rows().empty() && !m_sat.Busy())
            m_sat.Refresh(SiteObserver(), SatLimits(), false);
        // Tab 3: satellite transits (phase 190.1)
        bool tr = (tab == 3);
        for (HWND hh : { m_lblTransitHdr, m_listTransits, m_btnTransitFind,
                         m_btnTransitArm, m_btnTransitMap, m_lblTransitState })
            setVis(hh, tr);
        if (tr && !m_transitSearched && !m_transits.Busy()) FindTransits();
    }

    // Drained from both ticks, so the log and the list keep moving with
    // the panel hidden: a pass does not wait for anyone to open it.
    void SatTick() {
        if (m_onLog)
            for (const auto& s : m_sat.TakeMessages()) m_onLog(s);
        if (m_sat.TakeFresh()) {
            PopulatePasses();
            // Phase 131: a map FOLLOW that was waiting for these.
            if (!m_pendingSatFollow.empty()) {
                const std::string n = m_pendingSatFollow;
                m_pendingSatFollow.clear();
                FollowSatellite(n);
            }
        }
        PlanTick();
        FollowTick();
        TransitTick();
        if (m_lblPassState) {
            std::string st = m_sat.Busy() ? "Working out passes..."
                                          : m_sat.Status();
            // Phase 223.0: how old the elements behind the list are.
            {
                auto& net = raduk::core::NetPolicy::Get();
                const bool off = net.Configured() || net.DetectedDown((int64_t)GetTickCount64());
                const auto ea = raduk::core::SatDesk::ElementsAge();
                const int64_t nowU = (int64_t)time(nullptr);
                // In full on its own; beside a status, in short so the line fits.
                if (st.empty()) st = raduk::core::AgeLine(ea, nowU, off);
                else st += "  \xC2\xB7  elements " + (raduk::core::AgeKnown(ea)
                                   ? raduk::core::AgeWords(raduk::core::AgeSec(ea, nowU)) + " old"
                                   : std::string("not fetched yet"));
            }
            if (st != m_passStateShown) {
                m_passStateShown = st;
                wchar_t w[400];
                if (MultiByteToWideChar(CP_UTF8, 0, st.c_str(), -1, w, 400) <= 0) w[0] = 0;
                SetWindowTextW(m_lblPassState, w);
            }
        }
        if (m_plan.Running() != m_planShown && m_btnPassRun) {
            m_planShown = m_plan.Running();
            SetWindowTextW(m_btnPassRun, m_planShown ? L"STOP THE PLAN"
                                                     : L"RUN THE PLAN");
        }
        const bool on = m_sat.Tracking();
        if (on != m_passTrackShown && m_btnPassTrack) {
            m_passTrackShown = on;
            SetWindowTextW(m_btnPassTrack, on ? L"STOP TRACKING"
                                              : L"TRACK SELECTED PASS");
        }
    }

    // ── Phase 190.1: satellite transits ───────────────────────
    //
    // From the cached elements (the Passes tab's UPDATE ELEMENTS keeps them
    // fresh), for rig.ini's TransitSatellites over TransitDays.
    void FindTransits() {
        const auto& r = raduk::core::RigConfig::Get();
        m_transitSearched = true;
        auto cats = raduk::core::ParseTransitCatalogs(r.transitSatellites);
        if (cats.empty()) cats = raduk::core::ParseTransitCatalogs(raduk::core::kTransitDefaultSatellites);
        m_transitDays = raduk::core::ClampTransitDays(r.transitDays);
        m_transits.Refresh(raduk::core::SatDesk::ReadElements(), std::move(cats), SiteObserver(),
                           raduk::sky::PreciseJdNow(), m_transitDays, r.satMinAltDeg);
    }

    void TransitTick() {
        if (m_transits.TakeFresh()) {
            const auto res = m_transits.Result();
            char b[200];
            int crossing = 0;
            for (const auto& row : res.rows) if (row.ev.crossing) ++crossing;
            snprintf(b, sizeof b, "%d crossings and %d near misses in %.4g days, %d satellites searched",
                     crossing, (int)res.rows.size() - crossing, m_transitDays, res.searched);
            m_transitStatus = b;
            if (!res.missing.empty()) {
                m_transitStatus += "; not in the elements:";
                for (int c : res.missing) m_transitStatus += " " + std::to_string(c);
                m_transitStatus += " (UPDATE ELEMENTS on Passes)";
            }
            if (!SiteObserver().set) m_transitStatus = "Set the observing site first: transits are only good for one place";
            if (m_onLog) m_onLog("[TRANSIT] " + m_transitStatus);
            PopulateTransits();
        }
        if (m_lblTransitState) {
            std::string st = m_transits.Busy() ? std::string("Looking for transits...")
                           : !m_transitRunText.empty() ? m_transitRunText : m_transitStatus;
            if (!m_transitNote.empty()) st = m_transitNote + "\n" + st;
            if (st != m_transitStateShown) {
                m_transitStateShown = st;
                wchar_t w[400];
                MultiByteToWideChar(CP_UTF8, 0, st.c_str(), -1, w, 400);
                SetWindowTextW(m_lblTransitState, w);
            }
        }
    }

    void PopulateTransits() {
        if (!m_listTransits) return;
        ListView_DeleteAllItems(m_listTransits);
        m_transitRows = m_transitStandIn;
        for (const auto& row : m_transits.Result().rows) m_transitRows.push_back(row);
        std::stable_sort(m_transitRows.begin(), m_transitRows.end(),
                         [](const raduk::core::TransitRow& a, const raduk::core::TransitRow& b) {
                             return a.ev.jd < b.ev.jd; });
        if (m_transitRows.size() > 200) m_transitRows.resize(200);
        auto cell = [&](int row, int col, const std::string& text) {
            wchar_t w[96];
            MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, w, 96);
            LVITEMW li = {};
            li.iSubItem = col;
            li.pszText  = w;
            if (col == 0) {
                li.mask  = LVIF_TEXT;
                li.iItem = row;
                SendMessageW(m_listTransits, LVM_INSERTITEMW, 0, (LPARAM)&li);
            } else {
                SendMessageW(m_listTransits, LVM_SETITEMTEXTW, row, (LPARAM)&li);
            }
        };
        int row = 0;
        for (const auto& r : m_transitRows) {
            const time_t tt = (time_t)((r.ev.jd - 2440587.5) * 86400.0);
            struct tm lt;
            localtime_s(&lt, &tt);
            char when[32], alt[16];
            strftime(when, sizeof when, "%a %H:%M:%S", &lt);
            snprintf(alt, sizeof alt, "%.0f", r.ev.altDeg);
            cell(row, 0, when);
            cell(row, 1, r.sat);
            cell(row, 2, raduk::core::TransitWhatText(r));
            cell(row, 3, raduk::core::TransitMissText(r.ev));
            cell(row, 4, raduk::core::TransitDriveText(r.ev));
            cell(row, 5, alt);
            ++row;
        }
    }

    // The selected row, or with none selected the soonest still to come.
    const raduk::core::TransitRow* SelectedTransit() const {
        const int sel = m_listTransits ? ListView_GetNextItem(m_listTransits, -1, LVNI_SELECTED) : -1;
        if (sel >= 0 && sel < (int)m_transitRows.size()) return &m_transitRows[sel];
        const double now = raduk::sky::PreciseJdNow();
        for (const auto& r : m_transitRows) if (r.ev.jd > now) return &r;
        return nullptr;
    }

    void ToggleTransitArm() {
        m_transitNote.clear();
        if (m_transitArmedShown) {
            if (m_onTransitCancel) m_onTransitCancel();
            return;
        }
        const raduk::core::TransitRow* r = SelectedTransit();
        if (!r) { m_transitNote = "No transit to arm: FIND TRANSITS first"; return; }
        const std::string sat = r->sat;
        const std::string why = m_onTransitArm ? m_onTransitArm(*r) : std::string("not available");
        if (!why.empty()) {
            m_transitNote = "Not armed: " + why;
            if (m_onLog) m_onLog("[TRANSIT] not armed: " + why);
            return;
        }
        // Armed: the button turns to DISARM now, not at the next one-second
        // tick, so a second press straight away disarms instead of arming twice.
        SetTransitState(true, "Armed: " + sat);
    }

    void OpenTransitMap() {
        m_transitNote.clear();
        const raduk::core::TransitRow* r = SelectedTransit();
        if (!r) { m_transitNote = "No transit selected"; return; }
        const auto site = SiteObserver();
        if (!site.set) { m_transitNote = "Set the observing site first"; return; }
        if (!r->ev.driveSolved)
            m_transitNote = "No drive worked out for that one: the map shows this site";
        const std::string url = raduk::core::TransitMapUrl(site, r->ev);
        if (m_onOpenUrl) m_onOpenUrl(url);
    }

    void PopulatePassesIfShown(int tab) {
        if (tab == 2 && m_passRows.empty()) PopulatePasses();
    }

    void PopulatePasses() {
        if (!m_listPasses) return;
        ListView_DeleteAllItems(m_listPasses);
        m_passRows = m_sat.Rows();
        if (m_passRows.size() > 200) m_passRows.resize(200);
        auto cell = [&](int row, int col, const wchar_t* text) {
            LVITEMW li = {};
            li.iSubItem = col;
            li.pszText  = const_cast<wchar_t*>(text);
            if (col == 0) {
                li.mask  = LVIF_TEXT;
                li.iItem = row;
                SendMessageW(m_listPasses, LVM_INSERTITEMW, 0, (LPARAM)&li);
            } else {
                SendMessageW(m_listPasses, LVM_SETITEMTEXTW, row, (LPARAM)&li);
            }
        };
        int row = 0;
        for (const auto& r : m_passRows) {
            // Local time, off the Julian date.
            const double unix = (r.pass.riseJd - 2440587.5) * 86400.0;
            const time_t tt = (time_t)unix;
            struct tm lt;
            localtime_s(&lt, &tt);
            wchar_t name[64], when[16], peak[16], rate[16], lit[8];
            MultiByteToWideChar(CP_UTF8, 0, r.name.c_str(), -1, name, 64);
            swprintf(when, 16, L"%02d:%02d", lt.tm_hour, lt.tm_min);
            swprintf(peak, 16, L"%.0f\xB0", r.pass.peakAlt);
            swprintf(rate, 16, L"%.2f", r.pass.peakAzRate);
            swprintf(lit, 8, L"%ls", r.pass.visible ? L"yes" : L"no");
            cell(row, 0, when);
            cell(row, 1, name);
            cell(row, 2, peak);
            cell(row, 3, rate);
            cell(row, 4, lit);
            ++row;
        }
    }

    // ── Phase 118: the night's queue ───────────────────────────
    //
    static raduk::core::SatPlanOptions SatPlanSettings() {
        const auto& r = raduk::core::RigConfig::Get();
        raduk::core::SatPlanOptions o;
        o.slewDegPerSec = r.satSlewDegPerSec;
        o.settleSec     = r.satSettleSec;
        o.marginSec     = r.satBufferSec;
        return o;
    }

    // The ticked rows are the plan. PLAN THE NIGHT ticks the best set
    // from now on; after that they are the operator's to change.
    std::vector<int> TickedPasses() const {
        std::vector<int> out;
        for (int i = 0; i < (int)m_passRows.size(); ++i)
            if (ListView_GetCheckState(m_listPasses, i)) out.push_back(i);
        return out;
    }

    void PlanTheNight() {
        double alt = 45.0, az = 180.0;
        MountAltAzCached(alt, az);
        const raduk::core::SatPlanOptions o = SatPlanSettings();
        const auto plan = raduk::core::BuildSatPlan(
            m_passRows, raduk::sky::PreciseJdNow(), alt, az, o);
        for (int i = 0; i < (int)m_passRows.size(); ++i)
            ListView_SetCheckState(m_listPasses, i, FALSE);
        for (int i : plan) ListView_SetCheckState(m_listPasses, i, TRUE);
        if (m_onLog) {
            char b[120];
            snprintf(b, sizeof(b), "Satellite plan: %d passes from now on.",
                     (int)plan.size());
            m_onLog(b);
        }
    }

    void ToggleSatPlan() {
        if (m_plan.Running()) { StopSatellite("stopped by the operator"); return; }
        const auto plan = TickedPasses();
        if (plan.empty()) { ShowPassNote("Tick some passes, or press PLAN THE NIGHT"); return; }
        const raduk::core::SatPlanOptions o = SatPlanSettings();
        const int clash = raduk::core::FirstSatConflict(m_passRows, plan, o);
        if (clash >= 0) {
            ShowPassNote(m_passRows[plan[clash]].name +
                         " starts too soon after the one before it");
            return;
        }
        m_planRows = m_passRows;
        m_plan.Begin(m_planRows, plan, o);
        if (m_onLog) {
            char b[120];
            snprintf(b, sizeof(b), "Satellite plan running: %d passes.",
                     m_plan.Total());
            m_onLog(b);
        }
    }

    // Runs on the UI thread at the tick's pace, which is ample: the plan
    // starts each pass a minute or more ahead.
    void PlanTick() {
        if (!m_plan.Running()) return;
        const bool flying = m_sat.Tracking();
        const auto outcome = flying ? raduk::core::SatOutcome::None
                                    : m_sat.TakeOutcome();
        double alt = 45.0, az = 180.0;
        MountAltAzCached(alt, az);
        const auto s = m_plan.Tick(raduk::sky::PreciseJdNow(), alt, az,
                                   flying, outcome);
        using Step = raduk::core::SatPlanRunner::Step;
        if (s.kind == Step::Start) {
            const auto& r = m_planRows[s.index];
            if (!StartPass(r)) m_plan.Refused();
        } else if (s.kind == Step::Finished && m_onLog) {
            char b[200];
            snprintf(b, sizeof(b), "Satellite plan finished: %d of %d captured"
                     "%s%s.", m_plan.Captured(), m_plan.Total(),
                     m_plan.Why().empty() ? "" : ", ", m_plan.Why().c_str());
            m_onLog(b);
        }
    }

    // GetRADec answers from the poll thread's cache. GetAltAz is a serial
    // round trip, and this is the UI thread.
    void MountAltAzCached(double& alt, double& az) {
        double ra = 0.0, dec = 0.0;
        if (m_mount && m_mount->IsConnected() && m_mount->GetRADec(ra, dec))
            raduk::core::RADecToAltAzNow(ra, dec, alt, az);
    }

    // ── Phase 121: follow anything JPL Horizons predicts ───────
    void RequestFollow() {
        if (m_sat.Tracking()) { m_sat.StopTrack("stopped by the operator"); return; }
        if (m_plan.Running()) { ShowPassNote("The plan is running"); return; }
        wchar_t w[96] = {};
        GetWindowTextW(m_editTarget, w, 96);
        char a[96] = {};
        WideCharToMultiByte(CP_UTF8, 0, w, -1, a, 96, nullptr, nullptr);
        std::string target(a);
        while (!target.empty() && target.back() == ' ') target.pop_back();
        if (target.empty()) { ShowPassNote("Type a JPL target first"); return; }
        if (m_sat.Fetching()) return;
        m_sat.FetchTarget(target);
        ShowPassNote("Asking JPL Horizons...");
        if (m_onLog) m_onLog("Target: asking JPL Horizons for " + target + ".");
    }

    // Phase 122. The preflight runs first because it is what hands over
    // tonight's guide calibration, and this cannot work without one.
    void RequestMotion() {
        if (m_sat.Tracking()) { m_sat.StopTrack("stopped by the operator"); return; }
        if (m_plan.Running()) { ShowPassNote("The plan is running"); return; }
        if (m_mosaic.Running()) { ShowPassNote("A mosaic is running"); return; }
        raduk::sky::SatPassInfo none;
        if (m_satPreflight) {
            const std::string why = m_satPreflight(none);
            if (!why.empty()) { ShowPassNote(why); return; }
        }
        if (const char* why = m_sat.StartMotion(m_mount, SiteObserver(), SatLimits())) {
            ShowPassNote(why);
            if (m_onLog) m_onLog(std::string("Not following: ") + why);
            return;
        }
        if (m_onLog) m_onLog("Moving target: following what is in the frame.");
    }

    void FollowTick() {
        auto e = m_sat.TakeFetched();
        if (!e) return;
        if (!e->ok) {
            if (m_onLog) m_onLog("Target not followed: " + e->why);
            ShowPassNote(e->why);
            return;
        }
        const auto lim = SatLimits();
        const auto site = SiteObserver();
        const raduk::sky::SatPassInfo w = raduk::sky::EphemWindow(
            *e, site, raduk::sky::PreciseJdNow() + 30.0 / 86400.0, lim);
        if (!w.trackable) {
            ShowPassNote(e->name + " is not in the tracking band in the next 12 hours");
            if (m_onLog) m_onLog("Target not followed: " + e->name +
                                 " is not in the tracking band in the next 12 hours.");
            return;
        }
        if (m_onLog) {
            char b[240];
            snprintf(b, sizeof(b), "%s: in the band for %.0f min from now+%.0f min, "
                     "peak %.0f deg at %.0f km, sky rate up to %.3f deg/s.",
                     e->name.c_str(), (w.trackEndJd - w.trackStartJd) * 1440.0,
                     (w.trackStartJd - raduk::sky::PreciseJdNow()) * 1440.0,
                     w.peakAlt, w.peakRangeKm, w.peakSkyRate);
            m_onLog(b);
        }
        if (m_mosaic.Running()) { ShowPassNote("A mosaic is running"); return; }
        if (m_satPreflight) {
            const std::string why = m_satPreflight(w);
            if (!why.empty()) { ShowPassNote(why); return; }
        }
        if (const char* why = m_sat.StartFollow(m_mount, e, w, site, lim)) {
            ShowPassNote(why);
            return;
        }
        m_currentTarget = e->name;
        if (m_onTargetChanged) m_onTargetChanged(e->name);
    }

    void ShowPassNote(const std::string& why) {
        wchar_t w[200];
        MultiByteToWideChar(CP_UTF8, 0, why.c_str(), -1, w, 200);
        raduk::core::ProbeW("[STATUS]", w);
        if (m_lblPassState) SetWindowTextW(m_lblPassState, w);
        m_passStateShown.clear();
    }

public:
    // ── Phase 163: the night plan for planets and stars ────────
    //
    // The ticks are kept here, by name, because the Tonight list is
    // rebuilt every time the tab opens. Every change of them comes in as
    // a command through main.cpp, so Dash, a scenario and a click on the
    // box all do the same thing.
    void SetNightPlanCommand(std::function<void(const std::string&, const std::string&)> cb) {
        m_onNightCmd = std::move(cb);
    }
    void SetNightPlanModel(raduk::app::NightPlanController* m) { m_nightModel = m; RefreshNightPlan(); }

    // Phase 182.2: the length box beside PLAN TONIGHT; 0 is ALL.
    void SetNightPlanLength(double minutes) {
        if (!m_editNightLen) return;
        wchar_t w[16];
        if (minutes > 0.0) swprintf(w, 16, L"%.0f", minutes);
        else               wcscpy_s(w, L"ALL");
        SetWindowTextW(m_editNightLen, w);
    }
    static std::string EditText(HWND h) {
        if (!h) return std::string();
        wchar_t w[64] = {};
        GetWindowTextW(h, w, 64);
        char a[128] = {};
        WideCharToMultiByte(CP_UTF8, 0, w, -1, a, 127, nullptr, nullptr);
        return a;
    }

    const std::vector<std::string>& NightTicked() const { return m_nightTicked; }
    bool IsNightTicked(const std::string& n) const {
        for (const auto& t : m_nightTicked) if (_stricmp(t.c_str(), n.c_str()) == 0) return true;
        return false;
    }
    // The catalogue's own spelling of a name, or "" when there is none.
    std::string CatalogName(const std::string& n) const {
        for (const auto& o : m_catalog.Objects())
            if (_stricmp(o.name.c_str(), n.c_str()) == 0) return o.name;
        return std::string();
    }
    // False when there is no such object.
    bool SetNightTick(const std::string& name, bool on) {
        const std::string n = CatalogName(name);
        if (n.empty()) return false;
        auto it = std::find_if(m_nightTicked.begin(), m_nightTicked.end(),
            [&](const std::string& t) { return _stricmp(t.c_str(), n.c_str()) == 0; });
        if (on && it == m_nightTicked.end()) m_nightTicked.push_back(n);
        if (!on && it != m_nightTicked.end()) m_nightTicked.erase(it);
        SyncTonightChecks();
        return true;
    }
    void ClearNightTicks() { m_nightTicked.clear(); SyncTonightChecks(); }

    // Planets and stars that reach 45 deg between now and dawn, for Dash's
    // picker. Worked out at most once a minute.
    const std::vector<std::string>& NightCandidates() {
        const double now = raduk::sky::PreciseJdNow();
        if (!m_nightCandidates.empty() && now - m_nightCandidatesJd < 60.0 / 86400.0)
            return m_nightCandidates;
        m_nightCandidatesJd = now;
        m_nightCandidates.clear();
        const double end = NightPlanEndJd();
        for (const auto& o : m_catalog.Objects()) {
            if (!o.isPlanet() && o.type != "Star") continue;
            for (double t = now; t < end; t += 10.0 / 1440.0) {
                double ra = 0, dec = 0;
                if (!PositionAt(o, t, ra, dec)) break;
                if (raduk::sky::SkyObjectCatalog::CalcAlt(ra, dec, LSTFromJD(t), m_lat) >=
                    raduk::core::NIGHT_GOOD_DEG) {
                    m_nightCandidates.push_back(o.name);
                    break;
                }
            }
        }
        return m_nightCandidates;
    }

    // The plan runs from now to the next astronomical dawn.
    double NightPlanEndJd() const { return AstroDawnJD(AstroDuskJD()); }

    // Altitude worked out from the catalogue and the site, not the mount.
    double ComputedAltNow(const std::string& name) const {
        const double jd = raduk::sky::PreciseJdNow();
        for (const auto& o : m_catalog.Objects()) {
            if (_stricmp(o.name.c_str(), name.c_str()) != 0) continue;
            double ra = 0, dec = 0;
            if (!PositionAt(o, jd, ra, dec)) return -90.0;
            return raduk::sky::SkyObjectCatalog::CalcAlt(ra, dec, LSTFromJD(jd), m_lat);
        }
        return -90.0;
    }

    // The ticked targets planned from now, around the ticked passes, to
    // astronomical dawn or `maxHours` from now if that is sooner.
    // One target's place, and the Sun's, at `jd`, from the catalogue and
    // the site (phase 163; shared with the edits of 182.2).
    raduk::core::NightSample NightSampleOf(const raduk::sky::SkyObject& o, double jd) const {
        using namespace raduk::sky;
        const double d2r = 3.14159265358979 / 180.0;
        raduk::core::NightSample s;
        double ra = 0, dec = 0;
        if (!PositionAt(o, jd, ra, dec)) return s;
        const double lst = LSTFromJD(jd);
        s.altDeg = SkyObjectCatalog::CalcAlt(ra, dec, lst, m_lat);
        // Azimuth from north through east, for the slew to it (163b).
        {
            const double ha = (lst - ra) * 15.0 * d2r, de = dec * d2r, la = m_lat * d2r;
            const double az = std::atan2(-std::cos(de) * std::sin(ha),
                                         std::sin(de) * std::cos(la) - std::cos(de) * std::sin(la) * std::cos(ha));
            s.azDeg = std::fmod(az / d2r + 360.0, 360.0);
        }
        double sra = 0, sdec = 0;
        SunRADec(jd, sra, sdec);
        s.sunAltDeg = SkyObjectCatalog::CalcAlt(sra, sdec, lst, m_lat);
        const double c = std::sin(dec * d2r) * std::sin(sdec * d2r) +
                         std::cos(dec * d2r) * std::cos(sdec * d2r) * std::cos((ra - sra) * 15.0 * d2r);
        s.sunSepDeg = std::acos((std::max)(-1.0, (std::min)(1.0, c))) / d2r;
        return s;
    }

    // Phase 182.2: one target's sampler, for a visit edited by hand. With
    // no such object every minute reads as below the horizon.
    raduk::core::NightTargetSampler NightSamplerFor(const std::string& name) const {
        for (const auto& o : m_catalog.Objects())
            if (_stricmp(o.name.c_str(), name.c_str()) == 0) {
                const raduk::sky::SkyObject copy = o;
                return [this, copy](double jd) { return NightSampleOf(copy, jd); };
            }
        return [](double) { return raduk::core::NightSample{}; };
    }

    // Phase 182.2: `wantMin` gives a target's own length (0 the default,
    // below 0 its whole window).
    raduk::core::NightPlan BuildNightPlanFor(const std::vector<std::string>& names,
                                             const raduk::core::NightPlanOptions& opt,
                                             double maxHours = 0.0,
                                             std::function<double(const std::string&)> wantMin = {}) {
        using namespace raduk::sky;
        RefreshSky();
        std::vector<raduk::core::NightTarget> targets;
        std::vector<const SkyObject*> objs;
        for (const auto& n : names) {
            const SkyObject* found = nullptr;
            for (const auto& o : m_catalog.Objects())
                if (_stricmp(o.name.c_str(), n.c_str()) == 0) { found = &o; break; }
            raduk::core::NightTarget t;
            t.name = found ? found->name : n;
            if (wantMin) t.visitMin = wantMin(t.name);
            if (!found) { t.plannable = false; t.notPlannable = "not in the catalogue"; }
            else if (found->type == "Moon" || found->isLunarFeature()) {
                t.plannable = false; t.notPlannable = "the Moon has its own map (MOON MAP)";
            } else if (!found->isPlanet() && found->type != "Star") {
                t.plannable = false; t.notPlannable = "not a planet or a star";
            }
            targets.push_back(t);
            objs.push_back(found);
        }
        raduk::core::NightSampler sampler = [&](int i, double jd) {
            const SkyObject* o = objs[(size_t)i];
            return o ? NightSampleOf(*o, jd) : raduk::core::NightSample{};
        };
        // Ticked passes, from the Passes tab, are kept clear.
        std::vector<raduk::core::NightBusy> busy;
        if (m_listPasses)
            for (int i : TickedPasses())
                busy.push_back({m_passRows[(size_t)i].pass.trackStartJd,
                                m_passRows[(size_t)i].pass.trackEndJd, m_passRows[(size_t)i].name});
        const double now = PreciseJdNow();
        double end = NightPlanEndJd();
        if (maxHours > 0.0 && now + maxHours / 24.0 < end) end = now + maxHours / 24.0;
        // Phase 163b: the first slew is from where the tube is now. With
        // no mount it is allowed the longest there can be.
        raduk::core::NightPlanOptions o = opt;
        if (m_mount && m_mount->IsConnected()) {
            double ra = 0.0, dec = 0.0;
            if (m_mount->GetRADec(ra, dec)) {
                raduk::core::RADecToAltAzNow(ra, dec, o.startAltDeg, o.startAzDeg);
                o.haveStart = true;
            }
        }
        return raduk::core::BuildNightPlan(targets, sampler, now, end, busy, o);
    }

    // "21:40", local time.
    static std::string LocalClock(double jd) {
        const time_t tt = (time_t)((jd - 2440587.5) * 86400.0 + 0.5);
        struct tm lt;
        if (localtime_s(&lt, &tt) != 0) return "--:--";
        char b[16];
        snprintf(b, sizeof(b), "%02d:%02d", lt.tm_hour, lt.tm_min);
        return b;
    }

    // The plan list, the state line and the RUN button, from the model.
    void RefreshNightPlan() {
        if (!m_nightModel) return;
        const std::string st = m_nightModel->StateLine();
        if (m_lblNightState && st != m_nightStateShown) {
            m_nightStateShown = st;
            wchar_t w[260];
            MultiByteToWideChar(CP_UTF8, 0, st.c_str(), -1, w, 260);
            SetWindowTextW(m_lblNightState, w);
        }
        const bool run = m_nightModel->runner.Running();
        if (m_btnNightRun && run != m_nightRunShown) {
            m_nightRunShown = run;
            SetWindowTextW(m_btnNightRun, run ? L"STOP TONIGHT" : L"RUN TONIGHT");
            raduk::core::ProbeW("[BUTTON]", run ? L"RUN TONIGHT -> STOP TONIGHT"
                                                : L"STOP TONIGHT -> RUN TONIGHT");
        }
        const bool paused = m_nightModel->Paused();
        if (m_btnNightPause && paused != m_nightPauseShown) {
            m_nightPauseShown = paused;
            SetWindowTextW(m_btnNightPause, paused ? L"CONTINUE" : L"PAUSE");
            raduk::core::ProbeW("[BUTTON]", paused ? L"PAUSE -> CONTINUE" : L"CONTINUE -> PAUSE");
        }
        if (!m_listNightPlan) return;
        // 182.2: the row picked for SET stays picked across a redraw.
        const int keepSel = ListView_GetNextItem(m_listNightPlan, -1, LVNI_SELECTED);
        m_nightFilling = true;
        SendMessageW(m_listNightPlan, WM_SETREDRAW, FALSE, 0);
        ListView_DeleteAllItems(m_listNightPlan);
        int row = 0;
        auto cell = [&](int r, int col, const std::string& text) {
            wchar_t w[260];
            MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, w, 260);
            LVITEMW li = {};
            li.iSubItem = col;
            li.pszText = w;
            if (col == 0) {
                li.mask = LVIF_TEXT;
                li.iItem = r;
                SendMessageW(m_listNightPlan, LVM_INSERTITEMW, 0, (LPARAM)&li);
            } else {
                SendMessageW(m_listNightPlan, LVM_SETITEMTEXTW, r, (LPARAM)&li);
            }
        };
        // What is done tonight, then the plan, then what it left out.
        for (const auto& r : m_nightModel->Rows()) {
            cell(row, 0, r.slew);
            cell(row, 1, r.runs);
            cell(row, 2, r.name);
            cell(row, 3, r.state);
            cell(row, 4, r.why);
            ++row;
        }
        if (keepSel >= 0 && keepSel < row)
            ListView_SetItemState(m_listNightPlan, keepSel, LVIS_SELECTED, LVIS_SELECTED);
        m_nightFilling = false;
        SendMessageW(m_listNightPlan, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(m_listNightPlan, nullptr, TRUE);
    }

private:
    bool PositionAt(const raduk::sky::SkyObject& o, double jd, double& ra, double& dec) const {
        if (o.isPlanet()) {
            for (const auto& p : raduk::sky::kPlanets)
                if (o.name == p.name) return raduk::sky::PlanetRADec(p, jd, ra, dec);
            return false;
        }
        ra = o.ra;
        dec = o.dec;
        return true;
    }

    void SyncTonightChecks() {
        if (!m_listTonight) return;
        m_tonightFilling = true;
        for (int i = 0; i < (int)m_plannerItems.size(); ++i)
            ListView_SetCheckState(m_listTonight, i, IsNightTicked(m_plannerItems[(size_t)i].name) ? TRUE : FALSE);
        m_tonightFilling = false;
    }

public:
    // ── Phase 127: what a scenario can do here ─────────────────
    // Press a button by its label, or open a tab by its name.
    bool ScenarioPress(const std::string& name) {
        // Phase 163: "TICK Kochab", "UNTICK Kochab", as a click on the box.
        for (const char* verb : { "TICK ", "UNTICK " }) {
            const size_t n = strlen(verb);
            if (name.size() > n && _strnicmp(name.c_str(), verb, n) == 0) {
                if (!m_onNightCmd) return false;
                std::string v(verb);
                v.pop_back();
                m_onNightCmd(v, name.substr(n));
                return true;
            }
        }
        struct N { const char* name; int id; };
        static const N kButtons[] = {
            { "UPDATE ELEMENTS",        ID_BTN_PASS_UPDATE },
            { "TRACK SELECTED PASS",    ID_BTN_PASS_TRACK },
            { "STOP TRACKING",          ID_BTN_PASS_TRACK },
            { "PLAN THE NIGHT",         ID_BTN_PASS_PLAN },
            { "RUN THE PLAN",           ID_BTN_PASS_RUN },
            { "PLAN TONIGHT",           ID_BTN_NIGHT_PLAN },   // phase 163
            { "RUN TONIGHT",            ID_BTN_NIGHT_RUN },
            { "STOP TONIGHT",           ID_BTN_NIGHT_RUN },
            { "PAUSE",                  ID_BTN_NIGHT_PAUSE },   // 163b
            { "CONTINUE",               ID_BTN_NIGHT_PAUSE },
            { "FOLLOW",                 ID_BTN_FOLLOW },
            { "TRACK WHAT IS IN FRAME", ID_BTN_MOTION },
            { "SKY SURVEY",             ID_BTN_SURVEY },
            { "GOTO",                   ID_BTN_GOTO },
            { "MOON MAP",               ID_BTN_MOON_MAP },
            { "STOP",                   ID_BTN_STOP },
            { "FIND TRANSITS",          ID_BTN_TRANSIT_FIND },   // phase 190.1
            { "ARM SELECTED TRANSIT",   ID_BTN_TRANSIT_ARM },
            { "DISARM TRANSIT",         ID_BTN_TRANSIT_ARM },
            { "OPEN THE LINE ON A MAP", ID_BTN_TRANSIT_MAP },
        };
        for (const N& n : kButtons)
            if (_stricmp(n.name, name.c_str()) == 0) {
                SendMessageW(m_hwnd, WM_COMMAND, MAKEWPARAM(n.id, BN_CLICKED),
                             (LPARAM)GetDlgItem(m_hwnd, n.id));
                return true;
            }
        static const char* kTabs[] = { "GOTO", "TONIGHT", "PASSES", "TRANSITS" };
        for (int i = 0; i < 4; ++i)
            if (_stricmp(kTabs[i], name.c_str()) == 0 ||
                _stricmp((std::string("TAB ") + kTabs[i]).c_str(), name.c_str()) == 0) {
                if (i == 0 && _stricmp(name.c_str(), "GOTO") == 0) continue;   // the button
                ShowTab(i);
                if (m_tabCtrl) TabCtrl_SetCurSel(m_tabCtrl, i);
                PopulatePassesIfShown(i);
                return true;
            }
        return false;
    }

    // Phase 128: the sky map's NEOs are followed through the same path as
    // a target typed into the box, so it shows what is being followed.
    void FollowJplTarget(const std::string& target) {
        if (!m_editTarget) return;
        std::wstring w(target.begin(), target.end());
        SetWindowTextW(m_editTarget, w.c_str());
        RequestFollow();
    }

    // Phase 131: FOLLOW on a satellite on the sky map. Flies the next
    // pass of it that reaches the band, exactly as TRACK SELECTED PASS
    // would, waiting at the window's start if the pass is still to come.
    // If the passes have not been worked out yet, they are, and this
    // runs again when they arrive.
    void FollowSatellite(const std::string& name) {
        auto trim = [](std::string s) {
            while (!s.empty() && (s.back() == ' ' || s.back() == '\r')) s.pop_back();
            return s;
        };
        const std::string want = trim(name);
        auto say = [&](const std::string& s) { if (m_onLog) m_onLog("Map FOLLOW " + want + ": " + s); };
        if (m_sat.Rows().empty()) {
            m_pendingSatFollow = want;
            if (!m_sat.Busy()) m_sat.Refresh(SiteObserver(), SatLimits(), false);
            say("working out the passes first");
            ShowPassNote("Working out passes for " + want);
            return;
        }
        if (m_sat.Tracking()) {
            say("a pass is already being tracked");
            ShowPassNote("A pass is already being tracked");
            return;
        }
        PopulatePasses();
        const double now = raduk::sky::PreciseJdNow();
        const auto rows = m_sat.Rows();
        bool listed = false;
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            if (trim(r.name) != want) continue;
            listed = true;
            if (!r.pass.trackable || (r.pass.trackEndJd - now) * 86400.0 < 10.0) continue;
            if (m_listPasses && i < m_passRows.size())
                ListView_SetItemState(m_listPasses, (int)i, LVIS_SELECTED | LVIS_FOCUSED,
                                      LVIS_SELECTED | LVIS_FOCUSED);
            const double inMin = (r.pass.trackStartJd - now) * 1440.0;
            char b[160];
            if (inMin > 0.5)
                snprintf(b, sizeof(b), "its pass in %.0f min, peak %.0f deg", inMin, r.pass.peakAlt);
            else
                snprintf(b, sizeof(b), "its pass now, peak %.0f deg", r.pass.peakAlt);
            say(b);
            StartPass(r);
            return;
        }
        const std::string why = listed
            ? "no pass of " + want + " in the next 24 h reaches the tracking band"
            : want + " has no pass worth tracking in the next 24 h";
        say(why);
        ShowPassNote(why);
    }

    bool ScenarioType(const std::string& field, const std::string& text) {
        if (_stricmp(field.c_str(), "JPL") != 0 || !m_editTarget) return false;
        std::wstring w(text.begin(), text.end());
        SetWindowTextW(m_editTarget, w.c_str());
        return true;
    }

#ifdef RADUK_EMULATOR
    // Move the satellite clock so the first pass listed rises `leadSec`
    // from now, and select it. Emulator only: a real sky does not wait.
    // Returns what was armed, or empty when there is no pass to arm.
    std::string ScenarioArmFirstPass(double leadSec) {
        PopulatePasses();
        if (!m_listPasses) return "";
        int row = -1;
        for (int i = 0; i < (int)m_passRows.size(); ++i)
            if (m_passRows[i].pass.trackable) { row = i; break; }
        if (row < 0) return "";
        const auto& r = m_passRows[(size_t)row];
        m_scenarioArmed = r.name;
        const double now = raduk::sky::PreciseJdNow();
        raduk::sky::SatClockOffsetDays() += (r.pass.trackStartJd - now) - leadSec / 86400.0;
        ListView_SetItemState(m_listPasses, row, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
        char b[160];
        snprintf(b, sizeof(b), "%s, peak %.0f deg, its window opening in %.0f s",
                 r.name.c_str(), r.pass.peakAlt, leadSec);
        return b;
    }
    const std::string& ScenarioArmedName() const { return m_scenarioArmed; }
#endif

private:
    void ToggleSatTrack() {
        if (m_plan.Running()) { ShowPassNote("The plan is running"); return; }
        if (m_sat.Tracking()) { m_sat.StopTrack("stopped by the operator"); return; }
        const int sel = ListView_GetNextItem(m_listPasses, -1, LVNI_SELECTED);
        if (sel < 0 || sel >= (int)m_passRows.size()) {
            SetStatus(L"Pick a pass first");
            return;
        }
        StartPass(m_passRows[sel]);
    }

    bool StartPass(const raduk::core::SatPassRow& r) {
        auto decline = [&](const std::string& why) {
            if (m_onLog) m_onLog("Pass not started: " + why);
            ShowPassNote(why);
            return false;
        };
        if (m_mosaic.Running()) return decline("a mosaic is running");
        if (m_satPreflight) {
            const std::string why = m_satPreflight(r.pass);
            if (!why.empty()) return decline(why);
        }
        const auto lim = SatLimits();
        const double age = raduk::sky::ElementsAgeDays(
                               r.tle, raduk::sky::PreciseJdNow());
        if (m_onLog)
            m_onLog(raduk::sky::DescribePass(r.name.c_str(), r.pass, age, lim));
        if (const char* why = m_sat.StartTrack(m_mount, r, SiteObserver(), lim))
            return decline(why);
        // So the capture is filed under what it is of.
        m_currentTarget = r.name;
        if (m_onTargetChanged) m_onTargetChanged(r.name);
        return true;
    }

    // ── Phase 13: Sky Survey ────────────────────────────────────

    struct SurveyPoint {
        double az_deg;
        double alt_deg;
        bool   solved   = false;
        double errorArcsec = 0.0;
    };

    // Generate a grid of survey positions spread across the sky above minAlt
    std::vector<SurveyPoint> GenerateSurveyGrid(int count = 20,
                                                 double minAlt = 30.0,
                                                 double maxAlt = 78.0) {
        std::vector<SurveyPoint> grid;
        // Concentric altitude rings with evenly-spaced azimuths
        // Ring altitudes: 35, 50, 65, 75 degrees
        struct Ring { double alt; int n; };
        Ring rings[] = { {35,8}, {50,6}, {65,4}, {75,2} };
        for (auto& ring : rings) {
            if (ring.alt < minAlt || ring.alt > maxAlt) continue;
            for (int i = 0; i < ring.n; i++) {
                SurveyPoint p;
                p.az_deg  = (360.0 / ring.n) * i;
                p.alt_deg = ring.alt;
                grid.push_back(p);
            }
        }
        // Truncate to requested count
        if ((int)grid.size() > count) grid.resize(count);
        return grid;
    }

    // Convert Alt/Az to RA/Dec for current time and site
    void AltAzToRADec(double alt_deg, double az_deg,
                      double& ra_h, double& dec_deg) {
        using namespace raduk::sky;
        double lst = ApproximateLST();
        double lat = Rad(m_lat);
        double alt = Rad(alt_deg);
        double az  = Rad(az_deg);

        double sinDec = sin(lat)*sin(alt) - cos(lat)*cos(alt)*cos(az);
        dec_deg = Deg(asin(sinDec));

        double cosHA = (sin(alt) - sin(lat)*sinDec) /
                       (cos(lat)*cos(Rad(dec_deg)));
        cosHA = cosHA < -1.0 ? -1.0 : (cosHA > 1.0 ? 1.0 : cosHA);
        double ha_deg = Deg(acos(cosHA));
        if (sin(az) > 0) ha_deg = 360.0 - ha_deg;

        ra_h = NormDeg(lst * 15.0 - ha_deg) / 15.0;
    }

    void StartSurvey() {
        if (m_surveyRunning.load()) return;
        if (!m_mount || !m_mount->IsConnected()) {
            SetStatus(L"No mount — cannot survey");
            return;
        }
        if (!m_solver.IsAvailable()) {
            SetStatus(L"ASTAP not found — cannot survey (install from hnsky.org)");
            return;
        }
        m_surveyGrid    = GenerateSurveyGrid(20);
        m_surveyIdx     = 0;
        m_surveyRunning.store(true);
        m_surveyAbort.store(false);
        UpdateSurveyLabel();
        SetWindowTextW(m_btnSurvey, L"STOP SURVEY");
        SetStatus(L"Survey started — slewing to position 1...");
        // Launch sequencer on a background thread
        std::thread([this]() { SurveyThread(); }).detach();
    }

    void StopSurvey() {
        m_surveyAbort.store(true);
        // Thread will exit on next iteration
    }

    void UpdateSurveyLabel() {
        if (!m_lblSurvey) return;
        if (!m_surveyRunning.load() && m_surveyGrid.empty()) {
            int total = m_pointingModel.EntryCount();
            wchar_t buf[128];
            if (total == 0)
                swprintf(buf, 128, L"Survey: not run yet   [GoTo accuracy: uncalibrated]");
            else
                swprintf(buf, 128, L"Survey: %d points   Mean error: %.0f\"",
                         total, m_pointingModel.MeanError());
            SetWindowTextW(m_lblSurvey, buf);
            return;
        }
        int solved = 0;
        for (auto& p : m_surveyGrid) if (p.solved) solved++;
        int total = (int)m_surveyGrid.size();
        wchar_t buf[128];
        swprintf(buf, 128, L"Survey: %d/%d   Mean: %.0f\"",
                 solved, total, m_pointingModel.MeanError());
        SetWindowTextW(m_lblSurvey, buf);
    }

    // Survey sequencer — runs on background thread
    void SurveyThread() {
        printf("[Survey] Starting %d-point sky survey\n",
               (int)m_surveyGrid.size());

        for (int i = 0; i < (int)m_surveyGrid.size(); i++) {
            if (m_surveyAbort.load()) break;

            m_surveyIdx = i;
            auto& pt = m_surveyGrid[i];

            // Convert Alt/Az to RA/Dec for current LST
            double ra_h = 0, dec_deg = 0;
            AltAzToRADec(pt.alt_deg, pt.az_deg, ra_h, dec_deg);

            // Status update (safe via PostMessage → WM_USER+20)
            wchar_t status[128];
            swprintf(status, 128,
                     L"Survey %d/%d: slewing to Az %.0f\u00B0 Alt %.0f\u00B0...",
                     i+1, (int)m_surveyGrid.size(), pt.az_deg, pt.alt_deg);
            {
                auto* ws = new std::wstring(status);
                PostMessageW(m_hwnd, WM_USER+20, 0, (LPARAM)ws);
            }

            // Slew to position
            if (m_mount && m_mount->IsConnected())
                m_mount->GoToRADec(ra_h, dec_deg);

            // Wait for slew to start (up to 3s)
            Sleep(3000);

            // Wait for slew to complete (up to 90s)
            int waitMs = 0;
            bool arrived = false;
            while (waitMs < 90000 && !m_surveyAbort.load()) {
                if (!m_mount->IsSlewing()) { arrived = true; break; }
                Sleep(500);
                waitMs += 500;
            }
            if (m_surveyAbort.load()) break;
            // Phase 157.0b: it used to carry on here and solve wherever
            // the mount happened to be. A slew that did not finish ends
            // the survey, with the mount stopped.
            if (!arrived) {
                m_mount->CancelGoTo();
                m_mount->StopSlew(0);
                m_mount->StopSlew(1);
                raduk::core::CoreLog("[GoToPanel] Survey %d/%d: the slew did not finish in 90 s - survey stopped\n",
                                     i + 1, (int)m_surveyGrid.size());
                auto* ws = new std::wstring(L"Survey stopped: a slew did not finish in 90 s - check the mount");
                PostMessageW(m_hwnd, WM_USER+20, 0, (LPARAM)ws);
                break;
            }

            // Settle time — vibration dampening
            Sleep(5000);
            if (m_surveyAbort.load()) break;

            // Plate-solve current position
            swprintf(status, 128, L"Survey %d/%d: plate solving...",
                     i+1, (int)m_surveyGrid.size());
            {
                auto* ws = new std::wstring(status);
                PostMessageW(m_hwnd, WM_USER+20, 0, (LPARAM)ws);
            }

            // Request a solve via main thread (WM_USER+21)
            // Main thread will call AutoSolveOnLock with current frame
            m_surveySolveReady.store(false);
            PostMessageW(m_hwnd, WM_USER+21, i, 0);

            // Wait for solve result (up to 30s)
            int solveWait = 0;
            while (solveWait < 30000 && !m_surveySolveReady.load()
                   && !m_surveyAbort.load()) {
                Sleep(200);
                solveWait += 200;
            }

            if (m_surveyLastSolved) {
                pt.solved      = true;
                pt.errorArcsec = m_pointingModel.LastError();
            }

            // Update label on main thread
            PostMessageW(m_hwnd, WM_USER+22, 0, 0);
        }

        // Survey complete
        m_surveyRunning.store(false);
        m_surveyAbort.store(false);
        PostMessageW(m_hwnd, WM_USER+23, 0, 0);
        printf("[Survey] Complete. %d entries in pointing model. Mean error: %.0f\"\n",
               m_pointingModel.EntryCount(),
               m_pointingModel.MeanError());
    }

    // ── Phase 29b: Action Popup ─────────────────────────────────
    // Small WS_POPUP near a clicked list row with SLEW / INFO / CANCEL.
    // Created fresh on each click, destroys on any action or focus loss.

    struct ActionPopupState {
        HWND         hwnd      = nullptr;
        std::string  name;
        double       ra        = 0;
        double       dec       = 0;
        float        alt       = -999;
        float        az        = -999;
        float        mag       = 99;
        GoToPanel*   owner     = nullptr;
    };

    static constexpr int AP_SLEW   = 7100;
    static constexpr int AP_INFO   = 7101;
    static constexpr int AP_CANCEL = 7102;

    static LRESULT CALLBACK ActionPopupProc(HWND hwnd, UINT msg,
                                             WPARAM wp, LPARAM lp) {
        ActionPopupState* s = nullptr;
        if (msg == WM_NCCREATE) {
            s = reinterpret_cast<ActionPopupState*>(
                reinterpret_cast<CREATESTRUCT*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)s);
        } else {
            s = reinterpret_cast<ActionPopupState*>(
                GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        switch (msg) {
            case WM_COMMAND: {
                int id = LOWORD(wp);
                if (!s || !s->owner) { DestroyWindow(hwnd); return 0; }
                GoToPanel* p = s->owner;
                if (id == AP_SLEW) {
                    p->DoGoTo(s->ra, s->dec, s->name);
                    p->ShowTab(0);
                    TabCtrl_SetCurSel(p->m_tabCtrl, 0);
                } else if (id == AP_INFO) {
                    if (p->m_onInfo)
                        p->m_onInfo(s->name, s->alt, s->az, s->mag);
                }
                DestroyWindow(hwnd);
                return 0;
            }
            case WM_KILLFOCUS:
                // Dismiss if focus moves outside the popup and its children
                if ((HWND)wp != hwnd) {
                    HWND child = GetWindow(hwnd, GW_CHILD);
                    bool focusOnChild = false;
                    while (child) {
                        if (child == (HWND)wp) { focusOnChild = true; break; }
                        child = GetWindow(child, GW_HWNDNEXT);
                    }
                    if (!focusOnChild) DestroyWindow(hwnd);
                }
                return 0;
            case WM_DESTROY:
                if (s) { delete s; }
                return 0;
            case WM_DRAWITEM: {
                auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
                if (dis && dis->CtlType == ODT_BUTTON) { DrawFlatButton(dis); return TRUE; }
                break;
            }
            case WM_CTLCOLORBTN:
            case WM_CTLCOLORSTATIC: {
                HDC hdc = (HDC)wp;
                SetBkColor(hdc, Theme::NV(Theme::Rgb::PANEL));
                SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT));
                HBRUSH bg = Theme::Brush(Theme::Rgb::PANEL);
                return (LRESULT)bg;
            }
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    void ShowActionPopup(HWND listHwnd, int row,
                         const std::string& name, double ra, double dec,
                         float alt, float az, float mag) {
        // Register window class once
        static bool registered = false;
        if (!registered) {
            WNDCLASSEXW wc = {};
            wc.cbSize        = sizeof(wc);
            wc.lpfnWndProc   = ActionPopupProc;
            wc.hInstance     = GetModuleHandle(nullptr);
            wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
            wc.hbrBackground = CreateSolidBrush(Theme::NV(Theme::Rgb::PANEL));
            wc.lpszClassName = L"RadukActionPopup";
            RegisterClassExW(&wc);
            registered = true;
        }

        // Position near the clicked row
        RECT itemRect = {};
        ListView_GetItemRect(listHwnd, row, &itemRect, LVIR_BOUNDS);
        POINT pt = { itemRect.left, itemRect.bottom };
        ClientToScreen(listHwnd, &pt);

        const int PW = 228, PH = 34;
        // Keep on screen
        int sw = GetSystemMetrics(SM_CXSCREEN);
        if (pt.x + PW > sw - 4) pt.x = sw - PW - 4;

        bool belowHorizon = (alt > -90 && alt < 15.0f);

        auto* state = new ActionPopupState();
        state->name  = name;
        state->ra    = ra;
        state->dec   = dec;
        state->alt   = alt;
        state->az    = az;
        state->mag   = mag;
        state->owner = this;

        HWND popup = CreateWindowExW(
            WS_EX_TOPMOST,
            L"RadukActionPopup", L"",
            WS_POPUP | WS_BORDER,
            pt.x, pt.y, PW, PH,
            m_hwnd, nullptr, GetModuleHandle(nullptr), state);
        if (!popup) { delete state; return; }
        state->hwnd = popup;

        // Fonts
        HFONT fnt = CreateFontW(-Theme::Type::MICRO, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");

        const int BH = PH - 6, BY = 3;
        int x = 3;

        // ✓ SLEW button — disabled if below horizon
        if (!belowHorizon) {
            HWND bSlew = CreateWindowExW(0, L"BUTTON", L"\u2713 Slew",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                x, BY, 68, BH, popup, (HMENU)(intptr_t)AP_SLEW,
                GetModuleHandle(nullptr), nullptr);
            if (fnt) SendMessage(bSlew, WM_SETFONT, (WPARAM)fnt, TRUE);
            x += 71;
        }

        // ℹ INFO button
        HWND bInfo = CreateWindowExW(0, L"BUTTON", L"\u2139 Info",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            x, BY, 68, BH, popup, (HMENU)(intptr_t)AP_INFO,
            GetModuleHandle(nullptr), nullptr);
        if (fnt) SendMessage(bInfo, WM_SETFONT, (WPARAM)fnt, TRUE);
        x += 71;

        // ✗ CANCEL
        HWND bCancel = CreateWindowExW(0, L"BUTTON", L"\u2716 Cancel",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            x, BY, 68, BH, popup, (HMENU)(intptr_t)AP_CANCEL,
            GetModuleHandle(nullptr), nullptr);
        if (fnt) SendMessage(bCancel, WM_SETFONT, (WPARAM)fnt, TRUE);

        ShowWindow(popup, SW_SHOWNOACTIVATE);
        // Give focus so WM_KILLFOCUS fires when user clicks elsewhere
        SetFocus(popup);
    }

    void BuildControls(int w, int h) {
        const int x = 8, SH = 15, BH = 24;
        int y = 4;

        // ── Phase 14: Tab control ─────────────────────────────
        m_tabCtrl = CreateWindowExW(0, WC_TABCONTROLW, L"",
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TCS_FIXEDWIDTH,
            x, y, w, 26,
            m_hwnd, (HMENU)(INT_PTR)ID_TAB_MAIN,
            GetModuleHandle(nullptr), nullptr);
        if (m_tabCtrl) {
            TCITEMW ti = {}; ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(L"GoTo");
            SendMessageW(m_tabCtrl, TCM_INSERTITEMW, 0, (LPARAM)&ti);
            ti.pszText = const_cast<wchar_t*>(L"Tonight");
            SendMessageW(m_tabCtrl, TCM_INSERTITEMW, 1, (LPARAM)&ti);
            ti.pszText = const_cast<wchar_t*>(L"Passes");
            SendMessageW(m_tabCtrl, TCM_INSERTITEMW, 2, (LPARAM)&ti);
            ti.pszText = const_cast<wchar_t*>(L"Transits");   // phase 190.1
            SendMessageW(m_tabCtrl, TCM_INSERTITEMW, 3, (LPARAM)&ti);
        }
        y += 30;

        // ── Alignment status banner ───────────────────────────
        // Shows alignment state prominently — GoTo is locked until aligned
        m_hdrAlign = Label(L"\u2500\u2500 ALIGNMENT \u2500\u2500", x, y, w, SH);
        y += SH + 2;
        m_lblAlignState = Label(L"Checking...", x, y, w, SH*2, ID_LBL_ALIGN_STATE);
        y += SH*2 + 2;

        // Plate-solve to align — point at any bright object and click
        m_btnSolveAlign = Button(
            L"POINT AT OBJECT \u2192 SOLVE TO ALIGN",
            x, y, w, BH, ID_BTN_SOLVE_ALIGN);
        y += BH + 6;

        // ── Search box ────────────────────────────────────────
        m_hdrCatalog = Label(L"\u2500\u2500 OBJECT CATALOG \u2500\u2500", x, y, w, SH);
        y += SH + 4;

        m_lblSearch = Label(L"SEARCH:", x, y, 52, SH);
        m_editSearch = Edit(L"", x+56, y-2, w-56, BH, ID_EDIT_SEARCH);
        SetWindowTheme(m_editSearch, L"", L"");
        y += BH + 4;

        // ── Object list ───────────────────────────────────────
        int listH = 280;
        m_listObjects = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL |
            LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
            x, y, w, listH, m_hwnd,
            (HMENU)(INT_PTR)ID_LIST_OBJECTS, GetModuleHandle(nullptr), nullptr);
        ListView_SetExtendedListViewStyle(m_listObjects,
            LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
        SetWindowTheme(m_listObjects, L"", L"");

        // Columns: Name | Type | Mag | RA | Dec
        auto addCol = [&](const wchar_t* text, int width, int col) {
            LVCOLUMNW lvc = {};
            lvc.mask     = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            lvc.cx       = width;
            lvc.pszText  = const_cast<wchar_t*>(text);
            lvc.iSubItem = col;
            SendMessageW(m_listObjects, LVM_INSERTCOLUMNW, col, (LPARAM)&lvc);
        };
        addCol(L"Object",    160, 0);
        addCol(L"Type",       50, 1);
        addCol(L"Mag",        40, 2);
        addCol(L"RA",         70, 3);
        addCol(L"Dec",        70, 4);
        y += listH + 6;

        // ── GoTo button ───────────────────────────────────────
        // Phase 162b: MOON MAP shares the row, so nothing below moves.
        {
            const int mw = w / 3;
            m_btnGoTo    = Button(L"GOTO SELECTED", x, y, w - mw - 4, BH+4, ID_BTN_GOTO);
            m_btnMoonMap = Button(L"MOON MAP", x + w - mw, y, mw, BH+4, ID_BTN_MOON_MAP);
        }
        y += BH + 8;

        // ── Phase 182.1: GOTO + RUNS, and how the session ends ─
        {
            auto combo = [&](int id) {
                HWND c = CreateWindowExW(0, L"COMBOBOX", L"",
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                    0, 0, 10, 200, m_hwnd, (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
                SetWindowTheme(c, L"", L"");
                return c;
            };
            m_comboRunsRule = combo(ID_COMBO_RUNS_RULE);
            for (const wchar_t* t : { L"RUNS: N runs", L"RUNS: for minutes", L"RUNS: until time", L"RUNS: until window" })
                SendMessageW(m_comboRunsRule, CB_ADDSTRING, 0, (LPARAM)t);
            SendMessageW(m_comboRunsRule, CB_SETCURSEL, 3, 0);   // until the window falls
            m_editRunsValue = Edit(L"60", 0, 0, 10, BH, ID_EDIT_RUNS_VALUE);
            m_comboRunsWindow = combo(ID_COMBO_RUNS_WINDOW);
            for (const wchar_t* t : { L"MARGINAL", L"POOR", L"TOO LOW" })
                SendMessageW(m_comboRunsWindow, CB_ADDSTRING, 0, (LPARAM)t);
            SendMessageW(m_comboRunsWindow, CB_SETCURSEL, 1, 0);  // POOR
            m_chkRunsSeeing = CreateWindowExW(0, L"BUTTON", L"or poor seeing",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)ID_CHK_RUNS_SEEING, GetModuleHandle(nullptr), nullptr);
            SetWindowTheme(m_chkRunsSeeing, L"", L"");
            m_btnGoToRuns = Button(L"GOTO + RUNS", 0, 0, 10, BH + 4, ID_BTN_GOTO_RUNS);
            EnableWindow(m_btnGoToRuns, FALSE);   // like GOTO SELECTED, until aligned
            if (!raduk::core::RigConfig::Get().goToRunsShown)   // 2026-12-06
                for (HWND h : { m_comboRunsRule, m_editRunsValue, m_comboRunsWindow, m_chkRunsSeeing, m_btnGoToRuns })
                    if (h) ShowWindow(h, SW_HIDE);
        }

        // ── Manual RA/DEC entry ───────────────────────────────
        m_hdrManual = Label(L"\u2500\u2500 MANUAL COORDS \u2500\u2500", x, y, w, SH);
        y += SH + 4;

        m_lblRA = Label(L"RA (h):", x, y, 46, SH);
        m_editRA = Edit(L"", x+50, y-2, (w-50)/2-4, BH, ID_EDIT_RA);
        m_lblDec = Label(L"DEC (°):", x + (w+6)/2, y, 46, SH);
        m_editDec = Edit(L"", x + (w+6)/2 + 50, y-2, (w-50)/2-4, BH, ID_EDIT_DEC);
        y += BH + 4;
        m_btnGoToCoord = Button(L"GOTO COORDS", x, y, w, BH, ID_BTN_GOTO_COORD);
        y += BH + 8;

        // GoTo disabled until aligned
        EnableWindow(m_btnGoTo, FALSE);
        EnableWindow(m_btnGoToCoord, FALSE);

        // ── Plate solve / sync ────────────────────────────────
        m_hdrSolve = Label(L"\u2500\u2500 PLATE SOLVE \u2500\u2500", x, y, w, SH);
        y += SH + 4;

        int hw = (w-4)/2;
        m_btnSolve = Button(L"SOLVE FRAME", x,      y, hw, BH+4, ID_BTN_SOLVE);
        m_btnSync  = Button(L"SYNC MOUNT",  x+hw+4, y, hw, BH+4, ID_BTN_SYNC);
        y += BH + 8;
        m_btnPushTo = Button(L"PUSH-TO: OFF", x, y, w, BH+4, ID_BTN_PUSHTO);
        y += BH + 8;

        // Alignment points counter
        m_lblAlign = Label(L"Alignment points: 0", x, y, w, SH, ID_LBL_ALIGN);
        y += SH + 4;

        // ── Stop + status ─────────────────────────────────────
        m_btnStop  = Button(L"!! STOP SLEW !!", x, y, w, BH, ID_BTN_STOP);
        y += BH + 4;
        m_lblStatus = Label(L"READY", x, y, w, SH*2, ID_LBL_STATUS);
        y += SH*2 + 6;

        // ── Phase 13: Sky Survey ──────────────────────────────
        m_hdrSurvey = Label(L"\u2500\u2500 SKY SURVEY (POINTING MODEL) \u2500\u2500", x, y, w, SH);
        y += SH + 4;
        m_lblSurvey = Label(L"Survey: not run yet   [GoTo accuracy: uncalibrated]",
                            x, y, w, SH*2, ID_LBL_SURVEY);
        y += SH*2 + 4;
        m_btnSurvey = Button(L"START SURVEY  (20 positions, ~15 min)",
                             x, y, w, BH, ID_BTN_SURVEY);
        y += BH + 4;

        // ── Phase 14: Tonight Planner controls (Tab 1) ────────
        int tonightY = 34; // just below tab strip
        m_lblTonightHdr = Label(
            L"Objects sorted by imaging time remaining tonight (> 30° alt)",
            x, tonightY, w, SH, ID_LBL_TONIGHT_HDR);
        tonightY += SH + 4;

        int tonightListH = h - tonightY - BH - 20;
        if (tonightListH < 100) tonightListH = 100;
        m_listTonight = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VSCROLL |
            LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
            x, tonightY, w, tonightListH,
            m_hwnd, (HMENU)(INT_PTR)ID_LIST_TONIGHT,
            GetModuleHandle(nullptr), nullptr);
        if (m_listTonight) {
            ListView_SetExtendedListViewStyle(m_listTonight,
                LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_CHECKBOXES);   // phase 163
            SetWindowTheme(m_listTonight, L"", L"");
            auto addCol = [&](const wchar_t* text, int width, int col) {
                LVCOLUMNW lvc = {};
                lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
                lvc.cx = width; lvc.pszText = const_cast<wchar_t*>(text);
                lvc.iSubItem = col;
                SendMessageW(m_listTonight, LVM_INSERTCOLUMNW, col, (LPARAM)&lvc);
            };
            addCol(L"Object",   155, 0);
            addCol(L"Alt",       38, 1);
            addCol(L"Window",    90, 2);
            addCol(L"Left",      48, 3);
            addCol(L"Peak",      40, 4);
            addCol(L"Mag",       36, 5);
        }
        tonightY += tonightListH + 4;
        m_btnGoToTonight = Button(L"GOTO SELECTED OBJECT", x, tonightY, w, BH+4,
                                  ID_BTN_GOTO_TONIGHT);

        // Phase 163: tick planets and stars, plan them into their GOOD and
        // PRIME time, and run the plan.
        m_btnNightPlan = Button(L"PLAN TONIGHT", x, tonightY, w, BH+4, ID_BTN_NIGHT_PLAN);
        m_btnNightRun  = Button(L"RUN TONIGHT", x, tonightY, w, BH+4, ID_BTN_NIGHT_RUN);
        m_btnNightPause = Button(L"PAUSE", x, tonightY, w, BH+4, ID_BTN_NIGHT_PAUSE);   // 163b
        m_listNightPlan = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VSCROLL | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
            x, tonightY, w, 120, m_hwnd, (HMENU)(INT_PTR)ID_LIST_NIGHT_PLAN,
            GetModuleHandle(nullptr), nullptr);
        if (m_listNightPlan) {
            ListView_SetExtendedListViewStyle(m_listNightPlan, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            SetWindowTheme(m_listNightPlan, L"", L"");
            const wchar_t* cols[] = { L"Slew", L"Runs", L"Target", L"State", L"Why" };
            const int widths[] = { 44, 80, 70, 110, 220 };
            for (int c = 0; c < 5; ++c) {
                LVCOLUMNW lvc = {};
                lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
                lvc.cx = widths[c]; lvc.pszText = const_cast<wchar_t*>(cols[c]);
                lvc.iSubItem = c;
                SendMessageW(m_listNightPlan, LVM_INSERTCOLUMNW, c, (LPARAM)&lvc);
            }
        }
        m_lblNightState = Label(L"Tick planets and stars, then PLAN TONIGHT", x, tonightY, w, SH,
                                ID_LBL_NIGHT_STATE);
        // Phase 182.2: the plan edited from here. The length box feeds PLAN
        // TONIGHT; the visit box and SET give the selected visit any end.
        m_editNightLen   = Edit(L"20", x, tonightY, 40, BH, ID_EDIT_NIGHT_LEN);
        m_editNightVisit = Edit(L"", x, tonightY, 80, BH, ID_EDIT_NIGHT_VISIT);
        SendMessageW(m_editNightVisit, EM_SETCUEBANNER, TRUE, (LPARAM)L"min, 2h, HH:MM or ALL");
        SendMessageW(m_editNightLen, EM_SETCUEBANNER, TRUE, (LPARAM)L"min");
        m_btnNightSet    = Button(L"SET", x, tonightY, 40, BH + 4, ID_BTN_NIGHT_SET);
        m_btnNightRemove = Button(L"REMOVE", x, tonightY, 40, BH + 4, ID_BTN_NIGHT_REMOVE);

        // Phase 116: the Passes tab.
        m_lblPassHdr = Label(L"Next 24 hours from this site", x, tonightY, w, SH);
        m_listPasses = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VSCROLL | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
            x, tonightY, w, 200, m_hwnd, (HMENU)(INT_PTR)ID_LIST_PASSES,
            GetModuleHandle(nullptr), nullptr);
        if (m_listPasses) {
            ListView_SetExtendedListViewStyle(m_listPasses,
                LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_CHECKBOXES);
            SetWindowTheme(m_listPasses, L"", L"");
            auto addCol = [&](const wchar_t* text, int width, int col) {
                LVCOLUMNW lvc = {};
                lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
                lvc.cx = width; lvc.pszText = const_cast<wchar_t*>(text);
                lvc.iSubItem = col;
                SendMessageW(m_listPasses, LVM_INSERTCOLUMNW, col, (LPARAM)&lvc);
            };
            addCol(L"Rises",  66, 0);
            addCol(L"Satellite", 170, 1);
            addCol(L"Peak",   44, 2);
            addCol(L"Az \xB0/s", 56, 3);
            addCol(L"Lit",    36, 4);
        }
        m_btnPassUpdate = Button(L"UPDATE ELEMENTS", x, tonightY, w, BH+4, ID_BTN_PASS_UPDATE);
        m_btnPassTrack  = Button(L"TRACK SELECTED PASS", x, tonightY, w, BH+4, ID_BTN_PASS_TRACK);
        m_btnPassPlan   = Button(L"PLAN THE NIGHT", x, tonightY, w, BH+4, ID_BTN_PASS_PLAN);
        m_btnPassRun    = Button(L"RUN THE PLAN", x, tonightY, w, BH+4, ID_BTN_PASS_RUN);
        // Phase 121: anything JPL Horizons predicts.
        m_editTarget = Edit(L"", x, tonightY, w, BH, ID_EDIT_JPL_TARGET);
        SendMessageW(m_editTarget, EM_SETCUEBANNER, TRUE,
                     (LPARAM)L"JPL target, e.g. 99942; or C/2023 A3");
        m_btnFollow  = Button(L"FOLLOW", x, tonightY, w, BH+4, ID_BTN_FOLLOW);
        // Phase 122: whatever is in the frame, from the image alone.
        m_btnMotion  = Button(L"TRACK WHAT IS IN FRAME", x, tonightY, w, BH+4, ID_BTN_MOTION);
        m_lblPassState  = Label(L"", x, tonightY, w, SH);

        // Phase 190.1: the Transits tab.
        m_lblTransitHdr = Label(L"Satellites across the Moon, Sun and planets from this site", x, tonightY, w, SH);
        m_listTransits = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VSCROLL | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
            x, tonightY, w, 200, m_hwnd, (HMENU)(INT_PTR)ID_LIST_TRANSITS,
            GetModuleHandle(nullptr), nullptr);
        if (m_listTransits) {
            ListView_SetExtendedListViewStyle(m_listTransits, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            SetWindowTheme(m_listTransits, L"", L"");
            auto addCol = [&](const wchar_t* text, int width, int col) {
                LVCOLUMNW lvc = {};
                lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
                lvc.cx = width; lvc.pszText = const_cast<wchar_t*>(text);
                lvc.iSubItem = col;
                SendMessageW(m_listTransits, LVM_INSERTCOLUMNW, col, (LPARAM)&lvc);
            };
            addCol(L"When",      92, 0);
            addCol(L"Satellite", 110, 1);
            addCol(L"What",      110, 2);
            addCol(L"Miss",      80, 3);
            addCol(L"Drive",     120, 4);
            addCol(L"Alt",       36, 5);
        }
        m_btnTransitFind = Button(L"FIND TRANSITS", x, tonightY, w, BH+4, ID_BTN_TRANSIT_FIND);
        m_btnTransitArm  = Button(L"ARM SELECTED TRANSIT", x, tonightY, w, BH+4, ID_BTN_TRANSIT_ARM);
        m_btnTransitMap  = Button(L"OPEN THE LINE ON A MAP", x, tonightY, w, BH+4, ID_BTN_TRANSIT_MAP);
        m_lblTransitState = Label(L"", x, tonightY, w, 2 * SH, ID_LBL_TRANSIT_STATE);

        // P3.3: everything above was created at whatever coordinates
        // the creation code happened to compute. This is what actually
        // decides where they sit, and it is the same call WM_SIZE
        // makes -- so there is no second copy of the arithmetic to
        // fall out of step.
        {
            RECT cr; GetClientRect(m_hwnd, &cr);
            LayoutControls(cr.right, cr.bottom);
        }

        // Start on GoTo tab (tab 0), tonight controls hidden
        ShowTab(0);
        // Phase 181.2: every control's tip, from the Help's "Every control,
        // in one line" (tools/help_tips.py --check in CI).
        {
            static const Tooltips::ById kTips[] = {
                {ID_EDIT_SEARCH, "goto.search"}, {ID_BTN_GOTO, "goto.goto"},
                {ID_BTN_MOON_MAP, "goto.moon_map"},
                {ID_COMBO_RUNS_RULE, "goto.runs_rule"}, {ID_EDIT_RUNS_VALUE, "goto.runs_value"},
                {ID_COMBO_RUNS_WINDOW, "goto.runs_window"}, {ID_CHK_RUNS_SEEING, "goto.runs_seeing"},
                {ID_BTN_GOTO_RUNS, "goto.goto_runs"},
                {ID_EDIT_RA, "goto.coords"}, {ID_EDIT_DEC, "goto.coords"},
                {ID_BTN_GOTO_COORD, "goto.goto_coords"},
                {ID_BTN_SOLVE, "goto.solve"}, {ID_BTN_SYNC, "goto.sync"},
                {ID_BTN_PUSHTO, "goto.pushto"}, {ID_BTN_STOP, "goto.stop"},
                {ID_BTN_NIGHT_PLAN, "goto.night_plan"}, {ID_BTN_NIGHT_RUN, "goto.night_run"},
                {ID_BTN_NIGHT_PAUSE, "goto.night_pause"},
                {ID_EDIT_NIGHT_LEN, "goto.night_length"}, {ID_EDIT_NIGHT_VISIT, "goto.plan_edit"},
                {ID_BTN_NIGHT_SET, "goto.plan_set"}, {ID_BTN_NIGHT_REMOVE, "goto.plan_remove"},
                {ID_EDIT_JPL_TARGET, "goto.jpl_target"}, {ID_BTN_FOLLOW, "goto.follow"},
                {ID_BTN_MOTION, "goto.motion"},
                {ID_BTN_PASS_UPDATE, "goto.pass_update"}, {ID_BTN_PASS_TRACK, "goto.pass_track"},
                {ID_BTN_PASS_PLAN, "goto.pass_plan"}, {ID_BTN_PASS_RUN, "goto.pass_run"},
                {ID_BTN_TRANSIT_FIND, "goto.transit_find"}, {ID_BTN_TRANSIT_ARM, "goto.transit_arm"},
                {ID_BTN_TRANSIT_MAP, "goto.transit_map"},
            };
            m_tips.Create(m_hwnd);
            m_tips.AddAll(kTips);
            m_tips.Add(m_tabCtrl, "goto.tabs");
            m_tips.Add(m_listObjects, "goto.objects");
            m_tips.Add(m_listTonight, "goto.tonight");
            m_tips.Add(m_listNightPlan, "goto.plan");
            m_tips.Add(m_listPasses, "goto.passes");
            m_tips.Add(m_listTransits, "goto.transits");
        }
    }

    // ── List population ────────────────────────────────────────
    void PopulateList(const std::string& filter) {
        ListView_DeleteAllItems(m_listObjects);
        m_listItems.clear();

        std::vector<const raduk::sky::SkyObject*> items;
        if (filter.empty()) {
            // Sort by altitude at the configured site (RigConfig)
            // Use approximate LST based on current UTC
            double lst = ApproximateLST();
            items = m_catalog.ByAltitude(lst, m_lat);
            // Filter to mag < 10 to keep list manageable
            std::vector<const raduk::sky::SkyObject*> filtered;
            for (auto* o : items)
                if (o->magnitude < 10.0f) filtered.push_back(o);
            items = filtered;
        } else {
            auto results = m_catalog.Search(filter);
            items = results;
        }

        // Limit to 200 items
        if (items.size() > 200) items.resize(200);

        int row = 0;
        for (const auto* obj : items) {
            m_listItems.push_back(obj);

            wchar_t wname[128];
            MultiByteToWideChar(CP_UTF8, 0, obj->name.c_str(), -1, wname, 128);

            LVITEMW lvi = {};
            lvi.mask     = LVIF_TEXT;
            lvi.iItem    = row;
            lvi.iSubItem = 0;
            lvi.pszText  = wname;
            // LVM_INSERTITEMW, not the ListView_InsertItem macro.
            //
            // This project is not built with UNICODE defined, so that
            // macro resolves to the ANSI message -- and it was being
            // handed a UTF-16 string. "M13" is 4D 00 31 00 33 00, which
            // read as ANSI is "M" followed by a terminator. Every
            // object in the catalogue has been showing as its first
            // letter alone, in the list the slew target is chosen from.
            //
            // The Type, Mag, RA and Dec columns were right all along
            // because they go through LVM_SETITEMTEXTW explicitly, and
            // so does the Tonight list's insert. This one call was the
            // odd one out.
            SendMessageW(m_listObjects, LVM_INSERTITEMW, 0, (LPARAM)&lvi);

            wchar_t wtype[32];
            MultiByteToWideChar(CP_UTF8, 0, obj->type.c_str(), -1, wtype, 32);
            {LVITEMW li={};li.iSubItem=1;li.pszText=wtype;
             SendMessageW(m_listObjects,LVM_SETITEMTEXTW,row,(LPARAM)&li);}

            wchar_t wmag[16];
            swprintf(wmag, 16, L"%.1f", obj->magnitude);
            {LVITEMW li={};li.iSubItem=2;li.pszText=wmag;
             SendMessageW(m_listObjects,LVM_SETITEMTEXTW,row,(LPARAM)&li);}

            // RA
            int rh = (int)obj->ra;
            int rm = (int)((obj->ra - rh) * 60.0);
            wchar_t wra[16]; swprintf(wra, 16, L"%dh%02dm", rh, rm);
            {LVITEMW li={};li.iSubItem=3;li.pszText=wra;
             SendMessageW(m_listObjects,LVM_SETITEMTEXTW,row,(LPARAM)&li);}

            // Dec
            char dsign = obj->dec >= 0 ? '+' : '-';
            int dd = (int)fabs(obj->dec);
            int dm = (int)((fabs(obj->dec) - dd) * 60.0);
            wchar_t wdec[16]; swprintf(wdec, 16, L"%c%d\xB0%02d'", dsign, dd, dm);
            {LVITEMW li={};li.iSubItem=4;li.pszText=wdec;
             SendMessageW(m_listObjects,LVM_SETITEMTEXTW,row,(LPARAM)&li);}

            row++;
        }

        printf("[GoToPanel] Populated list: %d objects\n", row);
    }

    void UpdateSlewStatus() {
        // Only poll the mount while a GoTo is actually in flight —
        // m_lastSlewing is seeded by DoGoTo. IsSlewing() is a serial
        // round-trip on the NexStar path, so don't call it idly, and
        // call it only ONCE per tick (it was previously called twice,
        // racing against the slew ending between the two calls).
        if (!m_lastSlewing) return;
        if (!m_mount || !m_mount->IsConnected()) { m_lastSlewing = false; m_slewWatch.Cancel(); return; }
        // Phase 157.0b: a GoTo that never arrives is a fault, not a long
        // slew. The mount is stopped, it is said, and nothing acquires.
        const double nowSec = (double)GetTickCount64() / 1000.0;
        if (m_slewWatch.Current() == raduk::core::SlewWatch::State::Idle)
            m_slewWatch.Start(nowSec);   // a GoTo seeded without DoGoTo still gets its limit
        switch (m_slewWatch.Update(nowSec, m_mount->IsSlewing())) {
        case raduk::core::SlewWatch::State::Slewing:
            SetWindowTextW(m_lblStatus, L"SLEWING...");
            break;
        case raduk::core::SlewWatch::State::TimedOut:
            m_lastSlewing = false;
            m_slewEndedMs = GetTickCount64();
            m_mount->CancelGoTo();
            m_mount->StopSlew(0);
            m_mount->StopSlew(1);
            SetWindowTextW(m_lblStatus, L"GOTO DID NOT FINISH - mount stopped; check it");
            raduk::core::CoreLog("[GoToPanel] GoTo to %s still slewing after %.0f s: stopped the mount\n",
                                 m_currentTarget.c_str(), m_slewWatch.Elapsed(nowSec));
            m_slewWatch.Cancel();
            break;
        default:   // arrived
            m_lastSlewing = false;
            m_slewEndedMs = GetTickCount64();   // phase 209.0: settle before a solve
            m_slewWatch.Cancel();
            SetWindowTextW(m_lblStatus, L"SLEW COMPLETE — consider plate solving");
            if (m_onGoToComplete) m_onGoToComplete(m_currentTarget);
            break;
        }
    }

    void DoGoTo(double ra_h, double dec_deg, const std::string& name) {
        if (!m_mount || !m_mount->IsConnected()) {
            SetStatus(L"No mount connected");
            return;
        }
        // Before the mount moves, not after: a solve-derived readout
        // must stop answering the moment the frame stops being the
        // frame that was solved.
        InvalidateWcs();
        m_currentTarget = name;
        if (m_onTargetChanged) m_onTargetChanged(name);
        if (m_onGoToStart) m_onGoToStart(ra_h, dec_deg, name);   // phase 176.0

        // Auto-load matching camera profile before slewing
        // e.g. "Jupiter" → loads Jupiter preset (gain, exp, ROI, WB)
        // Do this BEFORE the slew so camera is ready when mount arrives
        if (m_onProfileAutoLoad) m_onProfileAutoLoad(name);

        // Phase 6.6 left two problems with applying the pointing map,
        // and phase 123 settles them:
        //
        //  1. SIGN. The map holds truth minus reported. A GoTo drives
        //     until the REPORTED position is the target, leaving the
        //     telescope that error away, so the command is target MINUS
        //     the error. The old ApplyPointingCorrection added it.
        //
        //  2. A SYNC MAY SPEND THE DATA. Every lock syncs, so an error
        //     from last night may no longer exist. Whether it does is
        //     measured: each solve first grades what the map would have
        //     predicted there (PointingScore) against the error the
        //     mount really had at that moment, after every sync so far.
        //     If syncs spend the data, the score shows the map hurting.
        //
        // So the prediction is always reported, and applied only when
        // the owner sets PointingMapApply after the log's verdict says
        // a map helps on this mount.
        double predE = 0.0, predN = 0.0;
        double tAlt = 0.0, tAz = 0.0;
        bool predicted = false, applied = false;
        const double targetRA = ra_h, targetDec = dec_deg;
        const int applyMode = raduk::core::RigConfig::Get().pointingMapApply;
        if (raduk::core::RigConfig::Get().SiteIsSet()) {
            raduk::core::RADecToAltAzNow(ra_h, dec_deg, tAlt, tAz);
            // Below the horizon there is nothing to correct for, and
            // the map has no entries there anyway.
            if (tAlt > 0.0)
                predicted = PredictPointing(tAz, tAlt, applyMode == 2, predE, predN);
        }
        // Capped at a degree so a corrupt map cannot send the mount
        // anywhere strange; a real error that size wants a realignment.
        // Phase 176.2: the alt-az model, when it has points, replaces the
        // RA/Dec map (which is keyed in the wrong frame for an alt-az mount).
        const bool altAzApplied = m_altAzGoTo && m_altAzGoTo(ra_h, dec_deg);
        if (altAzApplied) applied = true;
        if (!altAzApplied && predicted && applyMode != 0 &&
            std::sqrt(predE * predE + predN * predN) < 3600.0) {
            raduk::sky::CorrectedCommand(targetRA, targetDec, predE, predN, ra_h, dec_deg);
            applied = true;
        }
        char buf[256];
        sprintf_s(buf, "Loading %s profile → slewing to %s (%.4fh, %.4f°)...",
                  name.c_str(), name.c_str(), ra_h, dec_deg);
        printf("[GoToPanel] %s\n", buf);
        wchar_t wbuf[256];
        MultiByteToWideChar(CP_UTF8, 0, buf, -1, wbuf, 256);
        SetStatus(wbuf);
        // Phase 67: let the cord-wrap guard veto this. Only the
        // user-initiated path is checked -- the sky survey below fires
        // dozens of slews unattended and must not raise a modal each
        // time.
        if (m_preSlew && !m_preSlew(ra_h, dec_deg)) {
            // Phase 184.0: the check now covers the Sun, the keep-out
            // sector and cord wrap; each one says which in its own dialog.
            SetStatus(L"Slew cancelled");
            return;
        }
        if (!m_mount->GoToRADec(ra_h, dec_deg)) {
            // Refused below this panel -- the Sun guard (184.0) or a mount
            // that would not take the command. The reason is on the
            // notification bar; nothing here is left saying "slewing".
            SetStatus(L"Slew not sent - see the notification bar");
            return;
        }
        m_goToIssued = true;                                    // phase 162
        m_lastSlewing = true;
        m_slewWatch.Start((double)GetTickCount64() / 1000.0);   // phase 157.0b
        if (predicted) {
            char cb[220];
            sprintf_s(cb, "Pointing map (%s) predicts %+.0f\" east, %+.0f\" north here - %s",
                      applyMode == 2 ? "tonight" : "all nights", predE, predN,
                      altAzApplied ? "not applied (the alt-az model or the last lock's offset was)"
                      : applied ? "applied to the slew"
                              : (applyMode ? "not applied, over the 1 degree cap"
                                           : "not applied (PointingMapApply=0)"));
            if (m_onLog) m_onLog(cb);
        }
        // Phase 162: a Moon map steps the mount dozens of times, and the
        // four framing lines are about a mosaic it is not making.
        if (m_quietGoTo) return;
        ReportFraming(name);
        ReportLunarFeature(name);
    }

public:
    // ── Phase 162: a section of the Moon map ────────────────────
    //
    // A slew like any other to the Moon -- the Moon's profile and
    // tracking rate, the pointing map, the cord-wrap veto, the stuck-slew
    // watch, and acquisition armed when it lands -- to coordinates that
    // are a place on the disc and not its centre. False with the reason
    // when the slew did not go, which a sequence has to know.
    bool RequestMoonSection(double raH, double decDeg, std::string& why) {
        if (!m_mount || !m_mount->IsConnected()) { why = "no mount connected"; return false; }
        if (m_mosaic.Running()) { why = "a mosaic is running"; return false; }
        m_quietGoTo  = true;
        m_goToIssued = false;
        DoGoTo(raH, decDeg, "Moon");
        m_quietGoTo = false;
        if (!m_goToIssued) { why = "the slew was refused: cord wrap"; return false; }
        return true;
    }
    // ── Phase 163: a night plan's GoTo ──────────────────────────
    //
    // The same GoTo as a click in the lists: the target's profile, the
    // pointing map, the cord-wrap veto, the stuck-slew watch, and the
    // search armed when it lands. By exact name, and false with the
    // reason when the slew did not go.
    bool RequestGoToNamed(const std::string& name, std::string& why) {
        if (!m_mount || !m_mount->IsConnected()) { why = "no mount connected"; return false; }
        if (m_mosaic.Running()) { why = "a mosaic is running"; return false; }
        double ra = 0.0, dec = 0.0;
        if (!LookupNow(name, ra, dec)) { why = "no object called " + name; return false; }
        m_goToIssued = false;
        DoGoTo(ra, dec, CatalogName(name));
        if (!m_goToIssued) { why = "the slew was refused: cord wrap"; return false; }
        return true;
    }
private:
    bool m_quietGoTo  = false;
    bool m_goToIssued = false;

    bool IsLunarFeature(const std::string& name) const {
        for (const auto& o : m_catalog.Objects())
            if (o.name == name) return o.isLunarFeature();
        return false;
    }

    // ── Phase 115: is it lit, and can it be seen ────────────────
    //
    // Down the log for the reasons ReportFraming gives. It goes after
    // the slew and does not refuse one: the terminator may be an hour
    // away, and whether to wait is the operator's call.
    void ReportLunarFeature(const std::string& name) {
        if (!m_onLog) return;
        for (const auto& o : m_catalog.Objects()) {
            if (o.name != name || !o.isLunarFeature()) continue;
            const auto site = SiteObserver();
            const auto view = raduk::sky::LunarViewAt(
                                  raduk::sky::CurrentJD(), site);
            const auto spot = raduk::sky::LunarSpotAt(
                                  view, o.lunarLatDeg, o.lunarLonDeg);
            m_onLog(raduk::sky::DescribeLunarSpot(
                        name.c_str(), spot, view, o.lunarLonDeg,
                        o.lunarSizeKm));
            if (!site.set)
                m_onLog("No site set: that slew is up to a degree off, "
                        "which is several frames.");
            return;
        }
    }

    // ── Phase 97.4: say whether it fits, before the slew lands ──
    //
    // Phase 97 worked out that the Moon is 2.4 frames wide and 4.3
    // tall on this rig, that it needs eighteen panels, and that under
    // sidereal tracking the drift over those eighteen exceeds the
    // whole overlap -- so the mosaic does not close. None of that was
    // on any screen.
    //
    // It goes down m_onLog rather than into the panel's layout, which
    // is a deliberate choice and not laziness. The log already carries
    // the plate-scale comparison after every solve and the pointing
    // model's prediction after every corrected slew, so an operator
    // reads it; and a framing report has nothing to add on the great
    // majority of targets, which makes it exactly the wrong thing to
    // reserve permanent pixels for. Jupiter gets one line saying it
    // fits and the Moon gets four.
    //
    // Phrased for the moment it arrives: the slew has gone, and what
    // the operator decides next is whether to commit the next eight
    // minutes.
    void ReportFraming(const std::string& name) {
        if (!m_onLog) return;
        const auto sz = raduk::sky::PlanetApparentSizeAt(
                            name, raduk::sky::CurrentJD());
        if (!sz.valid) return;          // a star has no disc to frame

        // The LIVE frame, from SubmitFrame, not a nominal sensor size.
        // The whole point of the report is how much of the target fits
        // in the frame being captured right now, and a 640x480 crop
        // needs 432 panels where the full sensor needs 18.
        if (m_lastFrameW == 0 || m_lastFrameH == 0) return;
        const raduk::sky::FieldOfView fov = raduk::sky::FrameFov(
            (int)m_lastFrameW, (int)m_lastFrameH,
            raduk::core::RigConfig::Get().plateScaleArcsecPx);

        // The Sun drifts thirteen times slower than the Moon, which is
        // why the rate is chosen per target rather than assumed: a
        // solar mosaic closes under sidereal and a lunar one does not.
        const auto rate = raduk::core::IMount::RateForTarget(name.c_str());
        const double drift =
            rate == raduk::core::IMount::RATE_LUNAR
                ? raduk::sky::MOON_DRIFT_ARCSEC_PER_SEC
            : rate == raduk::core::IMount::RATE_SOLAR
                ? raduk::sky::SUN_DRIFT_ARCSEC_PER_SEC
                : 0.0;        // a planet is fixed against the stars

        // Whether the mount is ACTUALLY following the target, not
        // whether we asked it to. A driver may refuse the rate, and a
        // report that assumed success would tell the operator the
        // mosaic closes when it will not.
        const bool tracked =
            rate != raduk::core::IMount::RATE_SIDEREAL &&
            m_mount && m_mount->SupportsTrackingRate();

        for (const auto& line : raduk::sky::DescribeFraming(
                 name.c_str(), sz.framingArcsec / 60.0, fov,
                 MOSAIC_OVERLAP, tracked ? drift * LUNAR_RATE_RESIDUAL : drift,
                 MOSAIC_CAPTURE_SEC, MOSAIC_SETTLE_SEC, tracked)) {
            m_onLog(line);
        }
    }

    // The assumptions the report rests on, named rather than buried as
    // literals, because the settle time is a GUESS -- nobody has timed
    // an 8SE after a 10-arcmin slew, and it is the one input that
    // decides whether the drift budget is reachable. Clear-night item
    // 18 is about measuring it.
    static constexpr double MOSAIC_OVERLAP     = 0.20;
    static constexpr double MOSAIC_CAPTURE_SEC = 20.0;
    static constexpr double MOSAIC_SETTLE_SEC  =  8.0;
    // A mount at lunar rate still carries the error between a MEAN
    // rate and the true one, which varies a few per cent over the
    // month. Five per cent is the pessimistic end of that.
    static constexpr double LUNAR_RATE_RESIDUAL = 0.05;

    // ── Phase 209.0: the frame a solve uses, and its answer ─────
    //
    // UI thread. Refreshes m_lastFrameData from main's newest frame and
    // checks it is fit to solve. With no provider (the bench, or a
    // build that never set one) it keeps the old behaviour: whatever
    // SubmitFrame left.
    bool RefreshSolveFrame(std::string& why) {
        m_solveExposureMs = 0.0;
        m_solveFrameAgeMs = 0;
        if (!m_frameProvider) {
            if (m_lastFrameData.empty()) { why = "no frame from the camera yet; start the camera and press it again"; return false; }
            return true;
        }
        std::vector<uint8_t> mono;
        uint32_t w = 0, h = 0;
        uint64_t takenMs = 0;
        double expMs = 0.0;
        raduk::sky::SolveFrameState st;
        st.haveFrame    = m_frameProvider(mono, w, h, takenMs, expMs) &&
                          w > 0 && h > 0 && mono.size() == (size_t)w * h;
        st.frameMs      = takenMs;
        st.nowMs        = GetTickCount64();
        st.exposureMs   = expMs;
        st.goToInFlight = m_lastSlewing;
        st.slewEndedMs  = m_slewEndedMs;
        why = raduk::sky::SolveFrameRefusal(st);
        if (!why.empty()) return false;
        m_lastFrameData.swap(mono);
        m_lastFrameW = w;
        m_lastFrameH = h;
        m_solveExposureMs = expMs;
        m_solveFrameAgeMs = st.nowMs - takenMs;
        return true;
    }
    void SayStarted() {
        if (m_onSolveOutcome)
            m_onSolveOutcome(SolveOutcome::Started,
                raduk::sky::DescribeSolveStart(m_lastFrameW, m_lastFrameH,
                                               m_solveFrameAgeMs, m_solveExposureMs));
    }

    // UI thread: say it now. Worker thread: queue it for the next Tick
    // (or TickSlewStatus, which runs with this window closed).
    void SayRefused(const std::string& why) {
        const std::string line = "POINT SOLVE refused: " + why;
        std::wstring w(line.begin(), line.end());
        SetStatus(w.c_str());
        if (m_onSolveOutcome) m_onSolveOutcome(SolveOutcome::Refused, line);
    }
    void QueueSolveOutcome(SolveOutcome o, const std::string& line) {
        std::lock_guard<std::mutex> lk(m_solveOutcomeMx);
        m_solveOutcomes.emplace_back(o, line);
    }
    void DeliverSolveOutcomes() {
        std::vector<std::pair<SolveOutcome, std::string>> todo;
        {
            std::lock_guard<std::mutex> lk(m_solveOutcomeMx);
            todo.swap(m_solveOutcomes);
        }
        for (auto& [o, line] : todo) {
            raduk::core::ProbeW("[STATUS]", std::wstring(line.begin(), line.end()).c_str());
            if (m_onSolveOutcome) m_onSolveOutcome(o, line);
        }
    }

    // A manual solve searches wide. AutoSolveOnLock narrows the radius
    // to one degree and nothing ever widened it again, so after one
    // auto-solve a press with the mount a few degrees out could not
    // succeed. 30 is what it was before any auto-solve.
    static constexpr float kManualSearchRadiusDeg = 30.0f;

    void DoPlateSolve() {
        // The frame first, then ASTAP: the frame check is the part that
        // can be seen working on a machine with no ASTAP (the emulator).
        if (m_solver.IsSolving()) {
            SayRefused("a solve is already running");
            return;
        }
        std::string why;
        if (!RefreshSolveFrame(why)) { SayRefused(why); return; }
        if (!m_solver.IsAvailable()) {
            SayRefused("ASTAP not found. Install it from hnsky.org/astap.htm");
            return;
        }
        SayStarted();

        // Hint solver with current mount position
        m_solver.SetSearchRadius(kManualSearchRadiusDeg);
        if (m_mount && m_mount->IsConnected()) {
            double ra, dec;
            if (m_mount->GetRADec(ra, dec))
                m_solver.SetHint(ra, dec);
        }

        SetStatus(L"Plate solving...");
        printf("[GoToPanel] Starting plate solve\n");

        uint32_t fw = m_lastFrameW, fh = m_lastFrameH;
        auto* data = m_lastFrameData.data();
        const double expMs = m_solveExposureMs;

        const int gen = WcsGen();
        m_solver.SolveAsync(data, fw, fh,
            [this, fw, fh, gen, expMs](raduk::sky::SolveResult result) {
                // Called from worker thread — post to main thread via message
                if (result.solved) {
                    m_solvedRA  = result.ra;
                    m_solvedDec = result.dec;
                    m_hasSolution = true;
                    wchar_t msg[128];
                    swprintf(msg, 128,
                        L"SOLVED: RA=%.4fh Dec=%.4f° FoV=%.3f°",
                        result.ra, result.dec, result.fovW);
                    PostSolveStatus(msg);
                    PublishWcs(result, (int)fw, (int)fh, gen);
                    ReportPlateScale(result, fw);
                    char line[160];
                    snprintf(line, sizeof(line),
                             "SOLVE: solved RA %.4fh Dec %+.4f, field %.3f deg (not synced)",
                             result.ra, result.dec, result.fovW);
                    QueueSolveOutcome(SolveOutcome::Solved, line);
                    printf("[GoToPanel] Plate solve OK: RA=%.4fh Dec=%.4f°\n",
                           result.ra, result.dec);
                } else {
                    const std::string line = raduk::sky::DescribeSolveFailure(result.error, expMs);
                    wchar_t msg[128];
                    MultiByteToWideChar(CP_UTF8, 0,
                        result.error.c_str(), -1, msg, 128);
                    PostSolveStatus(msg);
                    m_hasSolution = false;
                    QueueSolveOutcome(SolveOutcome::Failed, line);
                }
            });
    }

    void DoPlateSolveAndSync() {
        // Combined solve+sync for alignment — called from SOLVE TO ALIGN button
        // and the control panel's POINT SOLVE -> SYNC.
        // Uses the same solve path but marks mount as PlateSynced after success
        // Phase 209.1: its own long frame, when main takes one.
        if (m_solveShotRequest && m_solveShotRequest()) return;

        // The frame first, then ASTAP: the frame check is the part that
        // can be seen working on a machine with no ASTAP (the emulator).
        if (m_solver.IsSolving()) {
            SayRefused("a solve is already running");
            return;
        }
        std::string why;
        if (!RefreshSolveFrame(why)) { SayRefused(why); return; }
        if (!m_solver.IsAvailable()) {
            SayRefused("ASTAP not found. Install it from hnsky.org/astap.htm");
            return;
        }
        SayStarted();
        RunSolveAndSync();
    }

    // The solve and sync themselves, on the frame now in m_lastFrameData.
    void RunSolveAndSync() {
        // Use current mount position as hint if available
        m_solver.SetSearchRadius(kManualSearchRadiusDeg);
        if (m_mount && m_mount->IsConnected()) {
            double ra, dec;
            if (m_mount->GetRADec(ra, dec))
                m_solver.SetHint(ra, dec);
        }

        // Phase 209.0: not "works great pointed at Jupiter, Saturn". A
        // planet exposure shows almost no stars; it is the stars that solve.
        SetStatus(L"Solving the live frame (needs stars: a second or more of exposure)...");

        const uint32_t sfw = m_lastFrameW, sfh = m_lastFrameH;
        const int sgen = WcsGen();
        const double expMs = m_solveExposureMs;
        m_solver.SolveAsync(m_lastFrameData.data(), sfw, sfh,
            [this, sfw, sfh, sgen, expMs](raduk::sky::SolveResult result) {
                // WORKER THREAD — only touch thread-safe state here.
                // No Win32 UI calls (EnableWindow, SetWindowText etc).
                // Tick() runs on main thread and applies pending UI changes.
                if (result.solved) {
                    m_solvedRA    = result.ra;
                    m_solvedDec   = result.dec;
                    m_hasSolution = true;

                    // Sync mount — serial I/O is mutex-protected, thread-safe
                    bool synced = false;
                    if (m_mount && m_mount->IsConnected()) {
                        if (!(m_syncOverride && m_syncOverride(result.ra, result.dec, "solve")))
                            m_mount->SyncRADec(result.ra, result.dec);
                        m_alignPoints++;
                        synced = true;
                    }

                    // Signal main thread to update UI via Tick()
                    m_pendingSyncSuccess.store(true);
                    PublishWcs(result, (int)sfw, (int)sfh, sgen);
                    ReportPlateScale(result, sfw);

                    wchar_t msg[128];
                    swprintf(msg, 128,
                        L"ALIGNED via plate solve — RA=%.4fh Dec=%.4f° — GoTo enabled",
                        result.ra, result.dec);
                    PostSolveStatus(msg);
                    char line[200];
                    snprintf(line, sizeof(line),
                             "POINT SOLVE: solved RA %.4fh Dec %+.4f, field %.3f deg; %s",
                             result.ra, result.dec, result.fovW,
                             synced ? "mount synced" : "no mount connected, nothing synced");
                    QueueSolveOutcome(SolveOutcome::Solved, line);
                    printf("[GoToPanel] Alignment via plate solve OK\n");
                    if (m_onSync) m_onSync(result.ra, result.dec);
                } else {
                    const std::string line = raduk::sky::DescribeSolveFailure(result.error, expMs);
                    wchar_t msg[128];
                    MultiByteToWideChar(CP_UTF8, 0,
                        result.error.c_str(), -1, msg, 128);
                    PostSolveStatus(msg);
                    QueueSolveOutcome(SolveOutcome::Failed, line);
                }
            });
    }

    void DoSync() {
        if (!m_hasSolution) {
            SetStatus(L"Solve the frame first before syncing");
            return;
        }
        if (!m_mount || !m_mount->IsConnected()) {
            SetStatus(L"No mount connected");
            return;
        }
        if (!(m_syncOverride && m_syncOverride(m_solvedRA, m_solvedDec, "solve")))
            m_mount->SyncRADec(m_solvedRA, m_solvedDec);
        m_alignPoints++;

        // Mark as plate-synced — GoTo now works even if HC wasn't aligned
        if (m_alignState != AlignState::Aligned)
            m_alignState = AlignState::PlateSynced;
        UpdateAlignmentUI();
        if (m_btnGoTo)      EnableWindow(m_btnGoTo, TRUE);
        if (m_btnGoToRuns)  EnableWindow(m_btnGoToRuns, TRUE);   // 182.1
        if (m_btnGoToCoord) EnableWindow(m_btnGoToCoord, TRUE);

        wchar_t msg[128];
        swprintf(msg, 128,
            L"SYNCED: RA=%.4fh Dec=%.4f° — Alignment points: %d",
            m_solvedRA, m_solvedDec, m_alignPoints);
        SetStatus(msg);

        wchar_t alnMsg[32];
        swprintf(alnMsg, 32, L"Alignment points: %d", m_alignPoints);
        SetWindowTextW(m_lblAlign, alnMsg);

        if (m_onSync) m_onSync(m_solvedRA, m_solvedDec);
        m_hasSolution = false; // require a new solve before next sync

        printf("[GoToPanel] Sync complete — %d alignment points\n", m_alignPoints);
    }

    void SetStatus(const wchar_t* msg) {
        raduk::core::ProbeW("[STATUS]", msg ? msg : L"");
        if (m_lblStatus) SetWindowTextW(m_lblStatus, msg);
    }

    // Thread-safe status update for solve callback
    void PostSolveStatus(const wchar_t* msg) {
        if (m_lblStatus) {
            // SetWindowText is thread-safe on Win32
            SetWindowTextW(m_lblStatus, msg);
        }
    }

    // Approximate Local Sidereal Time from UTC + observer longitude
    double ApproximateLST() const {
        using namespace raduk::sky;
        double jd  = CurrentJD();
        double T   = JD_to_T(jd);
        double gmst = 280.46061837 + 360.98564736629 * (jd - 2451545.0)
                    + 0.000387933 * T*T;
        gmst = NormDeg(gmst);
        double lst_deg = NormDeg(gmst + m_lon); // east positive
        return lst_deg / 15.0; // hours
    }

    // ── Win32 helpers ──────────────────────────────────────────
    // Phase 132.3b: owner-drawn, with the control panel's face
    // (FlatButton.h). Stock, these were the system-grey blocks 119.4
    // left in this window, and night vision could not reach them.
    HWND Button(const wchar_t* text, int x, int y, int w, int h, int id) {
        return CreateWindowExW(0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            x, y, w, h, m_hwnd,
            (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
    }
    HWND Edit(const wchar_t* text, int x, int y, int w, int h, int id) {
        return CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text,
            WS_CHILD | WS_VISIBLE | ES_LEFT | ES_AUTOHSCROLL,
            x, y, w, h, m_hwnd,
            (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
    }
    HWND Label(const wchar_t* text, int x, int y, int w, int h, int id = 0) {
        return CreateWindowExW(0, L"STATIC", text,
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            x, y, w, h, m_hwnd,
            (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
    }

    // ── Window proc ────────────────────────────────────────────
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg,
                                     WPARAM wParam, LPARAM lParam) {
        GoToPanel* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCT*>(lParam);
            self = static_cast<GoToPanel*>(cs->lpCreateParams);
            SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)self);
            self->m_hwnd = hwnd;
        } else {
            self = reinterpret_cast<GoToPanel*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

        switch (msg) {
            case WM_DRAWITEM: {
                auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
                if (dis && dis->CtlType == ODT_BUTTON) { DrawFlatButton(dis); return TRUE; }
                break;
            }
            case WM_CTLCOLORSTATIC:
            case WM_CTLCOLORBTN:        // phase 182.1: the seeing check box
            case WM_CTLCOLORLISTBOX:    // phase 182.1: the RUNS drop-downs
            case WM_CTLCOLOREDIT: {
                HDC hdc = (HDC)wParam;
                SetBkMode(hdc, OPAQUE);
                SetBkColor(hdc, Theme::NV(Theme::Rgb::PANEL));
                // Phase 132.3b: primary text, not the signal colour.
                // Every label and status line in this window was cyan,
                // which spent the one colour that now means "active".
                SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT));
                HBRUSH hBg = Theme::Brush(Theme::Rgb::PANEL);
                return (LRESULT)hBg;
            }
            case WM_ERASEBKGND: {
                HDC hdc = (HDC)wParam;
                RECT r; GetClientRect(hwnd, &r);
                HBRUSH hBg = Theme::Brush(Theme::Rgb::PANEL);
                FillRect(hdc, &r, hBg);
                return 1;
            }
            case WM_COMMAND: {
                int id = LOWORD(wParam);
                int notif = HIWORD(wParam);

                if (id == ID_BTN_SOLVE_ALIGN) {
                    // Plate solve current frame and sync — establishes alignment
                    // without needing the HC. After sync, GoTo is enabled.
                    self->SetStatus(L"Solving frame for alignment...");
                    self->DoPlateSolveAndSync();
                    return 0;
                }
                if (id == ID_BTN_MOON_MAP) {
                    if (self->m_onMoonMap) self->m_onMoonMap();
                    return 0;
                }
                if (id == ID_BTN_GOTO_RUNS && raduk::core::RigConfig::Get().goToRunsShown) {   // phase 182.1
                    int sel = ListView_GetNextItem(self->m_listObjects, -1, LVNI_SELECTED);
                    if (sel >= 0 && sel < (int)self->m_listItems.size()) {
                        const auto* obj = self->m_listItems[sel];
                        const RunsBound b = self->GetRunsBound();
                        if (self->m_onGoToRuns) self->m_onGoToRuns(obj->name, b);
                        self->DoGoTo(obj->ra, obj->dec, obj->name);
                    } else {
                        self->SetStatus(L"Select an object from the list first");
                    }
                    return 0;
                }
                if (id == ID_BTN_GOTO) {
                    // Get selected object from list
                    int sel = ListView_GetNextItem(self->m_listObjects, -1, LVNI_SELECTED);
                    if (sel >= 0 && sel < (int)self->m_listItems.size()) {
                        const auto* obj = self->m_listItems[sel];
                        self->DoGoTo(obj->ra, obj->dec, obj->name);
                    } else {
                        self->SetStatus(L"Select an object from the list first");
                    }
                    return 0;
                }
                if (id == ID_BTN_GOTO_COORD) {
                    wchar_t raBuf[32] = {}, decBuf[32] = {};
                    GetWindowTextW(self->m_editRA,  raBuf, 32);
                    GetWindowTextW(self->m_editDec, decBuf, 32);
                    double ra  = _wtof(raBuf);
                    double dec = _wtof(decBuf);
                    if (ra > 0 || dec != 0) {
                        self->DoGoTo(ra, dec, "Manual coords");
                    } else {
                        self->SetStatus(L"Enter RA (hours) and Dec (degrees)");
                    }
                    return 0;
                }
                if (id == ID_BTN_SOLVE) {
                    self->DoPlateSolve();
                    return 0;
                }
                if (id == ID_BTN_PUSHTO) {
                    self->TogglePushTo();
                    return 0;
                }
                if (id == ID_BTN_SYNC) {
                    self->DoSync();
                    return 0;
                }
                if (id == ID_BTN_STOP) {
                    // Before the axes, or its next rate undoes them.
                    self->StopSatellite("the stop button");
                    if (self->m_mount && self->m_mount->IsConnected()) {
                        self->m_mount->StopAll();
                    }
                    self->SetStatus(L"Slew stopped");
                    return 0;
                }
                if (id == ID_EDIT_SEARCH && notif == EN_CHANGE) {
                    wchar_t wbuf[128] = {};
                    GetWindowTextW(self->m_editSearch, wbuf, 128);
                    char buf[128] = {};
                    WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, buf, 128, nullptr, nullptr);
                    self->PopulateList(buf);
                    return 0;
                }
                // Phase 190.1
                if (id == ID_BTN_TRANSIT_FIND) {
                    self->m_transitNote.clear();
                    self->FindTransits();
                    return 0;
                }
                if (id == ID_BTN_TRANSIT_ARM) { self->ToggleTransitArm(); return 0; }
                if (id == ID_BTN_TRANSIT_MAP) { self->OpenTransitMap();   return 0; }
                // Phase 116
                if (id == ID_BTN_PASS_UPDATE) {
                    self->m_sat.Refresh(SiteObserver(), SatLimits(), true);
                    return 0;
                }
                if (id == ID_BTN_PASS_TRACK) {
                    self->ToggleSatTrack();
                    return 0;
                }
                if (id == ID_BTN_PASS_PLAN) {
                    self->PlanTheNight();
                    return 0;
                }
                if (id == ID_BTN_PASS_RUN) {
                    self->ToggleSatPlan();
                    return 0;
                }
                if (id == ID_BTN_FOLLOW) {
                    self->RequestFollow();
                    return 0;
                }
                if (id == ID_BTN_MOTION) {
                    self->RequestMotion();
                    return 0;
                }
                // Phase 163: the night plan. Everything goes through
                // main.cpp's one command path, as Dash and scenarios do.
                if (id == ID_BTN_NIGHT_PLAN) {
                    // 182.2: with the length box's visit length, kept.
                    if (self->m_onNightCmd) self->m_onNightCmd("PLAN", self->EditText(self->m_editNightLen));
                    return 0;
                }
                if (id == ID_BTN_NIGHT_SET || id == ID_BTN_NIGHT_REMOVE) {   // 182.2
                    const int row = self->m_listNightPlan
                        ? ListView_GetNextItem(self->m_listNightPlan, -1, LVNI_SELECTED) : -1;
                    const int visit = self->m_nightModel ? self->m_nightModel->VisitOfRow(row) : -1;
                    if (visit < 0) {
                        self->SetStatus(L"Select a planned visit in the plan first");
                        return 0;
                    }
                    if (self->m_onNightCmd) {
                        const std::string n = std::to_string(visit + 1);
                        if (id == ID_BTN_NIGHT_SET)
                            self->m_onNightCmd("SET", n + " " + self->EditText(self->m_editNightVisit));
                        else
                            self->m_onNightCmd("REMOVE", n);
                    }
                    return 0;
                }
                if (id == ID_BTN_NIGHT_RUN) {
                    if (self->m_onNightCmd) self->m_onNightCmd("RUN", "");
                    return 0;
                }
                if (id == ID_BTN_NIGHT_PAUSE) {
                    if (self->m_onNightCmd) self->m_onNightCmd("PAUSE", "");
                    return 0;
                }
                // Phase 14: GoTo from tonight planner
                if (id == ID_BTN_GOTO_TONIGHT) {
                    int sel = ListView_GetNextItem(self->m_listTonight, -1, LVNI_SELECTED);
                    if (sel >= 0 && sel < (int)self->m_plannerItems.size()) {
                        const auto& e = self->m_plannerItems[sel];
                        self->DoGoTo(e.ra, e.dec, e.name);
                        // Switch to GoTo tab so status is visible
                        self->ShowTab(0);
                        TabCtrl_SetCurSel(self->m_tabCtrl, 0);
                    } else {
                        self->SetStatus(L"Select an object from Tonight list first");
                    }
                    return 0;
                }
                // Phase 13: Survey start/stop
                if (id == ID_BTN_SURVEY) {
                    if (self->m_surveyRunning.load())
                        self->StopSurvey();
                    else
                        self->StartSurvey();
                    return 0;
                }
                break;
            }
            // Phase 13: Survey thread messages
            case WM_USER+20: {
                // Status string from survey thread
                auto* ws = reinterpret_cast<std::wstring*>(lParam);
                if (ws) { self->SetStatus(ws->c_str()); delete ws; }
                return 0;
            }
            case WM_USER+21: {
                // Survey thread requesting a plate solve of current frame
                // main.cpp wires this via SetSurveyFrameCallback
                if (self->m_onSurveyNeedFrame) self->m_onSurveyNeedFrame();
                return 0;
            }
            case WM_USER+22: {
                // Survey step complete — update label
                self->UpdateSurveyLabel();
                return 0;
            }
            case WM_USER+23: {
                // Survey fully complete
                self->UpdateSurveyLabel();
                SetWindowTextW(self->m_btnSurvey,
                    L"START SURVEY  (20 positions, ~15 min)");
                double mean = self->m_pointingModel.MeanError();
                wchar_t buf[128];
                swprintf(buf, 128,
                    L"Survey complete! %d points  Mean error: %.0f\"  "
                    L"GoTo accuracy improved.",
                    self->m_pointingModel.EntryCount(), mean);
                self->SetStatus(buf);
                return 0;
            }
            // Phase 14: tab switch
            case WM_NOTIFY: {
                auto* hdr = reinterpret_cast<NMHDR*>(lParam);
                if (!hdr) return 0;
                // Tab switch
                if (hdr->hwndFrom == self->m_tabCtrl
                        && hdr->code == TCN_SELCHANGE) {
                    int tab = TabCtrl_GetCurSel(self->m_tabCtrl);
                    self->ShowTab(tab);
                    self->PopulatePassesIfShown(tab);
                }
                // Single click on GoTo list → action popup
                if (hdr->hwndFrom == self->m_listObjects
                        && hdr->code == NM_CLICK) {
                    auto* nm = reinterpret_cast<NMITEMACTIVATE*>(lParam);
                    int row = nm->iItem;
                    if (row >= 0) {
                        wchar_t wname[64] = {};
                        LVITEMW li = {}; li.iItem = row;
                        li.iSubItem = 0; li.mask = LVIF_TEXT;
                        li.pszText = wname; li.cchTextMax = 64;
                        SendMessageW(self->m_listObjects, LVM_GETITEMW, 0, (LPARAM)&li);
                        char name[64] = {};
                        WideCharToMultiByte(CP_UTF8, 0, wname, -1, name, 64, nullptr, nullptr);
                        auto results = self->m_catalog.Search(name);
                        if (!results.empty()) {
                            const raduk::sky::SkyObject* obj = results[0];
                            double lstNow = self->LSTFromJD(raduk::sky::CurrentJD());
                            float alt = (float)raduk::sky::SkyObjectCatalog::CalcAlt(
                                obj->ra, obj->dec, lstNow, self->m_lat);
                            self->ShowActionPopup(self->m_listObjects, row,
                                obj->name, obj->ra, obj->dec,
                                alt, 0.0f, obj->magnitude);
                        }
                    }
                }
                // Phase 182.2: picking a visit in the plan puts its length
                // in the box beside SET, to change.
                if (hdr->hwndFrom == self->m_listNightPlan && hdr->code == LVN_ITEMCHANGED &&
                        !self->m_nightFilling) {
                    auto* nv = reinterpret_cast<NMLISTVIEW*>(lParam);
                    if ((nv->uChanged & LVIF_STATE) && (nv->uNewState & LVIS_SELECTED) &&
                        !(nv->uOldState & LVIS_SELECTED) && self->m_nightModel && self->m_editNightVisit) {
                        const int v = self->m_nightModel->VisitOfRow(nv->iItem);
                        const auto& plan = self->m_nightModel->Plan();
                        if (v >= 0 && v < (int)plan.visits.size()) {
                            wchar_t w[32];
                            swprintf(w, 32, L"%d", plan.visits[(size_t)v].RunMin());
                            SetWindowTextW(self->m_editNightVisit, w);
                        }
                    }
                }
                // Phase 163: a tick in the Tonight list is a target for
                // the night plan.
                if (hdr->hwndFrom == self->m_listTonight && hdr->code == LVN_ITEMCHANGED &&
                        !self->m_tonightFilling) {
                    auto* nv = reinterpret_cast<NMLISTVIEW*>(lParam);
                    if ((nv->uChanged & LVIF_STATE) &&
                        ((nv->uNewState ^ nv->uOldState) & LVIS_STATEIMAGEMASK) &&
                        (nv->uOldState & LVIS_STATEIMAGEMASK) != 0 &&
                        nv->iItem >= 0 && nv->iItem < (int)self->m_plannerItems.size()) {
                        const bool on = ((nv->uNewState & LVIS_STATEIMAGEMASK) >> 12) == 2;
                        if (self->m_onNightCmd)
                            self->m_onNightCmd(on ? "TICK" : "UNTICK", self->m_plannerItems[nv->iItem].name);
                    }
                }
                // Single click on Tonight list → action popup
                if (hdr->hwndFrom == self->m_listTonight
                        && hdr->code == NM_CLICK) {
                    auto* nm = reinterpret_cast<NMITEMACTIVATE*>(lParam);
                    int row = nm->iItem;
                    // Phase 163: not for a click on the tick box.
                    LVHITTESTINFO ht = {};
                    ht.pt = nm->ptAction;
                    ListView_SubItemHitTest(self->m_listTonight, &ht);
                    if (ht.flags & LVHT_ONITEMSTATEICON) row = -1;
                    if (row >= 0 && row < (int)self->m_plannerItems.size()) {
                        const auto& e = self->m_plannerItems[row];
                        self->ShowActionPopup(self->m_listTonight, row,
                            e.name, e.ra, e.dec,
                            e.altNow, e.azDeg, e.mag);
                    }
                }
                // Double-click on Tonight list → info panel (keep as shortcut)
                if (hdr->hwndFrom == self->m_listTonight
                        && (hdr->code == NM_DBLCLK || hdr->code == NM_RETURN)) {
                    int sel = ListView_GetNextItem(self->m_listTonight, -1, LVNI_SELECTED);
                    if (sel >= 0 && sel < (int)self->m_plannerItems.size()
                            && self->m_onInfo) {
                        const auto& e = self->m_plannerItems[sel];
                        self->m_onInfo(e.name, e.altNow, e.azDeg, e.mag);
                    }
                }
                return 0;
            }
            // P3.3: this panel has had WS_SIZEBOX since it was written
            // and never handled WM_SIZE, so dragging it larger left
            // every control where it was.
            case WM_SIZE:
                if (self && wParam != SIZE_MINIMIZED)
                    self->LayoutControls(LOWORD(lParam), HIWORD(lParam));
                return 0;

            case WM_CLOSE:
                ShowWindow(hwnd, SW_HIDE);
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    // ── Members ────────────────────────────────────────────────
    Tooltips m_tips;   // phase 181.2
    HWND m_hwnd    = nullptr;
    HWND m_parent  = nullptr;

    // Controls
    HWND m_editSearch    = nullptr;
    HWND m_listObjects   = nullptr;
    HWND m_btnGoTo       = nullptr;
    HWND m_btnMoonMap    = nullptr;   // phase 162b
    HWND m_comboRunsRule   = nullptr;  // phase 182.1
    HWND m_editRunsValue   = nullptr;
    HWND m_comboRunsWindow = nullptr;
    HWND m_chkRunsSeeing   = nullptr;
    HWND m_btnGoToRuns     = nullptr;
    HWND m_editRA        = nullptr;
    HWND m_editDec       = nullptr;
    HWND m_btnGoToCoord  = nullptr;
    HWND m_btnSolve      = nullptr;
    HWND m_btnPushTo     = nullptr;

    // ── Phase 30: push-to assistant ────────────────────────────
    // A repeating plate solve that says which way to move the
    // scope, for when the mount cannot be told to do it: not
    // connected, badly aligned, or being pushed by hand.
    //
    // The cadence is deliberately "as fast as solving allows"
    // rather than a timer. A solve takes 5 to 30 seconds and the
    // answer is stale the moment the scope moves, so the useful
    // rate is simply the solve rate. PUSHTO_MIN_GAP_MS exists only
    // so a fast FAILURE cannot spin the CPU.
    static constexpr uint64_t PUSHTO_MIN_GAP_MS = 1000;

    std::atomic<bool>      m_pushToActive{false};
    double                 m_pushToTargetRA  = 0.0;   // hours
    double                 m_pushToTargetDec = 0.0;   // degrees
    std::string            m_pushToName;
    uint64_t               m_pushToLastKickMs = 0;    // main thread only

    // Written by the solver worker, read by Tick on the main
    // thread. A mutex rather than atomics because the hint is a
    // struct and a half-updated one would point somebody the wrong
    // way, which is the single worst thing this feature can do.
    // Phase 47b: the last solve, on its way to the preview.
    std::mutex             m_wcsMutex;
    raduk::sky::SolveResult m_wcsResult;
    int                    m_wcsW = 0;
    int                    m_wcsH = 0;
    std::atomic<bool>      m_wcsFresh{false};
    std::atomic<int>       m_wcsGen{0};
    std::function<void(const raduk::sky::SolveResult&, int, int)> m_onWcs;

    std::mutex             m_pushToMutex;
    raduk::sky::PushToHint m_pushToHint;
    std::string            m_pushToLine;
    std::atomic<bool>      m_pushToFresh{false};
    HWND m_btnSync       = nullptr;
    HWND m_btnStop       = nullptr;
    HWND m_lblStatus     = nullptr;
    HWND m_lblAlign      = nullptr;
    HWND m_lblAlignState = nullptr;   // alignment banner
    HWND m_btnSolveAlign = nullptr;   // "SOLVE TO ALIGN" button

    // Phase 14: Session Planner controls
    HWND m_tabCtrl        = nullptr;
    HWND m_listTonight    = nullptr;
    HWND m_btnGoToTonight = nullptr;
    HWND m_lblTonightHdr  = nullptr;
    // Phase 163: the night plan for planets and stars.
    HWND m_btnNightPlan   = nullptr;
    HWND m_btnNightRun    = nullptr;
    HWND m_btnNightPause  = nullptr;   // 163b
    HWND m_editNightLen   = nullptr;   // 182.2
    HWND m_editNightVisit = nullptr;
    HWND m_btnNightSet    = nullptr;
    HWND m_btnNightRemove = nullptr;
    bool m_nightFilling   = false;     // the plan list is being rebuilt
    bool m_nightPauseShown = false;
    HWND m_listNightPlan  = nullptr;
    HWND m_lblNightState  = nullptr;
    bool m_tonightFilling = false;
    std::vector<std::string> m_nightTicked;
    raduk::app::NightPlanController* m_nightModel = nullptr;
    std::function<void(const std::string&, const std::string&)> m_onNightCmd;
    std::vector<std::string> m_nightCandidates;
    double m_nightCandidatesJd = 0.0;
    std::string m_nightStateShown;
    bool m_nightRunShown = false;
    HWND m_lblPassHdr     = nullptr;
    HWND m_listPasses     = nullptr;
    HWND m_btnPassUpdate  = nullptr;
    HWND m_btnPassTrack   = nullptr;
    HWND m_btnPassPlan    = nullptr;
    HWND m_btnPassRun     = nullptr;
    HWND m_editTarget     = nullptr;
    HWND m_btnFollow      = nullptr;
    HWND m_btnMotion      = nullptr;
    raduk::core::SatPlanRunner m_plan;
    std::vector<raduk::core::SatPassRow> m_planRows;
    bool m_planShown = false;
    HWND m_lblPassState   = nullptr;
    std::string m_passStateShown;
    std::string m_pendingSatFollow;   // phase 131
    std::string m_scenarioArmed;      // phase 131: the satellite arm-pass picked
    bool m_passTrackShown = false;
    std::vector<raduk::core::SatPassRow> m_passRows;
    std::function<std::string(const raduk::sky::SatPassInfo&)> m_satPreflight;
    raduk::core::SatDesk m_sat;
    int  m_activeTab      = 0;
    // Phase 190.1: the Transits tab.
    HWND m_lblTransitHdr   = nullptr;
    HWND m_listTransits    = nullptr;
    HWND m_btnTransitFind  = nullptr;
    HWND m_btnTransitArm   = nullptr;
    HWND m_btnTransitMap   = nullptr;
    HWND m_lblTransitState = nullptr;
    raduk::core::TransitDesk m_transits;
    std::vector<raduk::core::TransitRow> m_transitRows, m_transitStandIn;
    bool   m_transitSearched = false;
    bool   m_transitArmedShown = false;
    double m_transitDays = raduk::core::kTransitDefaultDays;
    std::string m_transitStatus, m_transitRunText, m_transitNote, m_transitStateShown;
    TransitArmFn m_onTransitArm;
    std::function<void()> m_onTransitCancel;
    std::function<void(const std::string&)> m_onOpenUrl;
    std::vector<PlannerEntry> m_plannerItems;

    // Data
    raduk::sky::SkyObjectCatalog m_catalog;
    raduk::sky::ASTAPSolver      m_solver;
    raduk::core::IMount*         m_mount = nullptr;

    std::vector<const raduk::sky::SkyObject*> m_listItems;

    // Latest frame for plate solving
    std::vector<uint8_t> m_lastFrameData;
    uint32_t             m_lastFrameW = 0;
    uint32_t             m_lastFrameH = 0;

    // Solve state
    bool   m_hasSolution = false;
    double m_solvedRA    = 0.0;
    double m_solvedDec   = 0.0;
    std::atomic<bool> m_pendingSyncSuccess{false}; // set by solver thread, cleared by Tick()

    // Phase 209.0: the live frame on request, and every solve's answer
    // to main.cpp (start, success, failure) wherever it was pressed.
    FrameProvider      m_frameProvider;
    SolveOutcomeFn     m_onSolveOutcome;
    std::mutex         m_solveOutcomeMx;
    std::vector<std::pair<SolveOutcome, std::string>> m_solveOutcomes;  // worker -> UI
    double             m_solveExposureMs = 0.0;   // exposure of the frame being solved
    uint64_t           m_solveFrameAgeMs = 0;     // its age at the press
    std::function<bool()> m_solveShotRequest;     // phase 209.1
    uint64_t           m_slewEndedMs = 0;         // when the last GoTo arrived

    // Alignment state machine
    AlignState m_alignState = AlignState::Unknown;

    // GoTo state
    bool        m_lastSlewing   = false;
    raduk::core::SlewWatch m_slewWatch;   // phase 157.0b
    int         m_alignPoints   = 0;
    std::string m_currentTarget;
    std::function<void(const std::string&)> m_onTargetChanged;
    std::function<void(double, double, const std::string&)> m_onGoToStart;   // phase 176.0

    // Observer location — 0,0 until SetLocation() wires in RigConfig
    double m_lat = 0.0;
    double m_lon = 0.0;

    // Callbacks
    std::function<void(const std::string&)> m_onGoToComplete;

    // Phase 97.5: mosaic execution. The runner is a pure state
    // machine; these are the handles the panel holds for it.
    raduk::sky::MosaicRunner m_mosaic;
    std::string m_mosaicTarget;
    double m_mosaicRa = 0.0, m_mosaicDec = 0.0;
    bool   m_mosaicWasRunning = false;
    std::function<bool(int,int)> m_mosaicBegin;
    std::function<void()>        m_mosaicEnd;
    std::function<void(const std::string&)> m_onProfileAutoLoad;
    std::function<void(const std::string&)> m_onLog;
    std::atomic<double> m_pixelUm{0.0};
    std::function<bool(double,double)>  m_preSlew;   // cord-wrap guard
    std::function<void(double,double)>      m_onSync;
    std::function<void(const std::string&, float, float, float)> m_onInfo;

    // Phase 6.6: auto solve+sync on Stage 3 lock
    std::atomic<bool>           m_autoSolving{false};
    raduk::sky::PointingModel   m_pointingModel;
    std::function<bool(double&, double&)>                 m_altAzGoTo;      // 176.2
    std::function<bool(double, double, const char*)>      m_syncOverride;   // 176.2
    // Phase 123: graded on every solve. Filled from the CSV on first
    // use by replaying each past solve, so the verdict covers them all.
    raduk::sky::PointingScore   m_pointingScore;
    bool                        m_scoreLoaded = false;
    std::mutex                  m_scoreMutex;
    void EnsureScoreLocked() {
        if (m_scoreLoaded) return;
        m_scoreLoaded = true;
        for (const auto& o : m_pointingModel.Observations()) m_pointingScore.Observe(o);
    }
    std::function<void(bool, const std::string&, double, const std::string&)>
                                m_onAutoSolveComplete;

    // Phase 13: Sky Survey
    std::vector<SurveyPoint>    m_surveyGrid;
    int                         m_surveyIdx        = 0;
    std::atomic<bool>           m_surveyRunning{false};
    std::atomic<bool>           m_surveyAbort{false};
    std::atomic<bool>           m_surveySolveReady{false};
    bool                        m_surveyLastSolved = false;
    HWND                        m_btnSurvey        = nullptr;
    HWND                        m_lblSurvey        = nullptr;

    // ── P3.3: the section headings, and the layout's own state ──
    //
    // These labels used to be created and their handles thrown away,
    // which was fine while nothing ever moved them. LayoutControls has
    // to move everything or the stack comes apart, so they are kept.
    HWND                        m_lblSearch        = nullptr;
    HWND                        m_lblRA            = nullptr;
    HWND                        m_lblDec           = nullptr;
    HWND                        m_hdrAlign         = nullptr;
    HWND                        m_hdrCatalog       = nullptr;
    HWND                        m_hdrManual        = nullptr;
    HWND                        m_hdrSolve         = nullptr;
    HWND                        m_hdrSurvey        = nullptr;
    HFONT                       m_uiFont           = nullptr;
    int                         m_fontPx           = 0;
    std::function<void()>       m_onSurveyNeedFrame;
    std::function<void()>       m_onMoonMap;      // phase 162b
    std::function<void(const std::string&, const RunsBound&)> m_onGoToRuns;   // phase 182.1
};

} // namespace raduk::gui
