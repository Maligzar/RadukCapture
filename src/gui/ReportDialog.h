#pragma once
// ============================================================
// ReportDialog.h — Phase 171: "Report a problem to Claude"
//
// The owner, 2026-11-22: "I want a troubleshooting button built into
// RadukCapture so that when I click it I can describe the issue, close
// the window, and then it builds the file and sends it to Claude."
//
// REPORT on the rail (or Ctrl+Shift+R, or the command palette) opens
// this: a box for what happened, a tick for including screenshots of the
// app's windows, and SEND / CANCEL. SEND closes the window at once and
// hands the words to the app, which gathers the evidence and sends it on
// in the background (main.cpp; core/ProblemReport.h decides what goes in,
// tools/sky_handoff.py sends it to Claude Code on this PC).
//
// Standard Win32 controls on a dark popup, so typing, selection and the
// clipboard all behave as everywhere else in Windows.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <cstdio>
#include <windows.h>
#include <dwmapi.h>
#include <functional>
#include <string>

#include "Theme.h"
#include "FlatControls.h"   // phase 178.3
#include <commctrl.h>
#include <utility>
#include <vector>
#include "../core/FeatureStatusData.h"   // phase 180.1

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "comctl32.lib")

namespace raduk::gui {

class ReportDialog {
public:
    using SendFn = std::function<void(const std::wstring& text, bool screenshots)>;
    void SetSendCallback(SendFn f) { m_onSend = std::move(f); }

    bool Create(HWND parent) { return CreateStyled(parent, false); }

