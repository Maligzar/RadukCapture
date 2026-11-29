#pragma once
// ============================================================
// Tooltips.h -- phase 181: a tooltip on every control, from the Help
//
// The tip text is not written here. It is one line per control in the
// Help's section "Every control, in one line", compiled into
// core/HelpTips.h by tools/help_tips.py, so a tip and the Help cannot
// drift apart. A window registers each control under its key:
//
//   m_tips.Create(m_hwnd, enabled);
//   m_tips.Add(m_btnLocate, "mount.locate");
//
// forwards WM_NOTIFY (so the colours follow night vision, and F1 knows
// which tip is showing):
//
//   case WM_NOTIFY: { LRESULT r; if (m_tips.HandleNotify(lp, r)) return r; break; }
//
// and on WM_HELP opens the Help at m_tips.ShowingSection().
//
// Each control is registered twice: as itself, and as its rectangle on
// the parent. A disabled control gets no mouse messages (they go to the
// parent), and a disabled button is exactly the one whose purpose a
// reader wonders about, so the rectangle covers it. The rectangles are
// refreshed from the controls on the parent's own mouse moves (181.1),
// so a panel that scrolls, switches tabs or lays out again keeps them
// right, and a hidden control's rectangle is empty.
// ============================================================
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <deque>
#include <functional>
#include <string>
#include <vector>
#include "core/HelpTips.h"
#include "gui/Theme.h"
#include "core/RigConfig.h"

#pragma comment(lib, "comctl32.lib")

namespace raduk::gui {

class Tooltips {
public:
    Tooltips() = default;
    Tooltips(const Tooltips&) = delete;              // the parent's subclass holds `this`
    Tooltips& operator=(const Tooltips&) = delete;
    // rig.ini [Rig] Tooltips (default 1).
    static bool EnabledInRig() {
        return GetPrivateProfileIntA("Rig", "Tooltips", 1,
                   raduk::core::RigConfig::PublicIniPath().c_str()) != 0;
    }
    // enabled: rig.ini [Rig] Tooltips unless given. Off, Add does nothing.
    void Create(HWND parent) { Create(parent, EnabledInRig()); }
    void Create(HWND parent, bool enabled) {
        // A window made again (REPORT's plain fallback) starts its tips
        // afresh: the old tooltip went with the old parent.
        if (m_tip && (parent != m_parent || !IsWindow(m_tip))) {
            if (IsWindow(m_tip)) DestroyWindow(m_tip);
            m_tip = nullptr;
            m_entries.clear();
            m_hoverFn = nullptr;
            m_hoverTip = nullptr;
            m_text.clear();
            m_showing = nullptr;
        }
        m_parent = parent;
        if (!enabled || !parent || m_tip) return;
        m_tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!m_tip) return;
        SetWindowTheme(m_tip, L"", L"");   // without its visual style the colours apply
        SendMessageW(m_tip, TTM_SETMAXTIPWIDTH, 0, 320);
        ApplyColours();
        SetWindowSubclass(parent, ParentProc, (UINT_PTR)this, (DWORD_PTR)this);
    }

    // A table of control ids and keys, for a window that names its
    // controls by id: { ID_BTN_ZOOM, "panel.zoom" }.
    struct ById { int id; const char* key; };
    // A key named in code rather than in a table (181.3's hover tips).
    static constexpr const char* TipKey(const char* k) { return k; }
    template <size_t N> int AddAll(const ById (&t)[N]) {
        int n = 0;
        for (const auto& e : t) n += Add(GetDlgItem(m_parent, e.id), e.key) ? 1 : 0;
        return n;
    }

    // False when the key has no tip (tools/help_tips.py --check fails on
    // that in CI, so it only happens in a build that skipped the check).
    bool Add(HWND control, const char* key) {
        if (!m_tip || !control) return false;
        const auto* t = core::helptips::Find(key);
        if (!t) return false;
        m_text.push_back(Wide(t->text));
        Entry e{control, t, {}};
        m_entries.push_back(e);
        const UINT_PTR index = m_entries.size();   // rectangle tools: 1, 2, ...

        TTTOOLINFOW ti{};
        ti.cbSize = TTTOOLINFOW_V2_SIZE;
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = m_parent;
        ti.uId = (UINT_PTR)control;
        ti.lpszText = const_cast<LPWSTR>(m_text.back().c_str());
        SendMessageW(m_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);

        const RECT r = RectOf(control);
        m_entries.back().rect = r;
        TTTOOLINFOW tr{};
        tr.cbSize = TTTOOLINFOW_V2_SIZE;
        tr.uFlags = TTF_SUBCLASS;
        tr.hwnd = m_parent;
        tr.uId = index;
        tr.rect = r;
        tr.lpszText = ti.lpszText;
        SendMessageW(m_tip, TTM_ADDTOOLW, 0, (LPARAM)&tr);
        return true;
    }

