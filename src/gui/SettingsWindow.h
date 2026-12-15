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

#include <windows.h>
#include "../core/TempText.h"
#include "Theme.h"
#include "FlatControls.h"
#include "Tooltips.h"

#include <functional>

namespace raduk::gui {

class SettingsWindow {
public:
    // Called with the unit he picked, on the main thread.
    void SetUnitCallback(std::function<void(raduk::core::TempUnit)> cb) { m_onUnit = std::move(cb); }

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
    }

private:
    enum { ID_TEMP_HEAD = 100, ID_TEMP_F, ID_TEMP_C, ID_NOTE };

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
                                 CW_USEDEFAULT, CW_USEDEFAULT, 440, 220, owner, nullptr,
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
        m_note = label(L"Every temperature on screen and in the Dash uses this. "
                       L"Logs and recorded data stay in Celsius.", ID_NOTE);
        for (HWND h : {m_f, m_c}) SendMessageW(h, WM_SETFONT, (WPARAM)ui, TRUE);
        m_tips.Create(m_hwnd);
        m_tips.Add(m_f, "settings.fahrenheit");
        m_tips.Add(m_c, "settings.celsius");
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
        MoveWindow(m_note, m, y, W - 2 * m, 40, TRUE);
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
            }
            break;
        case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    Tooltips m_tips;
    HWND m_hwnd = nullptr, m_head = nullptr, m_f = nullptr, m_c = nullptr, m_note = nullptr;
    std::function<void(raduk::core::TempUnit)> m_onUnit;
};

} // namespace raduk::gui
