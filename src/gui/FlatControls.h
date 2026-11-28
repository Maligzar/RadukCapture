#pragma once
// ============================================================
// FlatControls.h -- phase 178.3: one style for every control
//
// FlatButton.h gave buttons the instrument face in phase 132.3b; edit
// boxes, combo boxes, lists and check boxes stayed system-drawn in a
// dozen windows (white boxes on a dark panel, the one thing night vision
// could not reach). This is the rest, in one place, so a new window gets
// the look by calling it instead of rediscovering it:
//
//   HWND b = flat::Button(parent, L"RUN", x, y, w, h, id);   // owner-drawn face
//   HWND e = flat::Edit(parent, L"", style, x, y, w, h, id); // flat, 1 px frame
//   flat::Prepare(combo);                // drop the visual style so tokens apply
//
// and in the window procedure, before DefWindowProc:
//
//   LRESULT r;
//   if (flat::HandleMessage(hwnd, msg, wp, lp, r)) return r;
//
// which answers WM_DRAWITEM for the buttons and every WM_CTLCOLOR* with
// the tokens, through Theme::NV so night vision turns them red.
//
// tools/control_style_check.py fails CI on a stock control in a window
// that does not use this (or answer the messages itself).
// ============================================================
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <uxtheme.h>
#include "gui/FlatButton.h"
#include "gui/Theme.h"

#pragma comment(lib, "uxtheme.lib")

namespace raduk::gui::flat {

// Without its visual style a control paints with the colours its parent
// answers in WM_CTLCOLOR*, which is what lets the tokens reach it.
inline void Prepare(HWND h) { if (h) SetWindowTheme(h, L"", L""); }

inline HWND Button(HWND parent, const wchar_t* text, int x, int y, int w, int h, int id,
                   DWORD extra = WS_TABSTOP) {
    HWND b = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | extra,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    Prepare(b);
    return b;
}

// A plain WS_BORDER frame (one pixel) rather than the sunken 3-D client
// edge; the face and text come from WM_CTLCOLOREDIT.
inline HWND Edit(HWND parent, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id) {
    HWND e = CreateWindowExW(0, L"EDIT", text, WS_CHILD | WS_VISIBLE | WS_BORDER | style,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
    Prepare(e);
    return e;
}

// Every WM_CTLCOLOR* a window sees, on tokens. Edits and lists sit a step
// darker than the panel so a field reads as a field.
inline bool HandleMessage(HWND, UINT msg, WPARAM wp, LPARAM lp, LRESULT& out) {
    switch (msg) {
        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            if (dis && dis->CtlType == ODT_BUTTON) { DrawFlatButton(dis); out = TRUE; return true; }
            return false;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            HDC dc = (HDC)wp;
            SetTextColor(dc, Theme::NV(Theme::Rgb::TEXT));
            SetBkColor(dc, Theme::NV(Theme::Rgb::BG_VOID));
            out = (LRESULT)Theme::Brush(Theme::Rgb::BG_VOID);
            return true;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            // Labels, check boxes and read-only edits (which ask as STATIC).
            HDC dc = (HDC)wp;
            HWND h = (HWND)lp;
            wchar_t cls[16] = {};
            GetClassNameW(h, cls, 16);
            const bool field = _wcsicmp(cls, L"Edit") == 0;
            SetTextColor(dc, Theme::NV(Theme::Rgb::TEXT));
            SetBkColor(dc, Theme::NV(field ? Theme::Rgb::BG_VOID : Theme::Rgb::DEEP));
            out = (LRESULT)Theme::Brush(field ? Theme::Rgb::BG_VOID : Theme::Rgb::DEEP);
            return true;
        }
    }
    return false;
}

// For a window that already colours its own labels (and may sit on a
// different background): only the buttons' faces and the fields.
inline bool HandleButtonsAndFields(UINT msg, WPARAM wp, LPARAM lp, LRESULT& out) {
    if (msg == WM_DRAWITEM || msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX)
        return HandleMessage(nullptr, msg, wp, lp, out);
    return false;
}

} // namespace raduk::gui::flat
