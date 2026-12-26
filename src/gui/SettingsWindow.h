#pragma once
// SETTINGS (2026-12-15): choices that hold for the whole app.
//
// The owner: "Instead of showing temp in both Celsius and Fahrenheit; add a
// settings button. The settings button will allow the changing for the
// entire app between the two different types of temperature readings. This
// is also where we will hold the settings for changes to the font, font
// size, font color. None of the font changes go there now, just the option
// to change what measurement to use. Default is Fahrenheit."
//
// So one choice for now: Fahrenheit or Celsius. Every temperature on screen
// (status bar, focus box, focus panel, the Shift+T window and its graphs,
// the small graph, weather, the Dash) follows it through core/TempText.h.
// Logs, telemetry.db, focus history, sidecars and reports stay in Celsius,
// so changing it never changes what was recorded.
//
// The window only shows the choice and reports a click; main.cpp applies it,
// saves it to rig.ini [Rig] TempUnit and repaints. The rail button is PREFS
// (SETTINGS does not fit the 64 px rail).
//
// Phase 210.0, the owner, 2026-12-20: "Need a safety feature when the
// recording memory cache hits 95% it stops recording and flushes" and "It
// should be adjustable under preferences". RECORDING SAFETY STOP: minus and
// plus step the threshold 5% at a time, 50 to 100 (core/CacheGuard.h);
// main.cpp applies it at once, to a run in progress too, and saves it to
// rig.ini [Rig] CacheStopPct.
//
// Phase 217.0, the owner, 2026-12-20: "When we slew to a planet it should
// always default to full view. At least until we have far more precision
// with the mount. Make this a preference. Default is Full. Preference
// allows you to switch it to 'profile ROI'". FRAME AFTER A SLEW TO A
// PLANET: Full or Profile ROI (core/SlewFrame.h); main.cpp saves it to
// rig.ini [Rig] SlewFrame and it applies from the next slew.

#include <windows.h>
#include "../core/TempText.h"
#include "../core/CacheGuard.h"   // phase 210.0
#include "../core/SlewFrame.h"    // phase 217.0
#include "Theme.h"
#include "FlatControls.h"
#include "Tooltips.h"

#include <functional>

namespace raduk::gui {

class SettingsWindow {
public:
    // Called with the unit he picked, on the main thread.
    void SetUnitCallback(std::function<void(raduk::core::TempUnit)> cb) { m_onUnit = std::move(cb); }
    // Phase 210.0: called with the new safety-stop percent, on the main thread.
    void SetCacheStopCallback(std::function<void(int)> cb) { m_onCacheStop = std::move(cb); }
    // The value shown (main.cpp passes rig.ini's at start and after a change).
    void SetCacheStopPct(int pct) { m_cacheStopPct = raduk::core::ClampCacheStopPct(pct); Refresh(); }
    // Phase 217.0: called with the frame he picked for after a slew, on the main thread.
    void SetSlewFrameCallback(std::function<void(raduk::core::SlewFrameMode)> cb) { m_onSlewFrame = std::move(cb); }
    // The choice shown (main.cpp passes rig.ini's at start).
    void SetSlewFrameMode(raduk::core::SlewFrameMode m) { m_slewFrame = m; Refresh(); }

    void Show(HWND owner) {
        if (!m_hwnd) Create(owner);
        if (!m_hwnd) return;
        Refresh();
        ShowWindow(m_hwnd, SW_SHOW);
        SetForegroundWindow(m_hwnd);
    }

