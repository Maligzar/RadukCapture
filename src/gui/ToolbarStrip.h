#pragma once
// ============================================================
// ToolbarStrip.h — Win32 native button toolbar for RadukCapture
//
// A WS_CHILD HWND containing owner-drawn buttons, two rows of them,
// above the D2D preview area. Where they go is ToolbarLayout.h, which
// is arithmetic and is tested; how they look is DrawButton below.
//
// Button IDs start at ID_TB_FIRST. Caller wires WM_COMMAND via
// SetCommandCallback.
//
// Phase 111: these were stock BS_PUSHBUTTONs, which cannot follow
// night vision and could show "active" only by bold type or a marker
// in the label. A button now has a state and is painted from it.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "Theme.h"
#include "ToolbarLayout.h"
#include "../core/HardwareLink.h"   // Phase 46: what the [HW] button shows
#include "../core/TestProbe.h"      // Phase 125: scenarios read the labels
#include "../core/RigConfig.h"
#include "../core/ReportOutbox.h"   // 2026-12-23: REPORT reads UNSENT while reports wait
#include "Tooltips.h"                // phase 181.1
#include <windows.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <functional>
#include <cstdio>
#include <string>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "uxtheme.lib")

namespace raduk::gui {

// One resolution preset. FULL is first because it is the default and the
// widest field -- the one to come back to when a crop went wrong.
struct ResPreset { const wchar_t* label; int w; int h; };
static constexpr ResPreset kResPresets[] = {
    { L"FULL",    0,    0 },   // whole sensor, widest FOV: the camera's own size
                               // (phase 149.0), set by SetFullSensor
    { L"1920", 1920, 1080 },
    { L"1280", 1280,  960 },   // what [ROI] crops to
    { L"640",   640,  480 },   // high frame rate
    // 2026-12-12, the owner: "another ROI tighter than 640 for the
    // center". 480x360 and not 320x240: Jupiter is about 45 arcsec, some
    // 220 px at this rig's 0.2 arcsec/px, which 240 rows would barely hold
    // and the follower would have no room to move it in.
    { L"480",   480,  360 },
};
static constexpr int kResPresetCount =
    (int)(sizeof(kResPresets) / sizeof(kResPresets[0]));

// Each preset's button, in the table's order. The first four ids run on
// from ID_TB_RES_FULL; 480 came later, after the ids that follow 640 were
// taken, so it is looked up here rather than worked out by subtraction.
static constexpr int kResPresetIds[] = {
    ID_TB_RES_FULL, ID_TB_RES_1920, ID_TB_RES_1280, ID_TB_RES_640, ID_TB_RES_480,
};
static_assert((int)(sizeof(kResPresetIds) / sizeof(kResPresetIds[0])) == kResPresetCount,
              "resolution button ids and kResPresets have drifted apart");
// The preset a button id stands for, or -1.
constexpr int ResPresetIndex(int id) {
    for (int i = 0; i < kResPresetCount; i++) if (kResPresetIds[i] == id) return i;
    return -1;
}

class ToolbarStrip {
public:
    // Phase 149.0: FULL is the connected camera's sensor, not a number in code.
    void SetFullSensor(int w, int h) { if (w > 0 && h > 0) { m_fullW = w; m_fullH = h; } }
    int  PresetW(int i) const { return kResPresets[i].w > 0 ? kResPresets[i].w : m_fullW; }
    int  PresetH(int i) const { return kResPresets[i].h > 0 ? kResPresets[i].h : m_fullH; }

    ToolbarStrip() = default;
    ~ToolbarStrip() {
        if (m_viewHwnd) { DestroyWindow(m_viewHwnd); m_viewHwnd = nullptr; }
        if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
        if (m_font) { DeleteObject(m_font);  m_font = nullptr; }
        if (m_fontIcon) { DeleteObject(m_fontIcon); m_fontIcon = nullptr; }
        if (m_fontActive) { DeleteObject(m_fontActive); m_fontActive = nullptr; }
    }

