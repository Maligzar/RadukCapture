#pragma once
// ============================================================
// ReadinessDialog.h — Phase 68 steps 3-5
//
// Shown only when something is actually wrong. A list that appears
// every launch trains people to dismiss it unread, after which it
// costs attention and provides none.
//
// Rows refresh on a timer, so this is a working surface rather than
// a snapshot: stand at the mount, run Quick Align on the hand
// control, and watch the row turn green without restarting anything.
// That is the whole reason it is worth building as a dialog instead
// of a log line.
//
// Continue is always available. This is advice, not a gate - daytime
// bench work must not be trapped behind a checklist about the sky.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "WindowChrome.h"
#include "Theme.h"
#include "FlatControls.h"   // phase 178.3b
#include "core/RigConfig.h"
#include <windows.h>
#include <commctrl.h>
#include <functional>
#include <cstdio>
#include <string>
#include <vector>
#include <algorithm>
#include "core/Readiness.h"
#include "core/ReadyRecheck.h"   // phase 199.4
#include "core/BusyGlow.h"
#include <chrono>
#include "Tooltips.h"   // phase 181.2b

namespace raduk::gui {

// reevaluate is called on a timer to rebuild the report. Returns true
// if the user ticked every manual item before continuing, which the
// caller may use to reset the cord-wrap count.
// ── Dimming the other screens ─────────────────────────────────
//
// A borderless layered window over every monitor EXCEPT the one the
// dialog is on, so the readiness list is the only lit thing on a
// five-screen desk and cannot be missed or worked around by looking
// somewhere else. This is the safety part of a safety gate.
//
// WS_EX_NOACTIVATE matters: these must never take focus, or tabbing
// around the dialog would land on a black rectangle. WS_EX_TOOLWINDOW
// keeps them out of Alt-Tab. They are TOPMOST, so the dialog is raised
// above them after it is created.
//
// Deliberately NOT done by disabling input globally. The app keeps
// running and keeps drawing underneath -- a capture in progress is not
// interrupted by someone opening the checklist, and the mount can still
// be stopped. The gate is about attention, not about freezing the
// program; a modal that froze the UI cost most of an afternoon in
// Phase 84 and is not a mistake worth repeating.
namespace detail {

struct ScreenDim {
    std::vector<HWND> wins;

    void Create(HMONITOR skip) {
        static bool reg = false;
        static const wchar_t* kCls = L"RadukScreenDim";
        if (!reg) {
            WNDCLASSEXW wc = {};
            wc.cbSize        = sizeof(wc);
            wc.lpfnWndProc   = DefWindowProcW;
            wc.hInstance     = GetModuleHandleW(nullptr);
            wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
            wc.lpszClassName = kCls;
            RegisterClassExW(&wc);
            reg = true;
        }

        struct Ctx { ScreenDim* self; HMONITOR skip; const wchar_t* cls; };
        Ctx ctx{ this, skip, kCls };

        EnumDisplayMonitors(nullptr, nullptr,
            [](HMONITOR hm, HDC, LPRECT, LPARAM lp) -> BOOL {
                auto* c = reinterpret_cast<Ctx*>(lp);
                if (hm == c->skip) return TRUE;
                MONITORINFO mi = { sizeof(mi) };
                if (!GetMonitorInfo(hm, &mi)) return TRUE;
                HWND h = CreateWindowExW(
                    WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE |
                    WS_EX_TOOLWINDOW,
                    c->cls, L"", WS_POPUP,
                    mi.rcMonitor.left, mi.rcMonitor.top,
                    mi.rcMonitor.right  - mi.rcMonitor.left,
                    mi.rcMonitor.bottom - mi.rcMonitor.top,
                    nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
                if (!h) return TRUE;
                // Dark enough to read as "not this one", light enough
                // that you can still see a slew is happening behind it.
                SetLayeredWindowAttributes(h, 0, 170, LWA_ALPHA);
                ShowWindow(h, SW_SHOWNOACTIVATE);
                c->self->wins.push_back(h);
                return TRUE;
            }, reinterpret_cast<LPARAM>(&ctx));
    }

    void Destroy() {
        for (HWND h : wins) if (h) DestroyWindow(h);
        wins.clear();
    }
};

// Phase 199.4: the re-check line. One strip under the list that says
// what "Re-check now" found, and breathes green while it is asking, as
// autofocus's red edge glow does (the same BusyGlow period and floor).
struct RecheckLine {
    std::wstring text;
    double level = 0.0;          // 0..1, the green fill's strength
    COLORREF fg = 0;
    HFONT font = nullptr;