    // The buttons say which unit is in use (a check mark on that one).
    void Refresh() {
        if (!m_hwnd) return;
        const bool c = raduk::core::CurrentTempUnit() == raduk::core::TempUnit::C;
        SetWindowTextW(m_f, c ? L"Fahrenheit (°F)" : L"✓  Fahrenheit (°F)");
        SetWindowTextW(m_c, c ? L"✓  Celsius (°C)" : L"Celsius (°C)");
        InvalidateRect(m_f, nullptr, TRUE);
        InvalidateRect(m_c, nullptr, TRUE);
        // Phase 210.0
        SetWindowTextW(m_cacheVal, raduk::core::CacheStopLabel(m_cacheStopPct).c_str());
        EnableWindow(m_cacheDown, m_cacheStopPct > raduk::core::kCacheStopMinPct);
        EnableWindow(m_cacheUp,   m_cacheStopPct < raduk::core::kCacheStopMaxPct);
        InvalidateRect(m_cacheVal, nullptr, TRUE);
        // Phase 217.0
        const bool roi = m_slewFrame == raduk::core::SlewFrameMode::ProfileRoi;
        SetWindowTextW(m_slewFull, roi ? L"Full" : L"\u2713  Full");
        SetWindowTextW(m_slewRoi,  roi ? L"\u2713  Profile ROI" : L"Profile ROI");
        InvalidateRect(m_slewFull, nullptr, TRUE);
        InvalidateRect(m_slewRoi, nullptr, TRUE);
    }

private:
    enum { ID_TEMP_HEAD = 100, ID_TEMP_F, ID_TEMP_C, ID_NOTE,
           ID_CACHE_HEAD, ID_CACHE_DOWN, ID_CACHE_VAL, ID_CACHE_UP, ID_CACHE_NOTE,    // phase 210.0
           ID_SLEW_HEAD, ID_SLEW_FULL, ID_SLEW_ROI, ID_SLEW_NOTE };                  // phase 217.0