    // Phase 181.3: a surface that is painted, not made of controls (the sky
    // map, the status bar). keyAt is asked, on each mouse move over the
    // parent, which tip the point is over, in client pixels; nullptr for
    // none. Write each key as TipKey("...") so tools/help_tips.py sees it.
    void AddHover(std::function<const char*(POINT)> keyAt) {
        if (!m_tip || m_hoverFn) return;
        m_hoverFn = std::move(keyAt);
        TTTOOLINFOW ti{};
        ti.cbSize = TTTOOLINFOW_V2_SIZE;
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = m_parent;
        ti.uId = kHoverId;
        ti.rect = RECT{0, 0, 32767, 32767};   // the whole client; keyAt decides
        ti.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(m_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }

    // From the parent's WM_NOTIFY. Colours are set as each tip appears,
    // so a switch to night vision reaches the next one.
    bool HandleNotify(LPARAM lp, LRESULT& out) {
        auto* nh = reinterpret_cast<NMHDR*>(lp);
        if (!m_tip || !nh || nh->hwndFrom != m_tip) return false;
        if (nh->code == TTN_SHOW) {
            ApplyColours();
            m_showing = Lookup(nh->idFrom);
            out = FALSE;   // let the tooltip place itself
            return true;
        }
        if (nh->code == TTN_POP) { m_showing = nullptr; out = 0; return true; }
        if (nh->code == TTN_GETDISPINFOW && nh->idFrom == kHoverId) {
            auto* di = reinterpret_cast<NMTTDISPINFOW*>(nh);
            m_hoverText = m_hoverTip ? Wide(m_hoverTip->text) : std::wstring();
            di->lpszText = const_cast<LPWSTR>(m_hoverText.c_str());   // empty: no tip
            out = 0;
            return true;
        }
        return false;
    }

    // The Help heading for F1, or fallback when no tip is showing.
    std::string ShowingSection(const char* fallback) const {
        return m_showing ? std::string(m_showing->section) : std::string(fallback ? fallback : "");
    }
    bool IsActive() const { return m_tip != nullptr; }

    // Phase 181.2: where F1 over any tip goes (main.cpp: the Help window).
    static void SetHelpHandler(std::function<void(const std::string&)> h) { HelpHandler() = std::move(h); }
    size_t Count() const { return m_entries.size(); }

private:
    struct Entry { HWND control; const core::helptips::Tip* tip; RECT rect; };

    RECT RectOf(HWND control) const {
        RECT r{};
        if (!IsWindowVisible(control)) return r;   // a hidden control: no rectangle
        GetWindowRect(control, &r);
        MapWindowPoints(nullptr, m_parent, reinterpret_cast<POINT*>(&r), 2);
        return r;
    }
    // Only the parent sees a move over a disabled control or bare panel,
    // which is exactly when a rectangle tool is the one that can show.
    void RefreshRects() {
        for (size_t i = 0; i < m_entries.size(); ++i) {
            const RECT r = RectOf(m_entries[i].control);
            if (EqualRect(&r, &m_entries[i].rect)) continue;
            m_entries[i].rect = r;
            TTTOOLINFOW tr{};
            tr.cbSize = TTTOOLINFOW_V2_SIZE;
            tr.hwnd = m_parent;
            tr.uId = i + 1;
            tr.rect = r;
            SendMessageW(m_tip, TTM_NEWTOOLRECTW, 0, (LPARAM)&tr);
        }
    }
    static LRESULT CALLBACK ParentProc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                       UINT_PTR id, DWORD_PTR ref) {
        auto* self = reinterpret_cast<Tooltips*>(ref);
        if (msg == WM_MOUSEMOVE && self && self->m_tip) {
            self->RefreshRects();
            if (self->m_hoverFn) {   // 181.3: a new key under the mouse is a new tip
                const POINT pt{GET_X_LPARAM_(lp), GET_Y_LPARAM_(lp)};
                const char* key = self->m_hoverFn(pt);
                const auto* t = key ? core::helptips::Find(key) : nullptr;
                if (t != self->m_hoverTip) {
                    self->m_hoverTip = t;
                    SendMessageW(self->m_tip, TTM_POP, 0, 0);
                }
            }
        }
        // Phase 181.2: the tooltip's notifications and F1 are handled here,
        // so a window needs no forwarding of its own: colours follow night
        // vision on every show, and F1 over a tip opens the Help at its
        // section through the one handler main.cpp sets.
        if (msg == WM_NOTIFY && self) { LRESULT ignored; self->HandleNotify(lp, ignored); }
        if (msg == WM_HELP && self && self->m_showing && HelpHandler()) {
            HelpHandler()(self->m_showing->section);
            return TRUE;
        }
        if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, ParentProc, id);
        return DefSubclassProc(h, msg, wp, lp);
    }

    const core::helptips::Tip* Lookup(UINT_PTR id) const {
        if (id == kHoverId) return m_hoverTip;
        if (id >= 1 && id <= m_entries.size()) return m_entries[id - 1].tip;
        for (const auto& e : m_entries) if ((UINT_PTR)e.control == id) return e.tip;
        return nullptr;
    }
    void ApplyColours() {
        SendMessageW(m_tip, TTM_SETTIPBKCOLOR, (WPARAM)Theme::NV(Theme::Rgb::PANEL), 0);
        SendMessageW(m_tip, TTM_SETTIPTEXTCOLOR, (WPARAM)Theme::NV(Theme::Rgb::TEXT), 0);
    }
    static std::function<void(const std::string&)>& HelpHandler() {
        static std::function<void(const std::string&)> h;
        return h;
    }
    static std::wstring Wide(const char* s) {
        const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
        std::wstring w(n > 0 ? n - 1 : 0, L'\0');
        if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
        return w;
    }

    static constexpr UINT_PTR kHoverId = 0xF181;   // never an HWND or a 1-based index this small table reaches
    static int GET_X_LPARAM_(LPARAM lp) { return (int)(short)LOWORD(lp); }
    static int GET_Y_LPARAM_(LPARAM lp) { return (int)(short)HIWORD(lp); }

    HWND m_parent = nullptr;
    HWND m_tip = nullptr;
    std::function<const char*(POINT)> m_hoverFn;   // 181.3
    const core::helptips::Tip* m_hoverTip = nullptr;
    std::wstring m_hoverText;
    std::vector<Entry> m_entries;
    std::deque<std::wstring> m_text;   // a deque: pointers into it stay valid as it grows
    const core::helptips::Tip* m_showing = nullptr;
};

} // namespace raduk::gui