    // 2026-11-22: on the owner's PC the owned tool window was created but
    // never became visible ("could not be shown (error 0)", twice). The
    // fallback is the plainest window Windows has: no owner, a normal title
    // bar, in the taskbar, centred on the main screen's work area.
    bool CreateStyled(HWND parent, bool plain) {
        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = WndProc;
        wc.hInstance     = GetModuleHandle(nullptr);
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = L"RadukReport";
        RegisterClassExW(&wc);
        m_parent = parent;
        // 2026-11-22 at the scope: REPORT pressed and "nothing happened".
        // The mount controller, GoTo and Help are all topmost; this window
        // was not, so it could open behind them. It is topmost now.
        m_plain = plain;
        m_hwnd = plain
            ? CreateWindowExW(WS_EX_APPWINDOW | WS_EX_TOPMOST, L"RadukReport", L"Report",
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                              0, 0, 640, 640, nullptr, nullptr, GetModuleHandle(nullptr), this)
            : CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"RadukReport", L"Report",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU,
                              0, 0, 640, 640, parent, nullptr, GetModuleHandle(nullptr), this);
        if (!m_hwnd) m_lastError = GetLastError();
        if (!m_hwnd) return false;
        BOOL dark = TRUE;
        DwmSetWindowAttribute(m_hwnd, 20, &dark, sizeof(dark));
        HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int id) {
            HWND h = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
                                     m_hwnd, (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
            SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE);
            return h;
        };
        // 2026-11-24: the cause of "could not be shown". The text box had
        // control id 2, which is IDCANCEL (and the label id 1, IDOK). Show()
        // gives the box the focus; the box tells its parent with
        // WM_COMMAND(id 2, EN_SETFOCUS), and WM_COMMAND read that as
        // CANCEL and hid the window in the same instant. Typing would have
        // done the same (EN_CHANGE). Own ids, clear of IDOK and IDCANCEL.
        m_label = mk(L"STATIC", L"What happened? Say what you did, what you saw, and what you expected. "
                                L"The log, the settings and the app's state are added for you; your site "
                                L"and passwords are left out.", SS_LEFT, kIdLabel);
        m_edit  = mk(L"EDIT", L"", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_TABSTOP, kIdEdit);
        m_shots = mk(L"BUTTON", L"Include screenshots of the app's windows", BS_AUTOCHECKBOX | WS_TABSTOP, kIdShots);
        SendMessageW(m_shots, BM_SETCHECK, BST_CHECKED, 0);
        // Phase 180.1: the features still waiting on the sky, to mark.
        m_listLabel = mk(L"STATIC", L"Tried any of these tonight? Click a row to mark it: works in part, "
                                    L"works in full, broken, or back to not tried. Unmarked rows are left out.",
                         SS_LEFT, kIdListLabel);
        m_list = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP |
                                 LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                                 0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)kIdList, GetModuleHandle(nullptr), nullptr);
        SendMessageW(m_list, WM_SETFONT, (WPARAM)f, TRUE);
        ListView_SetExtendedListViewStyle(m_list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        ListView_SetBkColor(m_list, Theme::NV(Theme::Rgb::DEEP));
        ListView_SetTextBkColor(m_list, Theme::NV(Theme::Rgb::DEEP));
        ListView_SetTextColor(m_list, Theme::NV(Theme::Rgb::TEXT));
        {
            const wchar_t* heads[4] = {L"Phase", L"Feature", L"Shown so far", L"Tonight"};
            const int widths[4] = {50, 330, 120, 110};
            for (int i = 0; i < 4; ++i) {
                LVCOLUMNW c{}; c.mask = LVCF_TEXT | LVCF_WIDTH; c.pszText = (LPWSTR)heads[i]; c.cx = widths[i];
                SendMessageW(m_list, LVM_INSERTCOLUMNW, (WPARAM)i, (LPARAM)&c);
            }
        }
        FillList();
        m_send   = flat::Button(m_hwnd, L"SEND", 0, 0, 10, 10, IDOK);
        m_cancel = flat::Button(m_hwnd, L"CANCEL", 0, 0, 10, 10, IDCANCEL);
        for (HWND h : {m_send, m_cancel}) SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE);
        flat::Prepare(m_edit);
        flat::Prepare(m_shots);
        m_send   = mk(L"BUTTON", L"SEND", BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK);
        m_cancel = mk(L"BUTTON", L"CANCEL", BS_PUSHBUTTON | WS_TABSTOP, IDCANCEL);
        Layout();
        return true;
    }

    HWND Handle() const { return m_hwnd; }
    bool IsVisible() const { return m_hwnd && IsWindowVisible(m_hwnd); }

    // Opens centred on the main window, the box empty and focused.
    // Returns false, with the reason in LastError(), when it cannot show.
    bool Show() {
        m_diag.clear();
        if (ShowOnce()) return true;
        // Not visible: say everything about the window, then the plain one.
        m_diag = Describe();
        if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
        if (!CreateStyled(m_parent, true)) return false;
        return ShowOnce();
    }
    bool UsedFallback() const { return m_plain; }
    // What the first attempt looked like when it failed (empty if it did not).
    const std::string& FailureDetail() const { return m_diag; }

    std::string Describe() const {
        char b[320];
        if (!m_hwnd) { snprintf(b, sizeof(b), "no window (create error %lu)", m_lastError); return b; }
        RECT r{}; GetWindowRect(m_hwnd, &r);
        const LONG_PTR st = GetWindowLongPtrW(m_hwnd, GWL_STYLE), ex = GetWindowLongPtrW(m_hwnd, GWL_EXSTYLE);
        HWND owner = GetWindow(m_hwnd, GW_OWNER);
        snprintf(b, sizeof(b), "hwnd %p IsWindow %d visible-style %d style 0x%llx ex 0x%llx rect %ld,%ld %ldx%ld "
                 "owner %p owner-visible %d iconic-owner %d plain %d",
                 (void*)m_hwnd, IsWindow(m_hwnd) ? 1 : 0, (st & WS_VISIBLE) ? 1 : 0,
                 (unsigned long long)st, (unsigned long long)ex, r.left, r.top, r.right - r.left, r.bottom - r.top,
                 (void*)owner, owner ? (IsWindowVisible(owner) ? 1 : 0) : -1, owner ? (IsIconic(owner) ? 1 : 0) : -1,
                 m_plain ? 1 : 0);
        return b;
    }