    void Create(HWND owner) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = Theme::Brush(Theme::Rgb::DEEP);
        wc.lpszClassName = L"RadukSettingsWindow";
        RegisterClassExW(&wc);   // fails harmlessly when already registered
        m_hwnd = CreateWindowExW(0, wc.lpszClassName, L"Settings",
                                 WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 440, 520, owner, nullptr,
                                 wc.hInstance, this);
        if (!m_hwnd) return;
        HFONT ui = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        auto label = [&](const wchar_t* txt, int id) {
            HWND h = CreateWindowExW(0, L"STATIC", txt, WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10,
                                     m_hwnd, (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
            flat::Prepare(h);
            SendMessageW(h, WM_SETFONT, (WPARAM)ui, TRUE);
            return h;
        };
        m_head = label(L"TEMPERATURE", ID_TEMP_HEAD);
        m_f = flat::Button(m_hwnd, L"Fahrenheit (°F)", 0, 0, 10, 10, ID_TEMP_F);
        m_c = flat::Button(m_hwnd, L"Celsius (°C)", 0, 0, 10, 10, ID_TEMP_C);
        m_note = label(L"Every temperature on screen and in Browser mode uses this. "
                       L"Logs and recorded data stay in Celsius.", ID_NOTE);
        // Phase 210.0: RECORDING SAFETY STOP.
        m_cacheHead = label(L"RECORDING SAFETY STOP", ID_CACHE_HEAD);
        m_cacheDown = flat::Button(m_hwnd, L"\u2212  5%", 0, 0, 10, 10, ID_CACHE_DOWN);
        m_cacheVal  = label(L"", ID_CACHE_VAL);
        SetWindowLongPtrW(m_cacheVal, GWL_STYLE, GetWindowLongPtrW(m_cacheVal, GWL_STYLE) | SS_CENTER);
        m_cacheUp   = flat::Button(m_hwnd, L"+  5%", 0, 0, 10, 10, ID_CACHE_UP);
        m_cacheNote = label(L"When the recording's memory cache is this full, recording stops "
                            L"and every frame in memory is written to disk, so the disk falling "
                            L"behind never drops frames. 95% unless you change it.", ID_CACHE_NOTE);
        // Phase 217.0: FRAME AFTER A SLEW TO A PLANET.
        m_slewHead = label(L"FRAME AFTER A SLEW TO A PLANET", ID_SLEW_HEAD);
        m_slewFull = flat::Button(m_hwnd, L"Full", 0, 0, 10, 10, ID_SLEW_FULL);
        m_slewRoi  = flat::Button(m_hwnd, L"Profile ROI", 0, 0, 10, 10, ID_SLEW_ROI);
        m_slewNote = label(L"Full (the default): a GoTo to a planet opens the whole sensor, so a "
                           L"miss is still in view; the profile's frame comes back on the planet "
                           L"once it is locked. Profile ROI: the profile's frame straight away.",
                           ID_SLEW_NOTE);
        for (HWND h : {m_f, m_c, m_cacheDown, m_cacheUp, m_slewFull, m_slewRoi})
            SendMessageW(h, WM_SETFONT, (WPARAM)ui, TRUE);
        m_tips.Create(m_hwnd);
        m_tips.Add(m_f, "settings.fahrenheit");
        m_tips.Add(m_c, "settings.celsius");
        m_tips.Add(m_cacheDown, "settings.cachestop_down");
        m_tips.Add(m_cacheUp, "settings.cachestop_up");
        m_tips.Add(m_slewFull, "settings.slew_full");
        m_tips.Add(m_slewRoi, "settings.slew_profile_roi");
        Layout();
        Refresh();
    }

    void Layout() {
        RECT r; GetClientRect(m_hwnd, &r);
        const int W = r.right, m = 14, rowH = 30, gap = 10;
        const int bw = (W - 2 * m - gap) / 2;
        int y = m;
        MoveWindow(m_head, m, y, W - 2 * m, 18, TRUE); y += 24;
        MoveWindow(m_f, m, y, bw, rowH, TRUE);
        MoveWindow(m_c, m + bw + gap, y, bw, rowH, TRUE); y += rowH + 12;
        MoveWindow(m_note, m, y, W - 2 * m, 40, TRUE); y += 40 + 14;
        // Phase 210.0
        const int sb = 80;
        MoveWindow(m_cacheHead, m, y, W - 2 * m, 18, TRUE); y += 24;
        MoveWindow(m_cacheDown, m, y, sb, rowH, TRUE);
        MoveWindow(m_cacheVal, m + sb + gap, y + 7, W - 2 * m - 2 * sb - 2 * gap, 18, TRUE);
        MoveWindow(m_cacheUp, W - m - sb, y, sb, rowH, TRUE); y += rowH + 12;
        MoveWindow(m_cacheNote, m, y, W - 2 * m, 56, TRUE); y += 56 + 14;
        // Phase 217.0
        MoveWindow(m_slewHead, m, y, W - 2 * m, 18, TRUE); y += 24;
        MoveWindow(m_slewFull, m, y, bw, rowH, TRUE);
        MoveWindow(m_slewRoi, m + bw + gap, y, bw, rowH, TRUE); y += rowH + 12;
        MoveWindow(m_slewNote, m, y, W - 2 * m, 56, TRUE);
    }

    void PickSlewFrame(raduk::core::SlewFrameMode mode) {   // phase 217.0
        if (mode == m_slewFrame) return;
        m_slewFrame = mode;
        if (m_onSlewFrame) m_onSlewFrame(mode);
        Refresh();
    }

    void StepCache(int dir) {
        const int next = raduk::core::StepCacheStopPct(m_cacheStopPct, dir);
        if (next == m_cacheStopPct) return;
        m_cacheStopPct = next;
        if (m_onCacheStop) m_onCacheStop(next);
        Refresh();
    }

    void Pick(raduk::core::TempUnit u) {
        if (m_onUnit) m_onUnit(u);
        Refresh();
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        SettingsWindow* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
        {
            LRESULT r = 0;
            if (flat::HandleMessage(hwnd, msg, wp, lp, r)) return r;
        }
        switch (msg) {
        case WM_COMMAND:
            switch (LOWORD(wp)) {
            case ID_TEMP_F: self->Pick(raduk::core::TempUnit::F); return 0;
            case ID_TEMP_C: self->Pick(raduk::core::TempUnit::C); return 0;
            case ID_CACHE_DOWN: self->StepCache(-1); return 0;   // phase 210.0
            case ID_CACHE_UP:   self->StepCache(+1); return 0;
            case ID_SLEW_FULL: self->PickSlewFrame(raduk::core::SlewFrameMode::Full); return 0;        // phase 217.0
            case ID_SLEW_ROI:  self->PickSlewFrame(raduk::core::SlewFrameMode::ProfileRoi); return 0;
            }
            break;
        case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    Tooltips m_tips;
    HWND m_hwnd = nullptr, m_head = nullptr, m_f = nullptr, m_c = nullptr, m_note = nullptr;
    std::function<void(raduk::core::TempUnit)> m_onUnit;
    // Phase 210.0
    HWND m_cacheHead = nullptr, m_cacheDown = nullptr, m_cacheVal = nullptr,
         m_cacheUp = nullptr, m_cacheNote = nullptr;
    int  m_cacheStopPct = raduk::core::kCacheStopDefaultPct;
    std::function<void(int)> m_onCacheStop;
    // Phase 217.0
    HWND m_slewHead = nullptr, m_slewFull = nullptr, m_slewRoi = nullptr, m_slewNote = nullptr;
    raduk::core::SlewFrameMode m_slewFrame = raduk::core::SlewFrameMode::Full;
    std::function<void(raduk::core::SlewFrameMode)> m_onSlewFrame;
};

} // namespace raduk::gui