    // Create the toolbar as a WS_CHILD of mainHwnd.
    // panelWidth: right panel width — toolbar spans (clientW - panelWidth).
    bool Create(HWND mainHwnd, int panelWidth) {
        m_mainHwnd   = mainHwnd;
        m_panelWidth = panelWidth;

        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = ToolbarWndProc;
        wc.hInstance     = GetModuleHandle(nullptr);
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(Theme::NV(Theme::Rgb::PANEL)); // --bg-panel
        wc.lpszClassName = L"RadukToolbarStrip";
        RegisterClassExW(&wc); // ignore already-registered error

        RECT cr; GetClientRect(mainHwnd, &cr);
        int w = TOOLBAR_RAIL_W;
        int h = cr.bottom;

        m_hwnd = CreateWindowExW(
            0, L"RadukToolbarStrip", L"",
            WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
            0, 0, w, h,
            mainHwnd, nullptr, GetModuleHandle(nullptr), this);
        // Phase 120: the view controls, floated over the image. A sibling
        // on top: the preview has WS_CLIPSIBLINGS, so it paints round this.
        m_viewHwnd = CreateWindowExW(
            0, L"RadukToolbarStrip", L"",
            WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
            0, 0, ViewStripWidth(), kViewBtnH,
            mainHwnd, nullptr, GetModuleHandle(nullptr), this);

        if (!m_hwnd) {
            printf("[ToolbarStrip] CreateWindowExW failed: %lu\n", GetLastError());
            return false;
        }

        // Font: Space Mono 9pt for inactive, bold for active
        m_font = CreateFontW(-Theme::Type::BODY, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                              L"Space Mono");
        if (!m_font)
            m_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

        m_fontActive = CreateFontW(-Theme::Type::BODY, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                    CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                    L"Space Mono");
        if (!m_fontActive) m_fontActive = m_font;
        m_fontIcon = CreateFontW(-24, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                 L"Segoe MDL2 Assets");

        BuildButtons();
        PlaceButtons(h);
        AddTips();
        printf("[ToolbarStrip] Created (%dx%d)\n", w, h);
        return true;
    }