private:
    bool ShowOnce() {
        if (!m_hwnd && m_parent) CreateStyled(m_parent, m_plain);   // a failed Create gets a second try
        if (!m_hwnd) { if (!m_lastError) m_lastError = GetLastError(); return false; }
        RECT pr{}, r{};
        if (m_plain || !m_parent || !GetWindowRect(m_parent, &pr) || pr.right <= pr.left)
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &pr, 0);   // the main screen's work area
        GetWindowRect(m_hwnd, &r);
        const int w = r.right - r.left, h = r.bottom - r.top;
        SetWindowPos(m_hwnd, HWND_TOP, pr.left + ((pr.right - pr.left) - w) / 2,
                     pr.top + ((pr.bottom - pr.top) - h) / 2, 0, 0, SWP_NOSIZE);
        SetWindowTextW(m_edit, L"");
        for (auto& m : m_marks) m.second = raduk::core::features::Result::NotTried;
        RefreshMarks();
        SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        ShowWindow(m_hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(m_hwnd);
        SetFocus(m_edit);
        return IsWindowVisible(m_hwnd) != FALSE;
    }

public:
    unsigned long LastError() const { return m_lastError; }
    RECT Placement() const { RECT r{}; if (m_hwnd) GetWindowRect(m_hwnd, &r); return r; }
    void Hide() { if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE); }

    // Phase 127's scenarios: type the words, then SEND.
    bool ScenarioSend(const std::wstring& text) {
        if (!m_hwnd) return false;
        SetWindowTextW(m_edit, text.c_str());
        Send();
        return true;
    }

private:
    void Layout() {
        RECT cr; GetClientRect(m_hwnd, &cr);
        const int W = cr.right, H = cr.bottom, pad = 10, bh = 28;
        const int editH = 140, listTop = pad + 40 + editH + 6 + 22 + 6;
        MoveWindow(m_label, pad, pad, W - 2 * pad, 34, TRUE);
        MoveWindow(m_edit, pad, pad + 40, W - 2 * pad, editH, TRUE);
        MoveWindow(m_shots, pad, pad + 40 + editH + 6, W - 2 * pad, 22, TRUE);
        MoveWindow(m_listLabel, pad, listTop, W - 2 * pad, 34, TRUE);
        MoveWindow(m_list, pad, listTop + 38, W - 2 * pad, H - (listTop + 38) - pad - bh - pad, TRUE);
        MoveWindow(m_cancel, W - pad - 100, H - pad - bh, 100, bh, TRUE);
        MoveWindow(m_send, W - 2 * pad - 200, H - pad - bh, 100, bh, TRUE);
    }

    void Send() {
        const int n = GetWindowTextLengthW(m_edit);
        std::wstring text((size_t)n, L'\0');
        if (n > 0) GetWindowTextW(m_edit, text.data(), n + 1);
        const bool shots = SendMessageW(m_shots, BM_GETCHECK, 0, 0) == BST_CHECKED;
        m_lastMarks = m_marks;   // phase 180.1: read by the sender (Marks())
        Hide();   // closed at once, as asked; the work goes on behind
        if (m_onSend) m_onSend(text, shots);
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        ReportDialog* self = nullptr;
        if (msg == WM_NCCREATE) {
            self = static_cast<ReportDialog*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->m_hwnd = hwnd;
        } else {
            self = reinterpret_cast<ReportDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
        switch (msg) {
            case WM_ERASEBKGND: {
                RECT r; GetClientRect(hwnd, &r);
                FillRect((HDC)wp, &r, Theme::Brush(Theme::Rgb::DEEP));
                return 1;
            }
            case WM_DRAWITEM:
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX:
            case WM_CTLCOLORSTATIC:
            case WM_CTLCOLORBTN: {
                // Phase 178.3: the shared flat controls (the text box was a
                // white system edit, SEND and CANCEL stock buttons).
                LRESULT r = 0;
                if (flat::HandleMessage(hwnd, msg, wp, lp, r)) return r;
                break;
            }
            case WM_NOTIFY: {
                // Phase 180.1: a click on a checklist row moves its mark on.
                auto* nh = reinterpret_cast<NMHDR*>(lp);
                if (nh && nh->idFrom == (UINT_PTR)kIdList && (nh->code == NM_CLICK || nh->code == NM_DBLCLK)) {
                    const int i = reinterpret_cast<NMITEMACTIVATE*>(lp)->iItem;
                    if (i >= 0 && i < (int)self->m_marks.size()) {
                        auto& m = self->m_marks[(size_t)i].second;
                        m = raduk::core::features::Next(m);
                        self->RefreshMarks();
                    }
                    return 0;
                }
                break;
            }
            case WM_NOTIFY: {
                // Phase 180.1: a click on a checklist row moves its mark on.
                auto* nh = reinterpret_cast<NMHDR*>(lp);
                if (nh && nh->idFrom == (UINT_PTR)kIdList && (nh->code == NM_CLICK || nh->code == NM_DBLCLK)) {
                    const int i = reinterpret_cast<NMITEMACTIVATE*>(lp)->iItem;
                    if (i >= 0 && i < (int)self->m_marks.size()) {
                        auto& m = self->m_marks[(size_t)i].second;
                        m = raduk::core::features::Next(m);
                        self->RefreshMarks();
                    }
                    return 0;
                }
                break;
            }
            case WM_COMMAND:
                // Only a click on SEND or CANCEL. A notification from any
                // other control (a focus change, a text change) is not a
                // command to close (2026-11-24, above).
                if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) == IDOK)     { self->Send(); return 0; }
                if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) == IDCANCEL) { self->Hide(); return 0; }
                break;
            case WM_CLOSE:
                self->Hide();
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