    static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
        auto* s = (RecheckLine*)GetWindowLongPtrW(h, GWLP_USERDATA);
        if (m == WM_SETFONT && s) { s->font = (HFONT)wp; return 0; }
        if (m == WM_GETFONT && s) return (LRESULT)s->font;
        if (m == WM_ERASEBKGND) return 1;
        if (m == WM_PAINT) {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT rc; GetClientRect(h, &rc);
            const COLORREF bg = Theme::NV(Theme::Rgb::DEEP);
            const COLORREF gr = Theme::NV(Theme::Rgb::GREEN);
            const double a = s ? (std::clamp)(s->level, 0.0, 1.0) * 0.55 : 0.0;
            auto mix = [a](int b, int g) { return (int)(b + (g - b) * a + 0.5); };
            HBRUSH br = CreateSolidBrush(RGB(mix(GetRValue(bg), GetRValue(gr)),
                                             mix(GetGValue(bg), GetGValue(gr)),
                                             mix(GetBValue(bg), GetBValue(gr))));
            FillRect(dc, &rc, br);
            DeleteObject(br);
            if (s && s->level > 0.0) {   // a solid green edge while it asks
                HBRUSH e = CreateSolidBrush(gr);
                RECT l = rc; l.right = l.left + 5; FillRect(dc, &l, e);
                DeleteObject(e);
            }
            if (s && !s->text.empty()) {
                HGDIOBJ old = s->font ? SelectObject(dc, s->font) : nullptr;
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, s->fg ? s->fg : Theme::NV(Theme::Rgb::TEXT));
                RECT t = rc; t.left += 12; t.right -= 6;
                DrawTextW(dc, s->text.c_str(), -1, &t,
                          DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                if (old) SelectObject(dc, old);
            }
            EndPaint(h, &ps);
            return 0;
        }
        return DefWindowProcW(h, m, wp, lp);
    }
};

} // namespace detail

// Phase 199.4: what the dialog needs from the app to re-check for real.
// All optional; an empty one leaves that part as it was.
struct ReadinessHooks {
    // Called every 250 ms while the dialog is open. The dialog holds the
    // UI thread in its own loop, and the mount's watchdog is fed from the
    // main loop: without this, eight seconds on this screen stopped the
    // mount and locked moves until STOP.
    std::function<void()> keepAlive;
    // The mount as it stands: connected, aligned, the hand control's answers.
    std::function<raduk::core::recheck::Probe()> probe;
    std::function<void(const std::string&)> log;
};

inline bool ShowReadinessDialog(
        HWND owner, HWND panel,
        std::function<raduk::core::ReadyReport()> reevaluate,
        std::function<void(const std::string&)> openHelp = nullptr,
        ReadinessHooks hooks = {}) {

    using namespace raduk::core;

    static bool registered = false;
    static const wchar_t* kClass = L"RadukReadiness";
    if (!registered) {
        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = DefWindowProcW;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.hCursor       = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(Theme::NV(Theme::Rgb::DEEP));
        wc.lpszClassName = kClass;
        RegisterClassExW(&wc);
        registered = true;
    }

    ReadyReport report = reevaluate();

    // Count the rows a human has to answer before sizing, because the
    // list height is whatever is left after them.
    int manualCount = 0;
    for (const auto& it : report.items)
        if (it.state == ReadyState::Manual) ++manualCount;

    // Sized from the screen it will appear on, not fixed at 620x470.
    // This is the one dialog that must be impossible to overlook, and
    // on a 1080p monitor the old size was a sixth of the width.
    HMONITOR hmon = owner ? MonitorFromWindow(owner, MONITOR_DEFAULTTOPRIMARY)
                          : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfo(hmon, &mi);
    const int monW = mi.rcWork.right  - mi.rcWork.left;
    const int monH = mi.rcWork.bottom - mi.rcWork.top;

    const int DW = (std::max)(620, (std::min)(1100, (int)(monW * 0.55)));
    const int DH = (std::max)(470, (std::min)(900,  (int)(monH * 0.70)));

    // Centred on that monitor rather than on the owner window: the
    // owner may be maximised across a different screen entirely.
    int dx = mi.rcWork.left + (monW - DW) / 2;
    int dy = mi.rcWork.top  + (monH - DH) / 2;

    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, kClass,
                               L"Before you start",
                               WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                               dx, dy, DW, DH,
                               owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!dlg) return false;