    // Reposition and resize when main window resizes
    void SnapToMainWindow(int notifH = 0) {
        if (!m_hwnd || !m_mainHwnd) return;
        RECT cr; GetClientRect(m_mainHwnd, &cr);
        SetWindowPos(m_hwnd, nullptr, 0, 0, TOOLBAR_RAIL_W, cr.bottom,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        PlaceButtons(cr.bottom);
        if (m_viewHwnd)
            SetWindowPos(m_viewHwnd, HWND_TOP, TOOLBAR_RAIL_W + Theme::Space::SM,
                         TOOLBAR_HEIGHT + notifH + Theme::Space::SM,
                         ViewStripWidth(), kViewBtnH, SWP_NOACTIVATE);
    }

    // Phase 120: the control panel owns the buttons on its tabs, and
    // rebuilds them, so it hands the handles here. State lives here, so
    // a button coming back from a hidden tab shows the truth at once.
    void Adopt(int id, HWND h) {
        const int i = Index(id);
        if (i < 0 || i >= kToolbarButtons) return;
        m_btn[i] = h;
        if (h) SetWindowTheme(h, L"", L"");
    }
    void DrawAdopted(const DRAWITEMSTRUCT* dis) { DrawButton(dis); }

    HWND Handle() const { return m_hwnd; }

    // Wire all button actions
    void SetCentroidCallback(std::function<void()> cb) { m_onCentroid = cb; }
    void SetLockCallback    (std::function<void()> cb) { m_onLock     = cb; }
    void SetROICallback     (std::function<void()> cb) { m_onROI      = cb; }
    void SetColorCallback   (std::function<void()> cb) { m_onColor    = cb; }
    void SetMapCallback     (std::function<void()> cb) { m_onMap      = cb; }
    void SetGoToCallback    (std::function<void()> cb) { m_onGoTo     = cb; }
    void SetReticleCallback (std::function<void()> cb) { m_onReticle  = cb; }
    void SetClipCallback    (std::function<void()> cb) { m_onClip     = cb; }
    void SetHelpCallback    (std::function<void()> cb) { m_onHelp     = cb; }
    void SetAICallback      (std::function<void()> cb) { m_onAI       = cb; }
    void SetExitCallback    (std::function<void()> cb) { m_onExit     = cb; }
    void SetGhostCallback   (std::function<void()> cb) { m_onGhost    = cb; }
    // Phase 46: one press connects what is missing, or disconnects
    // everything when all three are up. The decision is
    // raduk::core::NextAction's, not this button's.
    void SetHardwareCallback(std::function<void()> cb) { m_onHardware = cb; }
    // Opens RadukCaptureDashboard.html in the browser with the access
    // token already in it, so nobody has to copy WsToken out of rig.ini.
    void SetDashCallback    (std::function<void()> cb) { m_onDash     = cb; }
    // Phase 124: every session's figures, built and opened as a page.
    void SetStatsCallback   (std::function<void()> cb) { m_onStats    = cb; }
    // Phase 162b: opens or closes the Moon map, as Y does.
    void SetMoonCallback    (std::function<void()> cb) { m_onMoon     = cb; }
    void SetReportCallback  (std::function<void()> cb) { m_onReport   = cb; }   // phase 171
    void SetToolsCallback   (std::function<void()> cb) { m_onTools    = cb; }   // 2026-11-28
    void SetPrefsCallback   (std::function<void()> cb) { m_onPrefs    = cb; }   // 2026-12-15: Settings
    void SetDbCallback      (std::function<void()> cb) { m_onDb       = cb; }   // phase 206.0: Databases
    // Phase 125: press a button by its resting label, as a scenario does.
    bool PressByLabel(const std::wstring& name) {
        auto match = [&](const ToolbarItem& d) { return _wcsicmp(d.label, name.c_str()) == 0; };
        int id = 0;
        for (const ToolbarItem& d : kRailItems)   if (match(d)) id = d.id;
        for (const ToolbarItem& d : kViewItems)   if (match(d)) id = d.id;
        for (const ToolbarItem& d : kCameraItems) if (match(d)) id = d.id;
        for (const ToolbarItem& d : kMountItems)  if (match(d)) id = d.id;
        return id && HandleCommand(MAKEWPARAM(id, BN_CLICKED));
    }

    // The same action as the K key, which had no button.
    void SetStackCallback   (std::function<void()> cb) { m_onStack    = cb; }
    void SetFollowCallback  (std::function<void()> cb) { m_onFollow   = cb; }
    // 2026-12-12: lit, it also says who centres the planet while PLANET
    // LOCK is locked: plain FOLLOW is the mount (the default), AUTO hands
    // over high in the sky, WIN leaves it to the window. 0, 1, 2 as in
    // FollowHandoffMode.
    void SetFollowOn(bool on, int handoff = 0) {
        const wchar_t* label = !on ? L"FOLLOW"
                             : handoff == 1 ? L"FOLLOW AUTO"
                             : handoff == 2 ? L"FOLLOW WIN" : L"FOLLOW";
        Show(ID_TB_FOLLOW, label, on ? State::Active : State::Idle);
    }
    void SetDerotCallback   (std::function<void()> cb) { m_onDerot    = cb; }
    void SetDerotStop(bool stop) {
        Show(ID_TB_DEROT, stop ? L"DEROT STOP" : L"DEROT WARN",
             stop ? State::Active : State::Idle);
    }
    void SetRunsCallback    (std::function<void()> cb) { m_onRuns     = cb; }
    // Phase 113: lit with the run under way, which is all that fits.
    // 2026-12-06: "#2 WAIT" while it waits between runs (the OUTPUT tab's
    // button says what for, and how long).
    void SetRuns(bool active, int ordinal, bool waiting = false) {
        wchar_t lbl[16];
        swprintf(lbl, 16, waiting ? L"#%d WAIT" : L"#%d", ordinal);
        Show(ID_TB_RUNS, active ? lbl : L"RUNS",
             active ? State::Active : State::Idle);
    }
    // Phase 45: the reticle button cycles shapes, so its label has to
    // name the shape rather than just ON.
    void SetReticleShapeLabel(const wchar_t* lbl) {
        m_reticleLabel = ReticleButtonLabel(lbl ? lbl : L"RETICLE");
        Show(ID_TB_RETICLE, m_reticleLabel.c_str(), StateOf(ID_TB_RETICLE));
    }

    // Resolution: called with the preset's sensor dimensions.
    void SetFramingShotCallback(std::function<void()> cb) { m_onFrame = cb; }
    void SetResolutionCallback(std::function<void(int,int)> cb) { m_onRes = cb; }
    // Bit depth: called with 8 or 16.
    void SetBitDepthCallback  (std::function<void(int)> cb)     { m_onBits = cb; }

    // Phase 84: show which format is live. Separate from UpdateStates
    // because the format changes on a camera reconfigure rather than
    // every render tick, and reusing that already-eleven-argument
    // signature to carry it would have made both harder to read.
    void UpdateFormat(int roiW, int roiH, int bits) {
        if (!m_hwnd) return;
        // A size no preset matches -- a dragged box, or a crop from
        // [ROI] that is not 1280x960 because the sensor clamped it.
        // Every preset reads inactive, which is correct: none is live.
        for (int i = 0; i < kResPresetCount; i++) {
            const bool active = (PresetW(i) == roiW && PresetH(i) == roiH);
            Toggle(kResPresetIds[i], kResPresets[i].label, active);
        }
        Toggle(ID_TB_BIT8,  L"8b",  bits == 8);
        Toggle(ID_TB_BIT16, m_bitsCaution ? L"16b!" : L"16b", bits == 16);
    }
    // 2026-12-12, the owner: a planet set to record in 16-bit reads
    // "16b!" (BitDepthAdvice.h). Kept here so every UpdateFormat caller
    // keeps it without a new argument.
    void SetBitsCaution(bool on) {
        if (on == m_bitsCaution) return;
        m_bitsCaution = on;
        if (!m_hwnd) return;
        Toggle(ID_TB_BIT16, on ? L"16b!" : L"16b", StateOf(ID_TB_BIT16) == State::Active);
    }

    // Phase 46: which devices are live. Separate from UpdateStates for
    // the same reason UpdateFormat is -- this changes when hardware
    // comes or goes, not every render tick. "2/3" says how many to go
    // looking for, and an unlit button at a glance means nothing is
    // talking to the app.
    void UpdateHardware(const raduk::core::DeviceLinks& links) {
        if (!m_hwnd) return;
        wchar_t w[24] = {};
        StripBrackets(raduk::core::LinkLabel(links).c_str(), w, 24);
        const int n = links.Count();
        Show(ID_TB_HW, w, n == 3 ? State::Active
                        : n > 0  ? State::Ready : State::Idle);
    }

    // Update button labels to reflect active state — only repaints when changed
    void UpdateStates(int acqStage, bool lockReady, bool roiReady,
                      bool colorActive, bool mapVisible, bool gotoVisible,
                      bool reticleVisible, bool clipVisible = false,
                      bool helpVisible = false, bool aiVisible = false,
                      bool ghostActive = false) {
        if (!m_hwnd) return;

        // Stage values (AcquisitionStage): 0 Off, 1 Searching,
        // 2 Calibrating (Phase 51), 3 Centering, 4 Locked
        Show(ID_TB_CENTROID, L"CENTROID",
             acqStage >= 3 ? State::Active :
             acqStage >= 1 ? State::Ready  : State::Idle);
        Show(ID_TB_LOCK, acqStage == 2 ? L"LOCK CAL\u2026" : L"LOCK",
             acqStage >= 3                   ? State::Active :
             (acqStage == 2 || lockReady)    ? State::Ready  : State::Idle);
        Show(ID_TB_ROI, L"ROI",
             acqStage >= 4 ? State::Active :
             roiReady      ? State::Ready  : State::Idle);

        Toggle(ID_TB_COLOR,   L"COLOR",               colorActive);
        Toggle(ID_TB_MAP,     L"MAP",                 mapVisible);
        Toggle(ID_TB_GOTO,    L"GOTO",                gotoVisible);
        Toggle(ID_TB_RETICLE, m_reticleLabel.c_str(), reticleVisible);
        Toggle(ID_TB_CLIP,    L"CLIP",                clipVisible);
        Toggle(ID_TB_HELP,    L"HELP",                helpVisible);
        Toggle(ID_TB_AI,      L"AI",                  aiVisible);
        Toggle(ID_TB_GHOST,   L"GHOST",               ghostActive);
    }

    // 2026-12-23: REPORT reads UNSENT, amber, while any report waits to be
    // sent to GitHub (core/ReportOutbox.h); the button still opens REPORT.
    void SetReportsWaiting(int waiting) {
        if (!m_hwnd) return;
        Show(ID_TB_REPORT, raduk::core::report::WaitingLabel(waiting), waiting > 0 ? State::Ready : State::Idle);
    }

    // Handle WM_COMMAND forwarded from main window — returns true if consumed
    bool HandleCommand(WPARAM wParam) {
        int id = LOWORD(wParam);
        if (id < ID_TB_FIRST || id > ID_TB_LAST) return false;
        switch (id) {
            case ID_TB_CENTROID: if (m_onCentroid) m_onCentroid(); return true;
            case ID_TB_LOCK:     if (m_onLock)     m_onLock();     return true;
            case ID_TB_ROI:      if (m_onROI)      m_onROI();      return true;
            case ID_TB_COLOR:    if (m_onColor)    m_onColor();    return true;
            case ID_TB_MAP:      if (m_onMap)      m_onMap();      return true;
            case ID_TB_GOTO:     if (m_onGoTo)     m_onGoTo();     return true;
            case ID_TB_RETICLE:  if (m_onReticle)  m_onReticle();  return true;
            case ID_TB_CLIP:     if (m_onClip)     m_onClip();     return true;
            case ID_TB_HELP:     if (m_onHelp)     m_onHelp();     return true;
            case ID_TB_AI:       if (m_onAI)       m_onAI();       return true;
            case ID_TB_GHOST:    if (m_onGhost)    m_onGhost();    return true;
            case ID_TB_HW:       if (m_onHardware) m_onHardware(); return true;
            case ID_TB_DASH:     if (m_onDash)     m_onDash();     return true;
            case ID_TB_STATS:    if (m_onStats)    m_onStats();    return true;
            case ID_TB_MOON:     if (m_onMoon)     m_onMoon();     return true;
            case ID_TB_REPORT:   if (m_onReport)   m_onReport();   return true;
            case ID_TB_TOOLS:    if (m_onTools)    m_onTools();    return true;
            case ID_TB_PREFS:    if (m_onPrefs)    m_onPrefs();    return true;
            case ID_TB_DB:       if (m_onDb)       m_onDb();       return true;
            case ID_TB_STACK:    if (m_onStack)    m_onStack();    return true;
            case ID_TB_FOLLOW:   if (m_onFollow)   m_onFollow();   return true;
            case ID_TB_DEROT:    if (m_onDerot)    m_onDerot();    return true;
            case ID_TB_RUNS:     if (m_onRuns)     m_onRuns();     return true;
            case ID_TB_EXIT:     if (m_onExit)     m_onExit();     return true;
            case ID_TB_RES_FULL:
            case ID_TB_RES_1920:
            case ID_TB_RES_1280:
            case ID_TB_RES_640:
            case ID_TB_RES_480: {
                const int i = ResPresetIndex(id);
                if (m_onRes && i >= 0 && i < kResPresetCount)
                    m_onRes(PresetW(i), PresetH(i));
                return true;
            }
            case ID_TB_BIT8:     if (m_onBits)     m_onBits(8);    return true;
            case ID_TB_BIT16:    if (m_onBits)     m_onBits(16);   return true;
            case ID_TB_FRAME:    if (m_onFrame)    m_onFrame();    return true;
        }
        return false;
    }

    // Phase 181.1: F1 over a tooltip opens the Help at that section.
    void SetTipHelpCallback(std::function<void(const std::string&)> cb) { m_onTipHelp = std::move(cb); }

private:
    int m_fullW = 3840, m_fullH = 2160;   // until a camera reports its own (phase 149.0)

    // Idle, on its way (searching, or two devices of three), and on.
    // Night vision flattens hue, so the three differ in shape as well as
    // colour: nothing, an outline, a filled face with a bar under it.
    enum class State { Idle, Ready, Active };

    static int Index(int id) { return id - ID_TB_FIRST; }
    State StateOf(int id) const { return m_state[Index(id)]; }

    void Toggle(int id, const wchar_t* label, bool on) {
        Show(id, label, on ? State::Active : State::Idle);
    }

    // Repaints only on a change: this runs every render tick and a
    // redraw per tick would flash.
    // The label a button wears at rest, which is the name a scenario
    // presses it by.
    static const wchar_t* RestLabel(int id) {
        for (const ToolbarItem& d : kRailItems)   if (d.id == id) return d.label;
        for (const ToolbarItem& d : kViewItems)   if (d.id == id) return d.label;
        for (const ToolbarItem& d : kCameraItems) if (d.id == id) return d.label;
        for (const ToolbarItem& d : kMountItems)  if (d.id == id) return d.label;
        return L"?";
    }
    void Show(int id, const wchar_t* label, State s) {
        const int i = Index(id);
        if (m_state[i] == s && m_text[i] == label) return;
        if (raduk::core::ProbeOn())
            raduk::core::ProbeW("[BUTTON]", std::wstring(RestLabel(id)) + L" -> " + label +
                (s == State::Active ? L" (lit)" : s == State::Ready ? L" (ready)" : L""));
        // Stored even with no button: it may be on a tab not showing.
        m_state[i] = s;
        m_text[i]  = label;
        if (m_btn[i]) InvalidateRect(m_btn[i], nullptr, FALSE);
    }

    // Phase 181.1: the rail's and the view row's tips, from the Help's
    // "Every control, in one line" (tools/help_tips.py --check in CI).
    void AddTips() {
        const bool on = GetPrivateProfileIntA("Rig", "Tooltips", 1,
                            raduk::core::RigConfig::PublicIniPath().c_str()) != 0;
        static const Tooltips::ById kRail[] = {
            {ID_TB_MAP, "tb.map"}, {ID_TB_GOTO, "tb.goto"}, {ID_TB_MOON, "tb.moon"},
            {ID_TB_RUNS, "tb.runs"}, {ID_TB_STACK, "tb.stack"}, {ID_TB_STATS, "tb.stats"},
            {ID_TB_DASH, "tb.dash"}, {ID_TB_AI, "tb.ai"}, {ID_TB_HW, "tb.hw"},
            {ID_TB_TOOLS, "tb.tools"}, {ID_TB_DB, "tb.db"}, {ID_TB_PREFS, "tb.prefs"}, {ID_TB_REPORT, "tb.report"}, {ID_TB_HELP, "tb.help"},
            {ID_TB_EXIT, "tb.exit"},
        };
        static const Tooltips::ById kView[] = {
            {ID_TB_COLOR, "tb.color"}, {ID_TB_RETICLE, "tb.reticle"},
            {ID_TB_CLIP, "tb.clip"}, {ID_TB_GHOST, "tb.ghost"},
        };
        m_tipsRail.Create(m_hwnd, on);
        m_tipsRail.AddAll(kRail);
        m_tipsView.Create(m_viewHwnd, on);
        m_tipsView.AddAll(kView);
    }

    void BuildButtons() {
        auto make = [&](const ToolbarItem& d, HWND host) {
            HWND btn = CreateWindowExW(
                0, L"BUTTON", d.label,
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                0, 0, 10, 10,
                host, (HMENU)(intptr_t)d.id,
                GetModuleHandle(nullptr), nullptr);
            if (btn) SetWindowTheme(btn, L"", L"");
            m_btn[Index(d.id)] = btn;
        };
        for (const ToolbarItem& d : kRailItems) make(d, m_hwnd);
        for (const ToolbarItem& d : kViewItems) make(d, m_viewHwnd);
        auto text = [&](const ToolbarItem& d) { m_text[Index(d.id)] = d.label; };
        for (const ToolbarItem& d : kRailItems)   text(d);
        for (const ToolbarItem& d : kViewItems)   text(d);
        for (const ToolbarItem& d : kCameraItems) text(d);
        for (const ToolbarItem& d : kMountItems)  text(d);
    }

    // Moved rather than recreated, so a resize keeps every button's
    // state and there is nothing to repaint from scratch.
    void PlaceButtons(int railH) {
        const int n = ItemCount(kRailItems);
        for (int i = 0; i < n; i++) {
            HWND btn = m_btn[Index(kRailItems[i].id)];
            if (btn) SetWindowPos(btn, nullptr, 2, RailY(i, n, railH),
                                  TOOLBAR_RAIL_W - 4, kRailBtnH,
                                  SWP_NOZORDER | SWP_NOACTIVATE);
        }
        int x = 0;
        for (const ToolbarItem& d : kViewItems) {
            const int w = ItemTextWidth(d.longest);
            HWND btn = m_btn[Index(d.id)];
            if (btn) SetWindowPos(btn, nullptr, x, 0, w, kViewBtnH,
                                  SWP_NOZORDER | SWP_NOACTIVATE);
            x += w + kViewPad;
        }
    }

    static wchar_t GlyphOf(int id) {
        for (const ToolbarItem& d : kRailItems)
            if (d.id == id) return d.glyph;
        return 0;
    }

    // Composited on the far side of the night transform, as Theme's
    // shadow helpers do: NV is a table for tokens and blending first
    // would land on the derived luminance, not the designed one.
    void DrawButton(const DRAWITEMSTRUCT* dis) {
        const int i = Index((int)dis->CtlID);
        if (i < 0 || i >= kToolbarButtons) return;

        HDC  hdc     = dis->hDC;
        RECT r       = dis->rcItem;
        const State s = m_state[i];
        const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
        const COLORREF panel  = Theme::NV(Theme::Rgb::PANEL);
        const COLORREF accent = Theme::NV(Theme::Rgb::ACCENT);

        COLORREF face = panel;
        if (s == State::Active) face = Theme::Mix(panel, accent, 0.18f);
        if (pressed)            face = Theme::Mix(face, accent, 0.25f);
        HBRUSH hbg = CreateSolidBrush(face);
        FillRect(hdc, &r, hbg);
        DeleteObject(hbg);
        Theme::RaiseInRect(hdc, r, Theme::Rgb::PANEL, Theme::Elev::RAISED);

        HPEN pen = CreatePen(PS_SOLID, 1,
            // 132.3d: Ready is an invitation, so the signal colour. It was
            // amber, which now means caution.
            s == State::Ready ? Theme::NV(Theme::Rgb::ACCENT)
                              : Theme::NV(Theme::Rgb::BORDER));
        HPEN   oldPen   = (HPEN)SelectObject(hdc, pen);
        HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, r.left, r.top, r.right, r.bottom);
        SelectObject(hdc, oldPen);
        SelectObject(hdc, oldBrush);
        DeleteObject(pen);

        if (s == State::Active) {
            RECT bar = { r.left + 1, r.bottom - 3, r.right - 1, r.bottom - 1 };
            HBRUSH hbar = CreateSolidBrush(accent);
            FillRect(hdc, &bar, hbar);
            DeleteObject(hbar);
        }

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, s == State::Active ? accent
                                             : Theme::NV(Theme::Rgb::TEXT));
        HFONT old = (HFONT)SelectObject(hdc,
            s == State::Active ? m_fontActive : m_font);
        const wchar_t glyph = GlyphOf((int)dis->CtlID);
        if (glyph && m_fontIcon) {
            // Icon over its word: a rail of bare pictures is a thing to
            // learn, and this one is read at 2am.
            RECT ir = r, tr = r;
            ir.bottom = r.top + (r.bottom - r.top) * 62 / 100;
            ir.top += Theme::Space::XS;
            tr.top = ir.bottom;
            tr.bottom -= Theme::Space::XS;
            DrawTextW(hdc, m_text[i].c_str(), -1, &tr,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, m_fontIcon);
            DrawTextW(hdc, &glyph, 1, &ir, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            DrawTextW(hdc, m_text[i].c_str(), -1, &r,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        SelectObject(hdc, old);
    }

    static LRESULT CALLBACK ToolbarWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        ToolbarStrip* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto cs = reinterpret_cast<CREATESTRUCT*>(lParam);
            self = static_cast<ToolbarStrip*>(cs->lpCreateParams);
            SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<ToolbarStrip*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
        }

        switch (msg) {
            case WM_DRAWITEM:
                if (self) self->DrawButton(reinterpret_cast<DRAWITEMSTRUCT*>(lParam));
                return TRUE;
            case WM_ERASEBKGND: {
                HDC hdc = (HDC)wParam;
                RECT cr; GetClientRect(hwnd, &cr);
                HBRUSH hBg = Theme::Brush(Theme::Rgb::PANEL);
                FillRect(hdc, &cr, hBg);
                HPEN hBorder = Theme::Pen(Theme::Rgb::BORDER, 1);
                HPEN old = (HPEN)SelectObject(hdc, hBorder);
                MoveToEx(hdc, 0, cr.bottom - 1, nullptr);
                LineTo(hdc, cr.right, cr.bottom - 1);
                SelectObject(hdc, old);
                return 1;
            }
            case WM_COMMAND:
                if (self) self->HandleCommand(wParam);
                return 0;
            case WM_NOTIFY:   // phase 181.1: tooltip colours, and which tip shows
                if (self) {
                    LRESULT r;
                    if (self->m_tipsRail.HandleNotify(lParam, r)) return r;
                    if (self->m_tipsView.HandleNotify(lParam, r)) return r;
                }
                break;
            case WM_HELP:     // phase 181.1: F1 opens the Help where the tip points
                if (self && self->m_onTipHelp) {
                    std::string sec = self->m_tipsRail.ShowingSection("");
                    if (sec.empty()) sec = self->m_tipsView.ShowingSection("Toolbar (top strip)");
                    self->m_onTipHelp(sec);
                }
                return TRUE;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    HWND  m_hwnd       = nullptr;
    HWND  m_viewHwnd   = nullptr;
    Tooltips m_tipsRail, m_tipsView;                        // phase 181.1
    std::function<void(const std::string&)> m_onTipHelp;    // phase 181.1 (m_onHelp is the HELP button)
    HFONT m_fontIcon   = nullptr;
    HWND  m_mainHwnd   = nullptr;
    HFONT m_font       = nullptr;
    HFONT m_fontActive = nullptr;
    int   m_panelWidth = 560;

    // Indexed by id - ID_TB_FIRST.
    HWND         m_btn[kToolbarButtons]   = {};
    State        m_state[kToolbarButtons] = {};
    std::wstring m_text[kToolbarButtons];
    std::wstring m_reticleLabel = L"RETICLE";

    std::function<void()> m_onCentroid;
    std::function<void()> m_onLock;
    std::function<void()> m_onROI;
    std::function<void()> m_onColor;
    std::function<void()> m_onMap;
    std::function<void()> m_onGoTo;
    std::function<void()> m_onReticle;
    std::function<void()> m_onClip;
    std::function<void()> m_onHelp;
    std::function<void()> m_onAI;
    std::function<void()> m_onGhost;
    std::function<void()> m_onHardware;
    std::function<void()> m_onDash;
    std::function<void()> m_onStats;
    std::function<void()> m_onMoon;   // phase 162b
    std::function<void()> m_onReport; // phase 171
    std::function<void()> m_onTools;  // 2026-11-28
    std::function<void()> m_onPrefs;  // 2026-12-15: Settings
    std::function<void()> m_onDb;     // phase 206.0: Databases
    std::function<void()> m_onStack;
    std::function<void()> m_onFollow;
    std::function<void()> m_onDerot;
    std::function<void()> m_onRuns;
    std::function<void()> m_onExit;
    std::function<void(int,int)> m_onRes;
    std::function<void(int)>     m_onBits;
    bool                         m_bitsCaution = false;
    std::function<void()>        m_onFrame;
};

} // namespace raduk::gui