public:
    // Control ids: never 1 (IDOK) or 2 (IDCANCEL), which belong to the buttons.
    static constexpr int kIdLabel = 101, kIdEdit = 102, kIdShots = 103, kIdListLabel = 104, kIdList = 105;
    // Phase 180.1: what the owner marked at the last SEND, every row with its answer.
    const std::vector<std::pair<const raduk::core::features::Row*, raduk::core::features::Result>>&
    Marks() const { return m_lastMarks; }
    // For scenarios: mark the row for a phase (cycles as a click does).
    bool ScenarioMark(const std::string& phase) {
        for (size_t i = 0; i < m_marks.size(); ++i)
            if (phase == m_marks[i].first->phase) {
                m_marks[i].second = raduk::core::features::Next(m_marks[i].second);
                RefreshMarks();
                return true;
            }
        return false;
    }
    HWND EditHandle() const { return m_edit; }   // for tests/report_dialog.cpp
private:
    HWND m_hwnd = nullptr, m_parent = nullptr;
    unsigned long m_lastError = 0;
    bool m_plain = false;
    std::string m_diag;
    HWND m_label = nullptr, m_edit = nullptr, m_shots = nullptr, m_send = nullptr, m_cancel = nullptr;
    HWND m_listLabel = nullptr, m_list = nullptr;
    std::vector<std::pair<const raduk::core::features::Row*, raduk::core::features::Result>> m_marks, m_lastMarks;

    static std::wstring W(const char* s) {
        std::wstring w;
        const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
        if (n > 1) { w.resize((size_t)n - 1); MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), n); }
        return w;
    }
    // The app is not built with UNICODE, so the ListView_* text macros take
    // char*; these say W explicitly (the first CI build caught it).
    void SetCell(int row, int col, std::wstring& text) {
        LVITEMW it{};
        it.iSubItem = col;
        it.pszText = text.data();
        SendMessageW(m_list, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&it);
    }
    void FillList() {
        namespace fs = raduk::core::features;
        m_marks.clear();
        ListView_DeleteAllItems(m_list);
        int i = 0;
        for (const fs::Row* r : fs::Candidates(fs::kRows, fs::kRowCount)) {
            m_marks.push_back({r, fs::Result::NotTried});
            std::wstring ph = W(r->phase), ti = W(r->title);
            std::wstring st = W(r->status) + (r->isNew ? L"  NEW" : L"");
            LVITEMW it{}; it.mask = LVIF_TEXT; it.iItem = i; it.pszText = ph.data();
            SendMessageW(m_list, LVM_INSERTITEMW, 0, (LPARAM)&it);
            SetCell(i, 1, ti);
            SetCell(i, 2, st);
            ++i;
        }
        RefreshMarks();
    }
    void RefreshMarks() {
        if (!m_list) return;
        for (size_t i = 0; i < m_marks.size(); ++i) {
            std::wstring t = W(raduk::core::features::ResultText(m_marks[i].second));
            SetCell((int)i, 3, t);
        }
    }
    SendFn m_onSend;
};

} // namespace raduk::gui
