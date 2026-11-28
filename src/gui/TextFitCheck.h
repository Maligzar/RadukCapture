#pragma once
// Phase 178.1: measure every label, button and check box in every visible
// window of this process, in the control's own font, for core/TextFit.h to
// judge. Run by the scenario step `fit NAME` (main.cpp).
//
// What is measured, and what is not:
//   - STATIC text (not icons or bitmaps). It wraps unless it is SS_SIMPLE
//     or SS_LEFTNOWORDWRAP; a wrapping one fails only if its lines do not
//     fit the height.
//   - BUTTON push buttons, check boxes and radio buttons (group boxes are
//     frames, not text). They wrap only with BS_MULTILINE.
//   - Owner-drawn statics and buttons: measured from their window text in
//     their font, which is what most of this app's owner draw paints; a
//     control that paints something else reads as approximate.
//   - Text the control shortens on purpose (SS_ENDELLIPSIS, SS_PATHELLIPSIS,
//     SS_WORDELLIPSIS, DT_END_ELLIPSIS in owner draw) is skipped: an
//     ellipsis is a choice, not a clip.
//   - Edit boxes, lists and combo boxes are not text-fit questions.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string>
#include <vector>
#include "../core/TextFit.h"

namespace raduk::gui::textfit {

inline std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
inline std::wstring TextOf(HWND h) {
    const int n = GetWindowTextLengthW(h);
    std::wstring w((size_t)n + 1, L'\0');
    GetWindowTextW(h, w.data(), n + 1);
    w.resize((size_t)n);
    // A Win32 label's '&' marks a mnemonic and is not drawn.
    std::wstring out;
    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] == L'&' && i + 1 < w.size() && w[i + 1] != L'&') continue;
        out += w[i];
    }
    return out;
}

struct Ctx { std::string window; std::vector<raduk::core::textfit::Item>* out; };

inline BOOL CALLBACK OneChild(HWND h, LPARAM lp) {
    auto* c = reinterpret_cast<Ctx*>(lp);
    if (!IsWindowVisible(h)) return TRUE;
    wchar_t cls[32] = {};
    GetClassNameW(h, cls, 32);
    const LONG st = (LONG)GetWindowLongPtrW(h, GWL_STYLE);
    raduk::core::textfit::Item it;
    if (_wcsicmp(cls, L"Static") == 0) {
        const LONG type = st & SS_TYPEMASK;
        if (type == SS_ICON || type == SS_BITMAP || type == SS_ENHMETAFILE || type == SS_ETCHEDFRAME ||
            type == SS_BLACKRECT || type == SS_GRAYRECT || type == SS_WHITERECT ||
            type == SS_BLACKFRAME || type == SS_GRAYFRAME || type == SS_WHITEFRAME) return TRUE;
        if (st & (SS_ENDELLIPSIS | SS_PATHELLIPSIS | SS_WORDELLIPSIS)) return TRUE;
        it.kind = type == SS_OWNERDRAW ? "owner-drawn" : "static";
        it.wraps = type != SS_SIMPLE && type != SS_LEFTNOWORDWRAP && type != SS_OWNERDRAW;
    } else if (_wcsicmp(cls, L"Button") == 0) {
        const LONG type = st & BS_TYPEMASK;
        if (type == BS_GROUPBOX) return TRUE;
        if (type == BS_OWNERDRAW) it.kind = "owner-drawn";
        else if (type == BS_CHECKBOX || type == BS_AUTOCHECKBOX || type == BS_3STATE ||
                 type == BS_AUTO3STATE || type == BS_RADIOBUTTON || type == BS_AUTORADIOBUTTON) it.kind = "checkbox";
        else it.kind = "button";
        it.wraps = (st & BS_MULTILINE) != 0;
    } else {
        return TRUE;
    }
    const std::wstring text = TextOf(h);
    if (text.empty()) return TRUE;
    RECT cr{};
    GetClientRect(h, &cr);
    const int inset = raduk::core::textfit::InsetW(it.kind == "owner-drawn" ? "button" : it.kind);
    it.boxW = (cr.right - cr.left) - inset;
    it.boxH = cr.bottom - cr.top;
    HDC dc = GetDC(h);
    if (!dc) return TRUE;
    HFONT f = (HFONT)SendMessageW(h, WM_GETFONT, 0, 0);
    HGDIOBJ old = f ? SelectObject(dc, f) : nullptr;
    RECT r{0, 0, it.boxW > 0 ? it.boxW : 1, 0};
    if (it.wraps) {
        DrawTextW(dc, text.c_str(), (int)text.size(), &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        it.textW = r.right - r.left;
        it.textH = r.bottom - r.top;
    } else {
        // One line; a hard line break makes more, and each must fit.
        DrawTextW(dc, text.c_str(), (int)text.size(), &r, DT_CALCRECT | DT_NOPREFIX);
        it.textW = r.right - r.left;
        it.textH = r.bottom - r.top;
    }
    if (old) SelectObject(dc, old);
    ReleaseDC(h, dc);
    it.window = c->window;
    it.id = GetDlgCtrlID(h);
    it.text = Utf8(text);
    c->out->push_back(it);
    return TRUE;
}

inline BOOL CALLBACK OneTop(HWND h, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
    Ctx c{Utf8(TextOf(h)), reinterpret_cast<std::vector<raduk::core::textfit::Item>*>(lp)};
    if (c.window.empty()) {
        wchar_t cls[64] = {};
        GetClassNameW(h, cls, 64);
        c.window = Utf8(cls);
    }
    EnumChildWindows(h, OneChild, reinterpret_cast<LPARAM>(&c));
    return TRUE;
}

// Every measured control in every visible window of this process.
inline std::vector<raduk::core::textfit::Item> MeasureAll() {
    std::vector<raduk::core::textfit::Item> items;
    EnumWindows(OneTop, reinterpret_cast<LPARAM>(&items));
    return items;
}

} // namespace raduk::gui::textfit