    enum { ID_LIST = 4001, ID_CONTINUE, ID_RECHECK, ID_HELP, ID_ADC, ID_LINE, ID_TICK0 };
    const UINT_PTR TIMER_ID = 1;
    const UINT_PTR PULSE_ID = 2;   // phase 199.4: keep-alive, re-check, glow

    auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style,
                  int x, int y, int w, int h, int id) -> HWND {
        return CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                               x, y, w, h, dlg, (HMENU)(INT_PTR)id,
                               GetModuleHandleW(nullptr), nullptr);
    };

    mk(L"STATIC",
       L"Some things are not ready. Rows update by themselves - fix one at "
       L"the mount and watch it turn green, no restart needed.",
       0, 14, 10, DW - 34, 34, -1);

    // Automatic rows in a read-only edit, so long explanations wrap and
    // Whatever is left between the title and the tick rows. Fixed at
    // 250 before, which left a growing band of nothing once the dialog
    // could be larger than 470 tall.
    // Phase 199.4: less 28 for the re-check line under it.
    const int LIST_H = (std::max)(160,
        (DH - 72) - 16 - (manualCount * 22) - 24 - 48 - 8 - 28);

    // the whole thing stays selectable for copying into a bug report.
    HWND list = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                                ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                14, 48, DW - 34, LIST_H, dlg,
                                (HMENU)(INT_PTR)ID_LIST,
                                GetModuleHandleW(nullptr), nullptr);

    // Phase 199.4: the re-check line, between the list and the ticks.
    static bool lineReg = false;
    if (!lineReg) {
        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = detail::RecheckLine::Proc;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.hCursor       = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
        wc.lpszClassName = L"RadukRecheckLine";
        RegisterClassExW(&wc);
        lineReg = true;
    }
    detail::RecheckLine lineState;
    lineState.text = L"Re-check now asks the hand control whether it is aligned.";
    lineState.fg = Theme::NV(Theme::Rgb::TEXT_DIM);
    HWND line = CreateWindowExW(0, L"RadukRecheckLine", L"", WS_CHILD | WS_VISIBLE,
                                14, 48 + LIST_H + 4, DW - 34, 24, dlg,
                                (HMENU)(INT_PTR)ID_LINE, GetModuleHandleW(nullptr), nullptr);
    if (line) SetWindowLongPtrW(line, GWLP_USERDATA, (LONG_PTR)&lineState);

    // Manual items get real checkboxes: they are the only rows a human
    // can actually answer.
    std::vector<HWND> ticks;
    int ty = 48 + LIST_H + 10 + 28;
    int manualIdx = 0;
    for (const auto& it : report.items) {
        if (it.state != ReadyState::Manual) continue;
        std::string label = it.name + " - " + it.detail;
        wchar_t w[256] = {};
        MultiByteToWideChar(CP_UTF8, 0, label.c_str(), -1, w, 255);
        ticks.push_back(mk(L"BUTTON", w, BS_AUTOCHECKBOX, 16, ty, DW - 44, 20,
                           ID_TICK0 + manualIdx));
        ty += 22;
        manualIdx++;
    }

    // ── A statement about the rig, not about tonight ────────────
    //
    // The ticks above are per-night confirmations: dust cap off, tube
    // cooled, cables dressed. This one is different in kind. It says
    // what is bolted to the imaging train, it is remembered between
    // sessions, and it never blocks Continue -- not owning a corrector
    // is not a readiness failure.
    //
    // It lives here anyway because this is the one screen that already
    // asks about the physical train, and because an ADC readout with no
    // ADC in the train is worse than no readout: the alignment window
    // would show a residual and invite you to adjust a part that is not
    // there.
    HWND adcTick = mk(L"BUTTON",
        L"ADC fitted to the imaging train  -  enables the ADC arrow, the "
        L"FOCUSER readout and the Shift+A alignment window",
        BS_AUTOCHECKBOX, 16, ty, DW - 44, 20, ID_ADC);
    if (adcTick)
        SendMessageW(adcTick, BM_SETCHECK,
                     raduk::core::RigConfig::Get().adcFitted ? BST_CHECKED
                                                             : BST_UNCHECKED,
                     0);
    ty += 24;

    // Opens the Help section for the first failing row. Naming a
    // heading is only half the job if the reader then has to find it.
    if (openHelp)
        mk(L"BUTTON", L"Explain this", BS_OWNERDRAW, 14, DH - 72, 110, 26,
           ID_HELP);
    HWND recheckBtn = mk(L"BUTTON", L"Re-check now", BS_OWNERDRAW, DW - 260, DH - 72, 110, 26,
       ID_RECHECK);
    mk(L"BUTTON", L"Continue", BS_OWNERDRAW, DW - 140, DH - 72, 110, 26,
       ID_CONTINUE);

    struct State {
        bool done = false;
        HWND list = nullptr;
        std::function<ReadyReport()>* reeval = nullptr;
        std::function<void()> onHelp;
    };
    State st; st.list = list; st.reeval = &reevaluate;
    if (openHelp) {
        st.onHelp = [&openHelp, &reevaluate]() {
            ReadyReport cur = reevaluate();
            for (const auto& it : cur.items)
                if (it.state == ReadyState::Fail && !it.helpAnchor.empty()) {
                    openHelp(it.helpAnchor);
                    return;
                }
            for (const auto& it : cur.items)
                if (it.state != ReadyState::Pass && !it.helpAnchor.empty()) {
                    openHelp(it.helpAnchor);
                    return;
                }
        };
    }
    SetWindowLongPtrW(dlg, GWLP_USERDATA, (LONG_PTR)&st);

    auto render = [](HWND listCtl, const ReadyReport& rep) {
        std::string body;
        // Failures first: the thing stopping you should not be third.
        for (int pass = 0; pass < 3; pass++) {
            for (const auto& it : rep.items) {
                bool want = (pass == 0 && it.state == ReadyState::Fail)
                         || (pass == 1 && (it.state == ReadyState::Warn ||
                                           it.state == ReadyState::Unknown))
                         || (pass == 2 && it.state == ReadyState::Pass);
                if (!want) continue;
                body += std::string("[") + ReadyStateName(it.state) + "]  "
                      + it.name + "  -  " + it.detail + "\r\n";
                if (!it.helpAnchor.empty() && it.state != ReadyState::Pass)
                    body += std::string("          Help: ") + it.helpAnchor + "\r\n";
            }
        }
        std::wstring w(body.begin(), body.end());
        SetWindowTextW(listCtl, w.c_str());
    };
    render(list, report);

    struct Sub {
        static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM wp, LPARAM lp,
                                     UINT_PTR, DWORD_PTR ref) {
            auto* s = (State*)GetWindowLongPtrW(h, GWLP_USERDATA);
            auto* rf = (std::function<void(UINT, WPARAM)>*)ref;
            if (!s) return DefSubclassProc(h, m, wp, lp);
            {   // phase 178.3b: buttons, fields and labels on the tokens
                LRESULT fr = 0;
                if (raduk::gui::flat::HandleMessage(h, m, wp, lp, fr)) return fr;
            }
            if (m == WM_TIMER) { if (rf) (*rf)(WM_TIMER, wp); return 0; }
            if (m == WM_COMMAND) {
                int id = LOWORD(wp);
                if (id == ID_RECHECK)  { if (rf) (*rf)(WM_COMMAND, ID_RECHECK); return 0; }
                if (id == ID_HELP)     { if (s->onHelp) s->onHelp(); return 0; }
                if (id == ID_ADC) {
                    // Written the moment it is toggled, not on
                    // Continue. Escape and the close box both end this
                    // dialog too, and a setting that only persists down
                    // one of three exits is one that sometimes silently
                    // does not.
                    auto& rg = raduk::core::RigConfig::Get();
                    rg.adcFitted = (SendMessageW((HWND)lp, BM_GETCHECK, 0, 0)
                                    == BST_CHECKED);
                    rg.Save();
                    return 0;
                }
                if (id == ID_CONTINUE) { s->done = true; return 0; }
            }
            if (m == WM_CLOSE) { s->done = true; return 0; }
            return DefSubclassProc(h, m, wp, lp);
        }
    };

    // Phase 199.4: "Re-check now" asks the hand control afresh and waits
    // for its answer, rather than repainting what the app already held.
    using clock = std::chrono::steady_clock;
    const auto t0 = clock::now();
    auto nowMs = [&]() {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
            clock::now() - t0).count();
    };
    recheck::Run run;
    BusyGlow glow;
    long long lastKeep = -1000;
    auto setLine = [&](const std::string& s, COLORREF fg) {
        lineState.text.assign(s.begin(), s.end());
        lineState.fg = fg;
        if (line) InvalidateRect(line, nullptr, FALSE);
    };
    auto finish = [&]() {
        const std::string w = recheck::Words(run);
        const bool good = run.state() == recheck::State::Aligned;
        setLine(w, Theme::NV(good ? Theme::Rgb::GREEN : Theme::Rgb::AMBER));
        if (recheckBtn) SetWindowTextW(recheckBtn, L"Re-check now");
        if (hooks.log) hooks.log("[READY] " + w + "\n");
        render(list, reevaluate());
    };
    std::function<void(UINT, WPARAM)> refresh = [&](UINT m, WPARAM w) {
        if (m == WM_COMMAND) {                 // the button
            if (run.Running()) return;         // one at a time
            if (hooks.log) hooks.log("[READY] Re-check now pressed: asking the hand control\n");
            if (!hooks.probe) {                // no mount to ask: as before
                render(list, reevaluate());
                setLine("Re-checked the list.", Theme::NV(Theme::Rgb::TEXT));
                return;
            }
            run.Start(nowMs(), hooks.probe());
            if (run.Running()) {
                setLine(recheck::Words(run), Theme::NV(Theme::Rgb::GREEN));
                if (recheckBtn) SetWindowTextW(recheckBtn, L"Checking...");
            } else {
                finish();
            }
            return;
        }
        if (w == PULSE_ID) {
            const long long t = nowMs();
            if (hooks.keepAlive && t - lastKeep >= 250) { hooks.keepAlive(); lastKeep = t; }
            if (run.Running() && hooks.probe) {
                run.Step(t, hooks.probe());
                if (!run.Running()) finish();
            }
            const double lv = glow.Level(run.Running(), t / 1000.0);
            if (lv != lineState.level) {
                lineState.level = lv;
                if (line) InvalidateRect(line, nullptr, FALSE);
            }
            return;
        }
        render(list, reevaluate());            // the 2 s poll, as before
    };
    SetWindowSubclass(dlg, Sub::Proc, 1, (DWORD_PTR)&refresh);
    SetTimer(dlg, TIMER_ID, 2000, nullptr);   // poll while it is open
    SetTimer(dlg, PULSE_ID, 50, nullptr);     // phase 199.4: glow, re-check, keep-alive
    if (hooks.keepAlive) { hooks.keepAlive(); lastKeep = 0; }

    {
        // Phase 119: the app's bar, and a real font: these set none and
        // showed the system default.
        chrome::Flags cf;
        cf.minimize = false;
        cf.maximize = false;
        cf.resizable = false;
        WindowChrome::InstallOptions io;
        io.shiftChildren = true;
        static HFONT font = CreateFontW(-Theme::Type::STRONG, 0, 0, 0, FW_NORMAL, FALSE,
            FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, Theme::FONT_LABEL);
        io.font = font;
        WindowChrome::Install(dlg, cf, io);
    }

    if (owner) EnableWindow(owner, FALSE);
    if (panel) EnableWindow(panel, FALSE);

    // Grey out every screen except this one, then put the dialog above
    // the dimmers -- they are TOPMOST, so without this it would be
    // behind its own overlay.
    detail::ScreenDim dim;
    dim.Create(hmon);
    SetWindowPos(dlg, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    SetForegroundWindow(dlg);
    SetFocus(dlg);

    // Phase 181.2b: each control's tip, from the Help's "Every control,
    // in one line". Lives until the dialog is destroyed below.
    Tooltips tips;
    tips.Create(dlg);
    {
        static const Tooltips::ById kTips[] = {
            {ID_LIST, "ready.list"}, {ID_ADC, "ready.adc"}, {ID_HELP, "ready.explain"},
            {ID_RECHECK, "ready.recheck"}, {ID_CONTINUE, "ready.continue"},
            {ID_LINE, "ready.recheck"},
        };
        tips.AddAll(kTips);
        for (HWND h : ticks) tips.Add(h, "ready.tick");
    }
    MSG msg = {};
    while (!st.done) {
        if (!GetMessageW(&msg, nullptr, 0, 0)) break;
        // Escape closes the gate without ticking anything, so it
        // returns false and the manual items stay unconfirmed. A
        // keyboard way out matters in the dark; silently counting it
        // as confirmation would not.
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            st.done = true;
            continue;
        }
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    bool allTicked = !ticks.empty();
    for (HWND t : ticks)
        if (SendMessageW(t, BM_GETCHECK, 0, 0) != BST_CHECKED) allTicked = false;

    KillTimer(dlg, TIMER_ID);
    KillTimer(dlg, PULSE_ID);
    dim.Destroy();
    if (owner) EnableWindow(owner, TRUE);
    if (panel) EnableWindow(panel, TRUE);
    DestroyWindow(dlg);
    if (owner) SetForegroundWindow(owner);
    return allTicked;
}

} // namespace raduk::gui
