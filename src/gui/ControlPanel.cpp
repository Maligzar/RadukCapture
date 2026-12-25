// ============================================================
// ControlPanel.cpp — Persistent floating panel for RadukCapture
// Condensed layout: fits all sections (VIEW/PROFILE/CAMERA/
// FOCUSER/MOUNT/CAPTURE) in ~680px without scrolling.
// Two-column camera sliders, tighter row heights throughout.
// ============================================================

#include "ButtonIcons.h"
#include "ToolbarLayout.h"
#include "ControlPanel.h"
#include <chrono>   // phase 210.0: the RAM line's time to the safety stop
#include "gui/PanelScroll.h"
#include "core/TrackingConfirm.h"
#include "core/TempText.h"
#include "core/EafLink.h"   // phase 222
#include "../core/ExposureScale.h"
#include "../core/CameraEntry.h"
#include "Theme.h"
#include "FlatButton.h"
#include "core/RigConfig.h"
#include "core/Paths.h"
#include "core/TextConv.h"
#include <windowsx.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <commctrl.h>
#include <shlobj.h>
#include <uxtheme.h>

#pragma comment(lib, "uxtheme.lib")

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")

static constexpr wchar_t PANEL_CLASS_NAME[] = L"RadukControlPanel";

namespace raduk::gui {

// Phase 120: the panel tabs. Clear of ID_BTN_* and ID_TB_*.
static constexpr int kTabFirstId = 3100;
static constexpr int kTabCount = 5;   // CAMERA FOCUS MOUNT OUTPUT DEW (DEW 2026-12-23)

ControlPanel::~ControlPanel() {
    if (m_panelHwnd) { DestroyWindow(m_panelHwnd); m_panelHwnd = nullptr; }
}

// ── Panel WndProc ──────────────────────────────────────────────

LRESULT CALLBACK ControlPanel::PanelWndProc(HWND hwnd, UINT msg,
                                              WPARAM wParam, LPARAM lParam) {
    ControlPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto cs = reinterpret_cast<CREATESTRUCT*>(lParam);
        self = static_cast<ControlPanel*>(cs->lpCreateParams);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ControlPanel*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
        case WM_MOUSEACTIVATE:
            // Don't activate the panel window (keeps main window focused for
            // keyboard shortcuts), but DO allow the click to pass through to
            // child controls so buttons visually depress and sliders drag.
            return MA_NOACTIVATE;

        case WM_PARENTNOTIFY:
            // When a child edit box is clicked, explicitly give it focus
            if (LOWORD(wParam) == WM_LBUTTONDOWN) {
                HWND child = (HWND)lParam;
                if (child) {
                    wchar_t cls[32];
                    GetClassNameW(child, cls, 32);
                    if (wcscmp(cls, L"Edit") == 0) {
                        SetForegroundWindow(hwnd);
                        SetFocus(child);
                    }
                }
            }
            break;

        // Phase 71 (review): the arrow-forwarding that used to live here
        // is gone. Phase 60 routes keys from the message pump before
        // dispatch, so arrows destined for this panel are consumed and
        // this proc never sees them -- the forward had become
        // unreachable. Left in place it would have been a second path
        // to the jog handler waiting to double-fire the moment the
        // routing rules changed.

        case WM_SIZE: {
            if (!self || !self->m_panelHwnd) break;
            // Guard: if RebuildControls hasn't run yet, m_contentBottom is 0
            // and the scroll calc would be nonsense. Skip until first build done.
            if (self->m_contentBottom < 1) break;
            int panelH = HIWORD(lParam);
            if (panelH < 1) break;
            self->ResyncScroll(self->m_contentBottom + 8, panelH);   // 2026-12-12: children follow the clamp
            InvalidateRect(hwnd, nullptr, FALSE);
            break;
        }

        case WM_VSCROLL: {
            if (!self) break;
            SCROLLINFO si = {}; si.cbSize = sizeof(si); si.fMask = SIF_ALL;
            GetScrollInfo(hwnd, SB_VERT, &si);
            int oldPos = si.nPos;
            switch (LOWORD(wParam)) {
                case SB_TOP:         si.nPos = si.nMin; break;
                case SB_BOTTOM:      si.nPos = si.nMax; break;
                case SB_LINEUP:      si.nPos -= 20; break;
                case SB_LINEDOWN:    si.nPos += 20; break;
                case SB_PAGEUP:      si.nPos -= si.nPage; break;
                case SB_PAGEDOWN:    si.nPos += si.nPage; break;
                case SB_THUMBTRACK:  si.nPos = si.nTrackPos; break;
                default: break;
            }
            { int lo = si.nMin, hi = si.nMax - (int)si.nPage + 1; si.nPos = si.nPos < lo ? lo : si.nPos > hi ? hi : si.nPos; }
            si.fMask = SIF_POS;
            SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
            int delta = oldPos - si.nPos;
            if (delta != 0) {
                self->m_scrollY = si.nPos;
                ScrollWindowEx(hwnd, 0, delta, nullptr, nullptr, nullptr, nullptr,
                               SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (!self) break;
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            SCROLLINFO si = {}; si.cbSize = sizeof(si); si.fMask = SIF_ALL;
            GetScrollInfo(hwnd, SB_VERT, &si);
            int oldPos = si.nPos;
            si.nPos -= delta / 3;  // 120 units per notch → 40px scroll
            { int lo = si.nMin, hi = si.nMax - (int)si.nPage + 1; si.nPos = si.nPos < lo ? lo : si.nPos > hi ? hi : si.nPos; }
            si.fMask = SIF_POS;
            SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
            int scrollDelta = oldPos - si.nPos;
            if (scrollDelta != 0) {
                self->m_scrollY = si.nPos;
                ScrollWindowEx(hwnd, 0, scrollDelta, nullptr, nullptr, nullptr, nullptr,
                               SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
            }
            return 0;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (!dis) break;

            // Phase 120: a toolbar button living on a tab.
            if ((int)dis->CtlID >= ID_TB_FIRST && (int)dis->CtlID <= ID_TB_LAST) {
                if (self->m_stripDraw) self->m_stripDraw(dis);
                return TRUE;
            }

            // 2026-12-23: the USB block, drawn.
            if (dis->hwndItem && dis->hwndItem == self->m_usbPanel) {
                self->DrawUsbPanel(dis);
                return TRUE;
            }
            // 2026-12-23: the DEW tab's block.
            if (dis->hwndItem && dis->hwndItem == self->m_dewPanel) {
                self->DrawDewPanel(dis);
                return TRUE;
            }
            if (dis->hwndItem && dis->hwndItem == self->m_storagePanel) {
                self->DrawStoragePanel(dis);
                return TRUE;
            }

            // ── Section header owner-draw ──────────────────────
            if (self->m_sectionHeaders.count(dis->hwndItem)) {
                HDC  hdc = dis->hDC;
                RECT r   = dis->rcItem;
                int  x   = r.left, y = r.top;
                int  w   = r.right - r.left;
                int  h   = r.bottom - r.top;

                // Get title from window text
                wchar_t wtitle[64] = {};
                GetWindowTextW(dis->hwndItem, wtitle, 64);
                char title[64] = {};
                WideCharToMultiByte(CP_ACP, 0, wtitle, -1, title, 64, nullptr, nullptr);

                // Phase 132.3: an engraved legend, not a coloured badge.
                // The per-section circle, its initial and the section's
                // own accent were colour-coding that night vision turned
                // into six shades of one red; the title says which
                // section it is, and it is the only thing that does.
                const COLORREF legend = Theme::NV(Theme::Rgb::TEXT_DIM);
                {
                    HBRUSH bg = CreateSolidBrush(Theme::NV(Theme::Rgb::PANEL));
                    FillRect(hdc, &r, bg);
                    DeleteObject(bg);
                }
                // Title: Barlow Condensed, upper case, tracked a pixel.
                {
                    HFONT ft = CreateFontA(-12, 0,0,0, FW_BOLD, 0,0,0,
                        ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                        CLEARTYPE_QUALITY, DEFAULT_PITCH|FF_DONTCARE, "Barlow Condensed");
                    HFONT oldf = ft ? (HFONT)SelectObject(hdc, ft) : nullptr;
                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, legend);
                    const int oldExtra = SetTextCharacterExtra(hdc, 1);
                    RECT tr = {x + Theme::Space::SM, y, x+w-Theme::Space::SM, y+h};
                    DrawTextA(hdc, title, -1, &tr, DT_LEFT|DT_VCENTER|DT_SINGLELINE);
                    SetTextCharacterExtra(hdc, oldExtra);
                    if (oldf) SelectObject(hdc, oldf);
                    if (ft)   DeleteObject(ft);
                }
                // The engraved rule: a hairline, then a lit edge under it.
                {
                    HPEN dark = CreatePen(PS_SOLID, 1, Theme::NV(Theme::Rgb::BORDER));
                    HPEN lit  = CreatePen(PS_SOLID, 1, Theme::HighlightOver(Theme::Rgb::PANEL, 1.0f));
                    HPEN op = (HPEN)SelectObject(hdc, dark);
                    MoveToEx(hdc, x, y+h-2, nullptr);
                    LineTo(hdc, x+w, y+h-2);
                    SelectObject(hdc, lit);
                    MoveToEx(hdc, x, y+h-1, nullptr);
                    LineTo(hdc, x+w, y+h-1);
                    SelectObject(hdc, op);
                    DeleteObject(dark);
                    DeleteObject(lit);
                }
                return TRUE;
            }

            // PLANET LOCK button
            if (dis->hwndItem == self->m_btnSync) {
                HDC hdc      = dis->hDC;
                RECT r       = dis->rcItem;
                bool pressed = (dis->itemState & ODS_SELECTED) != 0;
                bool locked  = self->m_planetLock;

                // Phase 132.3: tracking is a LIVE state (the design
                // language's role for mount and tracking), shown with
                // Live's square, on a face tinted toward it.
                COLORREF bg = locked
                    ? Theme::Mix(Theme::NV(Theme::Rgb::PANEL), Theme::NV(Theme::Rgb::GREEN), pressed ? 0.32f : 0.22f)
                    : (pressed ? Theme::NV(Theme::Rgb::BORDER)   : Theme::NV(Theme::Rgb::PANEL));
                HBRUSH hbg = CreateSolidBrush(bg);
                FillRect(hdc, &r, hbg);
                DeleteObject(hbg);

                HPEN pen = CreatePen(PS_SOLID, 1,
                    locked ? Theme::NV(Theme::Rgb::GREEN) : Theme::NV(Theme::Rgb::BORDER));
                HPEN oldPen = (HPEN)SelectObject(hdc, pen);
                HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, r.left, r.top, r.right, r.bottom);
                SelectObject(hdc, oldPen);
                SelectObject(hdc, oldBrush);
                DeleteObject(pen);

                const wchar_t* label = locked ? L"\u25A0 TRACKING" : L"PLANET LOCK";
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, locked ? Theme::NV(Theme::Rgb::GREEN) : Theme::NV(Theme::Rgb::TEXT));
                DrawTextW(hdc, label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                Theme::FocusRing(hdc, r, dis->itemState);   // 132.6
                return TRUE;
            }

            // AUTO FOCUS / ABORT AF button — cyan when idle, amber when running
            if (dis->hwndItem == self->m_btnAutofocus) {
                HDC hdc      = dis->hDC;
                RECT r       = dis->rcItem;
                bool pressed = (dis->itemState & ODS_SELECTED) != 0;
                bool running = self->m_afRunning;

                // Phase 132.3: neutral at rest; caution, and a face
                // tinted toward it, only while the focuser is moving.
                COLORREF bg = running
                    ? Theme::Mix(Theme::NV(Theme::Rgb::PANEL), Theme::NV(Theme::Rgb::AMBER), pressed ? 0.30f : 0.20f)
                    : (pressed ? Theme::NV(Theme::Rgb::BORDER) : Theme::NV(Theme::Rgb::PANEL));
                HBRUSH hbg = CreateSolidBrush(bg);
                FillRect(hdc, &r, hbg);
                DeleteObject(hbg);

                HPEN pen = CreatePen(PS_SOLID, 1,
                    running ? Theme::NV(Theme::Rgb::AMBER) : Theme::NV(Theme::Rgb::BORDER));
                HPEN oldPen = (HPEN)SelectObject(hdc, pen);
                HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, r.left, r.top, r.right, r.bottom);
                SelectObject(hdc, oldPen);
                SelectObject(hdc, oldBrush);
                DeleteObject(pen);

                // Phase 96.4: depth, inside the rect the control
                // already owns. See Theme::RaiseInRect for why a cast
                // shadow is not available on this surface.
                Theme::RaiseInRect(hdc, r, Theme::Rgb::PANEL,
                                   Theme::Elev::RAISED);

                const wchar_t* label = running ? L"\u25A0  ABORT AF" : L"\u2605  AUTO FOCUS";
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, running ? Theme::NV(Theme::Rgb::AMBER) : Theme::NV(Theme::Rgb::TEXT));
                HFONT f = CreateFontW(-Theme::Type::BODY, 0, 0, 0, FW_BOLD,
                    FALSE, FALSE, FALSE,
                    ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Barlow Condensed");
                HFONT old = f ? (HFONT)SelectObject(hdc, f) : nullptr;
                DrawTextW(hdc, label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                if (old) SelectObject(hdc, old);
                if (f) DeleteObject(f);
                Theme::FocusRing(hdc, r, dis->itemState);   // 132.6
                return TRUE;
            }

            // AE AUTO button — dim=off, cyan=advisory, green=auto
            if (dis->hwndItem == self->m_btnAEAuto) {
                HDC  hdc     = dis->hDC;
                RECT r       = dis->rcItem;
                bool pressed = (dis->itemState & ODS_SELECTED) != 0;
                int  state   = self->m_aeState;  // 0=off, 1=advisory, 2=auto

                // Phase 132.3: tokens throughout. Off reads dim, advisory
                // takes the signal colour, auto is live and tints its face.
                COLORREF bg = (state == 2) ? Theme::Mix(Theme::NV(Theme::Rgb::PANEL), Theme::NV(Theme::Rgb::GREEN), pressed ? 0.28f : 0.18f)
                            :               (pressed ? Theme::NV(Theme::Rgb::BORDER)  : Theme::NV(Theme::Rgb::PANEL));
                COLORREF fg = (state == 2) ? Theme::NV(Theme::Rgb::GREEN)
                            : (state == 1) ? Theme::NV(Theme::Rgb::ACCENT)
                            :               Theme::NV(Theme::Rgb::TEXT_DIM);
                HBRUSH hbg = CreateSolidBrush(bg);
                FillRect(hdc, &r, hbg);
                DeleteObject(hbg);
                HPEN pen = CreatePen(PS_SOLID, 1, fg);
                HPEN oldPen = (HPEN)SelectObject(hdc, pen);
                HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, r.left, r.top, r.right, r.bottom);
                SelectObject(hdc, oldPen); SelectObject(hdc, oldBrush);
                DeleteObject(pen);
                const wchar_t* lbl = (state == 2) ? L"AE AUTO"
                                   : (state == 1) ? L"AE ADV" : L"AE OFF";
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, fg);
                HFONT f = CreateFontW(-Theme::Type::BODY, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                    ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Barlow Condensed");
                HFONT old = f ? (HFONT)SelectObject(hdc, f) : nullptr;
                DrawTextW(hdc, lbl, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                if (old) SelectObject(hdc, old);
                if (f) DeleteObject(f);
                return TRUE;
            }

            // RECORD / STOP button — red=recording, amber=paused, cyan=idle
            if (dis->hwndItem == self->m_btnRecord) {
                HDC  hdc     = dis->hDC;
                RECT r       = dis->rcItem;
                bool pressed = (dis->itemState & ODS_SELECTED) != 0;
                bool rec     = self->m_status.recording;
                bool paused  = self->m_recordPaused;
                const bool flushing = self->m_flushOn && !rec;   // 2026-11-24

                // Background
                // Phase 132.3: tokens throughout. At rest a neutral face
                // with the signal colour's 2 px outline -- the heaviest
                // line on the panel, which is what makes it the primary
                // control in night vision, where the signal colour is
                // dimmer than text. Recording and paused tint the face.
                const COLORREF face = Theme::NV(Theme::Rgb::PANEL);
                COLORREF bg = (paused || flushing) ? Theme::Mix(face, Theme::NV(Theme::Rgb::AMBER), pressed ? 0.32f : 0.22f)
                            : rec    ? Theme::Mix(face, Theme::NV(Theme::Rgb::RED),   pressed ? 0.38f : 0.28f)
                            :          (pressed ? Theme::NV(Theme::Rgb::BORDER) : face);
                HBRUSH hbg = CreateSolidBrush(bg);
                FillRect(hdc, &r, hbg);
                DeleteObject(hbg);

                // Border
                COLORREF borderCol = (paused || flushing) ? Theme::NV(Theme::Rgb::AMBER)
                                   : rec    ? Theme::NV(Theme::Rgb::RED)
                                   :          Theme::NV(Theme::Rgb::ACCENT);
                // The word in primary text at rest, so it is the brightest
                // thing on the button by day and by night.
                const COLORREF labelCol = (paused || rec || flushing) ? borderCol
                                                          : Theme::NV(Theme::Rgb::TEXT);
                HPEN pen = CreatePen(PS_SOLID, 2, borderCol);
                HPEN oldPen = (HPEN)SelectObject(hdc, pen);
                HBRUSH oldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
                Rectangle(hdc, r.left, r.top, r.right, r.bottom);
                SelectObject(hdc, oldPen);
                SelectObject(hdc, oldBr);
                DeleteObject(pen);

                // Phase 96.4. OVERLAY rather than RAISED: this is the
                // one control on the panel whose state a tired person
                // must read without looking for it, and depth is the
                // axis that says so without borrowing a colour.
                Theme::RaiseInRect(hdc, r, Theme::Rgb::PANEL,
                                   Theme::Elev::OVERLAY);

                // Label
                HFONT f = CreateFontW(-Theme::Type::STRONG, 0, 0, 0, FW_BOLD,
                    FALSE, FALSE, FALSE,
                    ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Barlow Condensed");
                HFONT oldf = f ? (HFONT)SelectObject(hdc, f) : nullptr;
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, labelCol);
                const wchar_t* label = flushing      ? L"FLUSHING TO DISK"
                                     : paused        ? L"\u23F8  PAUSED"
                                     : rec           ? L"\u25A0  STOP RECORDING"
                                     :                 L"\u25BA  RECORD";
                DrawTextW(hdc, label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                if (oldf) SelectObject(hdc, oldf);
                if (f)    DeleteObject(f);
                Theme::FocusRing(hdc, r, dis->itemState);   // 132.6
                return TRUE;
            }

            // ── Phase 119.4: every other button ────────────────
            //
            // A stock button paints COLOR_BTNFACE whatever it is told,
            // which is the white block on a black panel, and the one
            // thing night vision could not reach. Pressed and disabled
            // read from fill and text weight, so both survive it.
            if (dis->CtlType == ODT_BUTTON) {
                // Phase 132.3b: the face lives in FlatButton.h, shared
                // with the GoTo window.
                // The open tab, and the DEW tab's mode each heater is in,
                // carry the accent bar.
                DrawFlatButton(dis, (int)dis->CtlID == kTabFirstId + self->m_tab ||
                                    self->DewModeActive((int)dis->CtlID));
                return TRUE;
            }
            break;
        }
        case WM_CTLCOLORSTATIC: {
            HDC  hdc  = (HDC)wParam;
            HWND ctrl = (HWND)lParam;

            auto it = self->m_ctrlSection.find(ctrl);
            bool isHeader = self->m_sectionHeaders.count(ctrl) > 0 ||
                            (it != self->m_ctrlSection.end() &&
                             it->second == Section::Header);

            if (isHeader) {
                // Phase 132.3: a header is a legend, so dim, not signal.
                SetBkMode(hdc, OPAQUE);
                SetBkColor(hdc, Theme::NV(Theme::Rgb::PANEL));
                SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT_DIM));
                HBRUSH hHdrBg = Theme::Brush(Theme::Rgb::PANEL);
                return (LRESULT)hHdrBg;
            }

            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, Theme::NV(Theme::Rgb::DEEP));  // --bg-deep

            // Focuser position — big Space Mono amber
            if (ctrl == self->m_lblFocusPos) {
                static HFONT hBigFont = CreateFontW(
                    -22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                    ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Space Mono");
                if (hBigFont) SelectObject(hdc, hBigFont);
                SetBkColor(hdc, Theme::NV(Theme::Rgb::DEEP));
                SetBkMode(hdc, OPAQUE);
                // Phase 132.3: a readout, so primary text. Amber was the
                // focuser's decorative colour; it now means caution only.
                SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT));
                HWND hw = self->m_lblFocusPos;
                RECT r; GetClientRect(hw, &r);
                SetWindowLongPtr(hw, GWL_STYLE,
                    GetWindowLongPtr(hw, GWL_STYLE) & ~SS_RIGHT | SS_CENTER);
                HBRUSH hFocBg = Theme::Brush(Theme::Rgb::DEEP);
                return (LRESULT)hFocBg;
            }

            if (ctrl == self->m_lblMountConnected) {
                // Green when connected, dim otherwise
                bool connected = self->m_mount && self->m_mount->IsConnected();
                SetTextColor(hdc, connected ? Theme::NV(Theme::Rgb::ACCENT3) : Theme::NV(Theme::Rgb::TEXT_DIM));
                HBRUSH hConBg = Theme::Brush(Theme::Rgb::DEEP);
                return (LRESULT)hConBg;
            }
            if (ctrl == self->m_lblMountControl && self->m_planetLock) {
                SetTextColor(hdc, Theme::NV(Theme::Rgb::GREEN));  // 132.3: tracking is live
            } else if (ctrl == self->m_lblSkyMapLock) {
                // Bright green when locked, dim when empty
                SetTextColor(hdc, self->m_skyMapLocked
                    ? Theme::NV(Theme::Rgb::ACCENT3)    // --green
                    : Theme::NV(Theme::Rgb::TEXT_DIM)); // --dim
                HBRUSH hLockBg = Theme::Brush(Theme::Rgb::DEEP);
                return (LRESULT)hLockBg;
            } else if (ctrl == self->m_lblSkyMapTarget) {
                // Target name in cyan beneath PLANET LOCK
                SetTextColor(hdc, self->m_skyMapLocked
                    ? Theme::NV(Theme::Rgb::ACCENT)     // --cyan
                    : Theme::NV(Theme::Rgb::TEXT_DIM)); // --dim
                HBRUSH hTgtBg = Theme::Brush(Theme::Rgb::DEEP);
                return (LRESULT)hTgtBg;
            } else if (it != self->m_ctrlSection.end()) {
                // Phase 132.3: a section's labels no longer wear its
                // colour. Camera cyan, focuser amber and mount green were
                // decoration, and they spent the colours that now mean
                // signal, caution and live.
                SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT_DIM));
            } else {
                SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT_DIM));  // --dim
            }
            HBRUSH hPanelBg = Theme::Brush(Theme::Rgb::DEEP);
            return (LRESULT)hPanelBg;
        }
        // ── Elite Raduk buttons ────────────────────────────────
        case WM_CTLCOLORBTN: {
            HDC hdc  = (HDC)wParam;
            HWND btn = (HWND)lParam;
            // Radio buttons and checkboxes need TRANSPARENT so the glyph
            // background matches the panel, not a solid box
            LONG style = GetWindowLongW(btn, GWL_STYLE) & 0x0F;
            bool isCheck = (style == BS_AUTOCHECKBOX || style == BS_CHECKBOX ||
                            style == BS_AUTORADIOBUTTON || style == BS_RADIOBUTTON);
            if (isCheck) {
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT_DIM));  // --dim
                HBRUSH hCheckBg = Theme::Brush(Theme::Rgb::DEEP);
                return (LRESULT)hCheckBg;
            }
            // Plain push buttons
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc,   Theme::NV(Theme::Rgb::PANEL));
            SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT_DIM));
            HBRUSH hBtnBg = Theme::Brush(Theme::Rgb::PANEL);
            return (LRESULT)hBtnBg;
        }
        // ── Edit boxes ─────────────────────────────────────────
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wParam;
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc,   Theme::NV(Theme::Rgb::BG_VOID));
            SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT));
            HBRUSH hEditBg = Theme::Brush(Theme::Rgb::BG_VOID);
            return (LRESULT)hEditBg;
        }
        // ── Combo dropdown ─────────────────────────────────────
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = (HDC)wParam;
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc,   Theme::NV(Theme::Rgb::PANEL));
            SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT));
            HBRUSH hListBg = Theme::Brush(Theme::Rgb::PANEL);
            return (LRESULT)hListBg;
        }
        // ── Scrollbar / slider track ───────────────────────────
        case WM_CTLCOLORSCROLLBAR: {
            // Trackbar (slider) background — deep navy-black track
            HDC hdc = (HDC)wParam;
            SetBkColor(hdc, Theme::NV(Theme::Rgb::BG_VOID));
            HBRUSH hScrBg = Theme::Brush(Theme::Rgb::BORDER);
            return (LRESULT)hScrBg;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT cr; GetClientRect(hwnd, &cr);
            // Fill the area below the controls, and nothing else.
            //
            // This used to clip to that region and then call PaintAll,
            // which drew the STATUS strip there. Status has its own
            // window now, so all that is left is painting the empty
            // space the owning colour -- without which the parent shows
            // whatever was last there, including controls that a
            // collapse has since destroyed.
            if (self->m_contentBottom > 0) {
                const int top = self->m_contentBottom - self->m_scrollY;
                if (top < cr.bottom) {
                    RECT below = { 0, (top > 0 ? top : 0), cr.right, cr.bottom };
                    HBRUSH bg = Theme::Brush(Theme::Rgb::BG_VOID);
                    FillRect(hdc, &below, bg);
                }
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_APP + 41:
            // Posted, because a tab's click arrives inside the button
            // this rebuild would destroy.
            if (self) self->SetTab((int)wParam);
            return 0;
        case WM_COMMAND:
            if (self) {
                const int cid = LOWORD(wParam);
                if (cid >= kTabFirstId && cid < kTabFirstId + kTabCount) {
                    PostMessageW(hwnd, WM_APP + 41, cid - kTabFirstId, 0);
                    return 0;
                }
                if (cid >= ID_TB_FIRST && cid <= ID_TB_LAST) {
                    if (self->m_stripCommand) self->m_stripCommand(cid);
                    return 0;
                }
            }
            if (self->HandleCommand(wParam, lParam)) return 0;
            break;
        case WM_HSCROLL:
            if (self->HandleScroll(wParam, lParam)) return 0;
            break;
        case WM_HELP:   // phase 181.1: F1 opens the Help where the showing tip points
            if (self && self->m_onHelp)
                self->m_onHelp(self->m_tips.ShowingSection("Control Panel Sections"));
            return TRUE;
        case WM_NOTIFY: {
            auto* nh = reinterpret_cast<NMHDR*>(lParam);
            if (self) { LRESULT r; if (self->m_tips.HandleNotify(lParam, r)) return r; }
            if (nh && nh->code == NM_CUSTOMDRAW && Theme::IsSlider(nh->hwndFrom))
                return Theme::DrawSlider(reinterpret_cast<NMCUSTOMDRAW*>(lParam));
            break;
        }
        case WM_CLOSE:
            // Phase 100: the two docking writes here are gone with the
            // rest of it. The panel is a child window and cannot be
            // undocked; closing it has always just meant re-showing it.
            ShowWindow(hwnd, SW_SHOW);
            return 0;
        case WM_ERASEBKGND: {
            HDC hdc = (HDC)wParam;
            RECT cr; GetClientRect(hwnd, &cr);
            HBRUSH hBg = Theme::Brush(Theme::Rgb::DEEP);  // --bg-deep
            // WS_CLIPCHILDREN on the panel excludes child control rects from
            // this fill, so FillRect over the whole client is safe and won't
            // flash controls. Previously we only filled below m_contentBottom
            // which left ghost images of controls when the panel was resized.
            FillRect(hdc, &cr, hBg);
            return 1;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ── Create ────────────────────────────────────────────────────

bool ControlPanel::Create(HWND mainHwnd,
                           raduk::core::ASICamera*    camera,
                           raduk::core::EAFFocuser*   focuser,
                           raduk::core::IMount*       mount) {
    m_mainHwnd = mainHwnd;
    m_camera   = camera;
    m_focuser  = focuser;
    m_mount    = mount;


    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = PanelWndProc;
    wc.hInstance     = GetModuleHandle(nullptr);
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(Theme::NV(Theme::Rgb::DEEP));
    wc.lpszClassName = PANEL_CLASS_NAME;
    if (!RegisterClassExW(&wc)) {
        DWORD err = GetLastError();
        if (err != ERROR_CLASS_ALREADY_EXISTS) {
            printf("[ControlPanel] RegisterClassEx failed: %lu\n", err);
            return false;
        }
    }

    INITCOMMONCONTROLSEX icex = { sizeof(icex), ICC_BAR_CLASSES };
    InitCommonControlsEx(&icex);

    // Get main window client area to position panel flush right
    RECT mainClient;
    GetClientRect(mainHwnd, &mainClient);
    int mainH = mainClient.bottom;
    int panelX = mainClient.right - PANEL_WIDTH;

    // Create as WS_CHILD — no title bar, no caption, moves with parent automatically
    m_panelHwnd = CreateWindowExW(
        0,
        PANEL_CLASS_NAME, L"",
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_VSCROLL,
        panelX, 0, PANEL_WIDTH, mainH,
        mainHwnd, nullptr, GetModuleHandle(nullptr), this);

    if (!m_panelHwnd) {
        printf("[ControlPanel] CreateWindowExW failed: %lu\n", GetLastError());
        return false;
    }

    // Build all child controls at panel client width
    RebuildControls(PANEL_WIDTH);

    // Draw a 1px separator line on the left edge of the panel

    UpdatePlanetLockUI();

    // Barlow Condensed 11pt — Elite Raduk body font
    HFONT hPanelFont = CreateFontW(
        -12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
        L"Barlow Condensed");
    if (hPanelFont) {
        SendMessage(m_panelHwnd, WM_SETFONT, (WPARAM)hPanelFont, TRUE);
        EnumChildWindows(m_panelHwnd,
            [](HWND child, LPARAM lp) -> BOOL {
                SendMessage(child, WM_SETFONT, (WPARAM)lp, FALSE);
                return TRUE;
            },
            (LPARAM)hPanelFont);
    }

    // Bold Barlow Condensed for section header statics
    HFONT hHdrFont = CreateFontW(
        -12, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
        L"Barlow Condensed");
    if (hHdrFont) {
        for (HWND hdr : m_sectionHeaders) {
            SendMessage(hdr, WM_SETFONT, (WPARAM)hHdrFont, FALSE);
        }
        for (auto& kv : m_ctrlSection) {
            if (kv.second == Section::Header)
                SendMessage(kv.first, WM_SETFONT, (WPARAM)hHdrFont, FALSE);
        }
    }

    // Strip UxTheme from all buttons and edit boxes so they respond
    // to WM_CTLCOLORxxx messages and show our dark background.
    // Without this, themed controls ignore WM_CTLCOLORBTN/EDIT entirely.
    EnumChildWindows(m_panelHwnd,
        [](HWND child, LPARAM) -> BOOL {
            wchar_t cls[32] = {};
            GetClassNameW(child, cls, 32);
            if (wcscmp(cls, L"Button") == 0 ||
                wcscmp(cls, L"Edit")   == 0 ||
                wcscmp(cls, L"ComboBox") == 0)
            {
                SetWindowTheme(child, L"", L"");
            }
            return TRUE;
        },
        0);

    // Phase 181.1: every control's tip, from the Help's "Every control, in
    // one line". tools/help_tips.py --check fails on a key with no tip.
    {
        static const Tooltips::ById kTips[] = {
            {kTabFirstId + 0, "panel.tab_camera"}, {kTabFirstId + 1, "panel.tab_focus"},
            {kTabFirstId + 2, "panel.tab_mount"},  {kTabFirstId + 3, "panel.tab_output"},
            {kTabFirstId + 4, "panel.tab_dew"},
            {ID_TB_RES_FULL, "tb.res_full"}, {ID_TB_RES_1920, "tb.res_1920"},
            {ID_TB_RES_1280, "tb.res_1280"}, {ID_TB_RES_640, "tb.res_640"},
            {ID_TB_RES_480, "tb.res_480"},
            {ID_TB_BIT8, "tb.bit8"}, {ID_TB_BIT16, "tb.bit16"}, {ID_TB_FRAME, "tb.frame"},
            {ID_TB_CENTROID, "tb.centroid"}, {ID_TB_LOCK, "tb.lock"}, {ID_TB_ROI, "tb.roi"},
            {ID_TB_FOLLOW, "tb.follow"}, {ID_TB_DEROT, "tb.derot"},
            {ID_BTN_CAL_DARK, "panel.cal_dark"}, {ID_BTN_CAL_FLAT, "panel.cal_flat"},
            {ID_BTN_CAL_CLEAR, "panel.cal_clear"},
            {ID_SLIDER_BLACK, "panel.black"}, {ID_SLIDER_WHITE, "panel.white"},
            {ID_BTN_ZOOM, "panel.zoom"}, {ID_BTN_FULLSCREEN, "panel.fullscreen"},
            {ID_BTN_RGB_ALIGN, "panel.rgb_align"}, {ID_SLIDER_RGB_MANUAL, "panel.rgb_manual"},
            {ID_BTN_FX, "panel.fx"}, {ID_BTN_NIGHT, "panel.night"}, {ID_BTN_CHANNEL, "panel.channel"},
            {ID_SLIDER_GAIN, "panel.gain"}, {ID_EDIT_GAIN, "panel.gain"},
            {ID_SLIDER_EXP, "panel.exposure"}, {ID_EDIT_EXPOSURE, "panel.exposure"},
            {ID_SLIDER_GAMMA, "panel.gamma"}, {ID_EDIT_GAMMA, "panel.gamma"},
            {ID_SLIDER_USB, "panel.usb"}, {ID_EDIT_USB, "panel.usb"},
            {ID_SLIDER_WBR, "panel.wb_red"}, {ID_EDIT_WBR, "panel.wb_red"},
            {ID_SLIDER_WBB, "panel.wb_blue"}, {ID_EDIT_WBB, "panel.wb_blue"},
            {ID_BTN_AE_AUTO, "panel.ae"},
            {ID_BTN_FOCUS_IN5000, "panel.focus_step"}, {ID_BTN_FOCUS_IN1000, "panel.focus_step"},
            {ID_BTN_FOCUS_IN100, "panel.focus_step"}, {ID_BTN_FOCUS_IN10, "panel.focus_step"},
            {ID_BTN_FOCUS_OUT10, "panel.focus_step"}, {ID_BTN_FOCUS_OUT100, "panel.focus_step"},
            {ID_BTN_FOCUS_OUT1000, "panel.focus_step"}, {ID_BTN_FOCUS_OUT5000, "panel.focus_step"},
            {ID_BTN_FOCUS_STOP, "panel.focus_stop"},
            {ID_EDIT_FOCUS_GOTO, "panel.focus_target"}, {ID_BTN_FOCUS_GOTO, "panel.focus_goto"},
            {ID_BTN_AUTOFOCUS, "panel.autofocus"},
            {ID_BTN_MOUNT_CTRL, "panel.mount_ctrl"}, {ID_BTN_CABLES, "panel.cables"},
            {ID_BTN_RIGSETUP, "panel.rig_setup"}, {ID_BTN_READY, "panel.ready"},
            {ID_BTN_SYNC, "panel.planet_lock"},
            {ID_EDIT_GOTO_TARGET, "panel.goto_target"}, {ID_BTN_GOTO_FIND, "panel.goto"},
            {ID_BTN_SOLVE_SYNC, "panel.solve_sync"},
            {ID_COMBO_PROFILE, "panel.profile"}, {ID_BTN_PROFILE_LOAD, "panel.profile_load"},
            {ID_BTN_PROFILE_SAVE, "panel.profile_save"}, {ID_BTN_PROFILE_EDIT, "panel.profile_edit"},
            {ID_EDIT_FILE_PREFIX, "panel.prefix"}, {ID_BTN_BROWSE_DIR, "panel.browse"},
            {ID_COMBO_FRAME_TYPE, "panel.frame_type"}, {ID_COMBO_CAPTURE_FORMAT, "panel.format"},
            {ID_EDIT_OUTPUT_DIR, "panel.output_dir"},
            {ID_BTN_PLAY, "panel.play"}, {ID_BTN_TO_SER, "panel.to_ser"},
            {ID_COMBO_TIFF_MODE, "panel.tiff_mode"}, {ID_BTN_TAKE_TIFF, "panel.take_tiff"},
            {ID_EDIT_RUN_COUNT, "panel.runs_count"}, {ID_BTN_RUNS_GO, "panel.runs_go"},
            {ID_RADIO_FRAMES, "panel.limit_frames"}, {ID_EDIT_LIMIT_FRAMES, "panel.limit_frames"},
            {ID_RADIO_TIME, "panel.limit_time"}, {ID_EDIT_LIMIT_TIME, "panel.limit_time"},
            {ID_EDIT_GATE_THRESHOLD, "panel.gate_threshold"}, {ID_BTN_GATE_ENABLE, "panel.gate"},
            {ID_BTN_RECORD, "panel.record"},
            // Phase 197.0, drawn 2026-12-23: the USB block's tip.
            {ID_USB_PANEL, "panel.usb_telemetry"},
            // 2026-12-23: the DEW tab.
            {ID_DEW_PANEL, "panel.dew"},
            {ID_DEW_MODE_FIRST + 0, "panel.dew_off"}, {ID_DEW_MODE_FIRST + 3, "panel.dew_off"},
            {ID_DEW_MODE_FIRST + 1, "panel.dew_manual"}, {ID_DEW_MODE_FIRST + 4, "panel.dew_manual"},
            {ID_DEW_MODE_FIRST + 2, "panel.dew_auto"}, {ID_DEW_MODE_FIRST + 5, "panel.dew_auto"},
            {ID_DEW_POWER_1, "panel.dew_power"}, {ID_DEW_POWER_2, "panel.dew_power"},
            {ID_DEW_AGGR_1, "panel.dew_auto_level"}, {ID_DEW_AGGR_2, "panel.dew_auto_level"},
            {ID_DEW_12V, "panel.dew_12v"},
            {ID_STORAGE_PANEL, "panel.storage"},
        };
        m_tips.Create(m_panelHwnd, GetPrivateProfileIntA("Rig", "Tooltips", 1,
                          raduk::core::RigConfig::PublicIniPath().c_str()) != 0);
        m_tips.AddAll(kTips);
    }

    ShowWindow(m_panelHwnd, SW_SHOW);
    return true;
}

// ── Dock / Undock ──────────────────────────────────────────────
// Panel is now a WS_CHILD — it always moves and resizes with the main window.
// SnapToMainWindow repositions/resizes it to fill the right side of the client area.

void ControlPanel::SnapToMainWindow() {
    if (!m_panelHwnd || !m_mainHwnd) return;
    RECT r; GetClientRect(m_mainHwnd, &r);
    int mainH = r.bottom;
    int panelX = r.right - PANEL_WIDTH;
    SetWindowPos(m_panelHwnd, nullptr,
        panelX, 0, PANEL_WIDTH, mainH,
        SWP_NOZORDER | SWP_NOACTIVATE);

    // Refresh scroll range now that panel height may have changed
    if (m_contentBottom > 0) ResyncScroll(m_contentBottom + 8, mainH);
}

// 2026-12-12 (REPORT 20261212_052859): a new range or page lets Windows
// clamp the bar's position, but the children are moved only by the scroll
// handlers. Set the range, then move the children to wherever the
// position now is, so the panel and its bar agree. See PanelScroll.h.
void ControlPanel::ResyncScroll(int totalH, int pageH) {
    if (!m_panelHwnd || pageH < 1) return;
    SCROLLINFO si = {};
    si.cbSize = sizeof(si);
    si.fMask  = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin   = 0;
    si.nMax   = totalH;
    si.nPage  = (UINT)pageH;
    si.nPos   = ScrollPosAfterResize(m_scrollY, totalH, pageH);
    SetScrollInfo(m_panelHwnd, SB_VERT, &si, TRUE);
    ShowScrollBar(m_panelHwnd, SB_VERT, totalH > pageH);
    const int pos = si.nPos;
    if (pos != m_scrollY) {
        const int delta = m_scrollY - pos;
        m_scrollY = pos;
        ScrollWindowEx(m_panelHwnd, 0, delta, nullptr, nullptr, nullptr, nullptr,
                       SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
    }
}

void ControlPanel::OnMainWindowMoved() { SnapToMainWindow(); }

bool ControlPanel::ScrollToUsb() {
    ShowSection(Section::Usb);
    return ScrollToChild(m_usbPanel);
}

bool ControlPanel::ScrollToStorage() {
    ShowSection(Section::Notes);
    return ScrollToChild(m_storagePanel);
}

bool ControlPanel::ScrollToChild(HWND child) {
    if (!m_panelHwnd || !child) return false;
    RECT r = {};
    GetWindowRect(child, &r);
    MapWindowPoints(nullptr, m_panelHwnd, reinterpret_cast<POINT*>(&r), 2);
    SCROLLINFO si = {};
    si.cbSize = sizeof(si);
    si.fMask  = SIF_ALL;
    GetScrollInfo(m_panelHwnd, SB_VERT, &si);
    const int maxPos = (std::max)(0, si.nMax - (int)si.nPage + 1);
    const int pos = (std::max)(0, (std::min)(maxPos, m_scrollY + (int)r.top - 40));
    if (pos == m_scrollY) return true;
    si.fMask = SIF_POS;
    si.nPos  = pos;
    SetScrollInfo(m_panelHwnd, SB_VERT, &si, TRUE);
    const int delta = m_scrollY - pos;
    m_scrollY = pos;
    ScrollWindowEx(m_panelHwnd, 0, delta, nullptr, nullptr, nullptr, nullptr,
                   SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
    return true;
}

// ── Phase 100: docking is gone ─────────────────────────────────
//
// The owner's call, after phase 99's sweep found the whole feature
// unreachable. It was not an accident and the code said so:
// ToggleDock() was an empty body commented "a no-op kept for API
// compatibility. The UNDOCK PANEL button is hidden in the new layout."
//
// So docking was deliberately retired when the panel became a child
// window, and the scaffolding was kept on purpose -- for an API that
// nothing ever called. What survived was a button never created, a
// WM_COMMAND case that could not fire, a label setter writing to a
// null handle, an IsDocked() with no callers, and a callback wired in
// main.cpp to an empty lambda.
//
// Compatibility with no caller is not compatibility. All of it is
// removed rather than left looking like a feature.

// ── Label updates ──────────────────────────────────────────────

void ControlPanel::SetZoomLabel(const wchar_t* label) {
    if (m_btnZoom) {
        wchar_t buf[32]; swprintf(buf, 32, L"ZOOM: %s", label);
        SetWindowTextW(m_btnZoom, buf);
    }
}


void ControlPanel::SetProfileNames(const std::vector<std::string>& names) {
    m_cachedProfileNames = names;   // cache for rebuild
    if (!m_comboProfile) return;
    SendMessageA(m_comboProfile, CB_RESETCONTENT, 0, 0);
    for (const auto& n : names)
        SendMessageA(m_comboProfile, CB_ADDSTRING, 0, (LPARAM)n.c_str());
    SendMessage(m_comboProfile, CB_SETCURSEL, 0, 0);
}

void ControlPanel::SetActiveProfile(int index) {
    m_cachedProfileIndex = index;   // cache for rebuild
    if (m_comboProfile)
        SendMessage(m_comboProfile, CB_SETCURSEL, (WPARAM)index, 0);
}

// ── Emergency stop ─────────────────────────────────────────────

void ControlPanel::EmergencyStop() {
    printf("[SAFETY] EMERGENCY STOP\n");
    if (m_mount && m_mount->IsConnected()) {
        m_mount->StopAll();   // cancels a hand-control GoTo too
    }
    if (m_focuser && m_focuser->IsOpen()) m_focuser->Stop();
    m_jogHeld = false; m_activeJogAxis = -1; ReleaseCapture();
    // Release RC control back to CPWI on emergency stop
    if (m_rcInControl) SetRCControl(false);
}


// ── WM_COMMAND ─────────────────────────────────────────────────

bool ControlPanel::HandleCommand(WPARAM wParam, LPARAM lParam) {
    int id         = LOWORD(wParam);
    int notifyCode = HIWORD(wParam);

    if (id == ID_COMBO_PROFILE && notifyCode == CBN_SELCHANGE) return true;
    if (notifyCode == BN_CLICKED && HandleDewCommand(id)) return true;   // 2026-12-23

    if (id == ID_COMBO_CAPTURE_FORMAT && notifyCode == CBN_SELCHANGE) {
        {
            const LRESULT sel = SendMessage(m_comboCaptureFormat, CB_GETCURSEL, 0, 0);
            m_ui.captureFormat = (sel >= 0 && sel <= 2) ? (int)sel : 0;
        }
        if (m_onCaptureFormat) m_onCaptureFormat(m_ui.captureFormat);
        return true;
    }

    if (id == ID_COMBO_TIFF_MODE && notifyCode == CBN_SELCHANGE) {   // phase 148
        const LRESULT sel = SendMessage(m_comboTiffMode, CB_GETCURSEL, 0, 0);
        m_ui.tiffMode = sel == 1 ? 1 : 0;
        if (m_onTiffMode) m_onTiffMode(m_ui.tiffMode);
        return true;
    }

    // ── Phase 98: a typed exposure ─────────────────────────────
    //
    // This must come BEFORE the BN_CLICKED bail below, which is why
    // the camera section never had a numeric entry: every edit box on
    // this panel is read on demand by whatever needs it, and an
    // exposure has no such moment -- nothing ever asks "what is in the
    // box", so it had to announce itself.
    //
    // Committed when focus leaves, which covers clicking away and
    // Tab. Enter is handled by the subclass in MakeExposureEdit,
    // because typing a number and pressing Enter is the interaction
    // this box exists for and Win32 does not deliver it here.
    if (notifyCode == EN_KILLFOCUS &&
        (id == ID_EDIT_EXPOSURE || id == ID_EDIT_GAIN || id == ID_EDIT_GAMMA ||
         id == ID_EDIT_WBR || id == ID_EDIT_WBB || id == ID_EDIT_USB)) {
        CommitTypedField((HWND)lParam);
        return true;
    }

    if (notifyCode != BN_CLICKED) return false;

    switch (id) {
        case ID_BTN_ZOOM:        if (m_onZoomCycle)        m_onZoomCycle();        return true;
        case ID_BTN_FULLSCREEN:  if (m_onFullscreenToggle) m_onFullscreenToggle(); return true;
        case ID_BTN_RGB_ALIGN:   if (m_onRGBAlign)  m_onRGBAlign();  return true;
        case ID_BTN_FX:          if (m_onFXCycle)       m_onFXCycle();       return true;
        case ID_BTN_NIGHT:       if (m_onNightVision)   m_onNightVision();   return true;
        case ID_BTN_CAL_DARK:    if (m_onCalDark)       m_onCalDark();       return true;
        case ID_BTN_CAL_FLAT:    if (m_onCalFlat)       m_onCalFlat();       return true;
        case ID_BTN_CAL_CLEAR:   if (m_onCalClear)      m_onCalClear();      return true;
        case ID_BTN_CHANNEL:     if (m_onChannelCycle)  m_onChannelCycle();  return true;

        case ID_BTN_RECORD:
            if (m_onRecordStart) m_onRecordStart();
            return true;

        case ID_BTN_RUNS_GO:
            if (m_onRunsGo) m_onRunsGo(GetRunCount());
            return true;
        case ID_BTN_TO_SER:
            if (m_onToSer) m_onToSer();
            return true;
        case ID_BTN_TAKE_TIFF:   // phase 148
            if (m_takeTiffEnabled && m_onTakeTiff) m_onTakeTiff();
            return true;

        case ID_BTN_PLAY:
            if (m_onPlay) m_onPlay();
            return true;

        case ID_BTN_BROWSE_DIR: {
            wchar_t path[MAX_PATH] = {};
            if (m_editOutputDir) GetWindowTextW(m_editOutputDir, path, MAX_PATH);
            BROWSEINFOW bi = {};
            bi.hwndOwner = m_panelHwnd;
            bi.lpszTitle = L"Select output directory for captures:";
            bi.ulFlags   = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_USENEWUI;
            bi.lParam    = (LPARAM)path;
            bi.lpfn      = [](HWND hwnd, UINT msg2, LPARAM, LPARAM data) -> int {
                if (msg2 == BFFM_INITIALIZED && data)
                    SendMessage(hwnd, BFFM_SETSELECTION, TRUE, data);
                return 0;
            };
            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                wchar_t chosen[MAX_PATH] = {};
                if (SHGetPathFromIDListW(pidl, chosen) && m_editOutputDir)
                    SetWindowTextW(m_editOutputDir, chosen);
                CoTaskMemFree(pidl);
            }
            return true;
        }

        case ID_BTN_PROFILE_LOAD: {
            if (m_onProfileLoad && m_comboProfile) {
                int idx = (int)SendMessage(m_comboProfile, CB_GETCURSEL, 0, 0);
                if (idx != CB_ERR) { m_cachedProfileIndex = idx; m_onProfileLoad(idx); }
            }
            return true;
        }
        case ID_BTN_PROFILE_SAVE: {
            if (m_onProfileSave && m_comboProfile) {
                int idx = (int)SendMessage(m_comboProfile, CB_GETCURSEL, 0, 0);
                if (idx != CB_ERR) { m_cachedProfileIndex = idx; m_onProfileSave(idx); }
            }
            return true;
        }
        case ID_BTN_PROFILE_EDIT: {
            if (m_onProfileEdit && m_comboProfile) {
                int idx = (int)SendMessage(m_comboProfile, CB_GETCURSEL, 0, 0);
                if (idx != CB_ERR) { m_cachedProfileIndex = idx; m_onProfileEdit(idx); }
            }
            return true;
        }

        case ID_BTN_FOCUS_STOP:
            if (m_focuser && m_focuser->IsOpen()) m_focuser->Stop();
            return true;
        case ID_BTN_FOCUS_IN5000:  FocusStep(-5000); return true;
        case ID_BTN_FOCUS_IN1000:  FocusStep(-1000); return true;
        case ID_BTN_FOCUS_OUT1000: FocusStep(1000);  return true;
        case ID_BTN_FOCUS_OUT5000: FocusStep(5000);  return true;
        case ID_BTN_FOCUS_IN100:   FocusStep(-100);  return true;
        case ID_BTN_FOCUS_IN10:    FocusStep(-10);   return true;
        case ID_BTN_FOCUS_OUT10:   FocusStep(10);    return true;
        case ID_BTN_FOCUS_OUT100:  FocusStep(100);   return true;
        case ID_BTN_FOCUS_GOTO: {
            if (m_focuser && m_editFocusGoto) {
                wchar_t buf[32] = {};
                GetWindowTextW(m_editFocusGoto, buf, 32);
                if (!buf[0]) {   // 2026-11-24: never a GO TO to 0 from an empty box
                    SetFocusLast(L"Last: GO TO needs a position typed in MOVE TO");
                    return true;
                }
                int pos = _wtoi(buf);
                int gotoFrom = -1;
                if (!m_focuser->TryGetPosition(gotoFrom)) gotoFrom = -1;
                pos = (pos < 0) ? 0 : (pos > 600000) ? 600000 : pos;
                // Phase 161.0a: past the travel guard, GO TO asks for a
                // second press and then makes the move.
                if (m_focuser->MoveTo(pos)) {
                    SetFocusLast(raduk::core::FocusGotoLine(pos, gotoFrom, true, ""));
                    FocusMoveSaid(true);
                } else if (m_focuser->LastRefusalKind() == raduk::core::MoveRefusal::Untrusted &&
                           m_trustPrompt && m_trustPrompt()) {
                    // Phase 157.0e: asked and answered; now the number means something.
                    FocusMoveSaid(m_focuser->MoveTo(pos));
                } else if (m_focuser->LastRefusalKind() == raduk::core::MoveRefusal::TooFar) {
                    if (m_farFocusMove.Confirmed(pos, (double)GetTickCount64() / 1000.0)) {
                        FocusMoveSaid(m_focuser->MoveToFar(pos));
                    } else {
                        SetAutofocusStatus((L"Focuser: " + raduk::core::ToWide(m_focuser->LastRefusal()) +
                                            L". Press GO TO again within 5 s to move anyway").c_str());
                    }
                } else {
                    SetFocusLast(raduk::core::FocusGotoLine(pos, gotoFrom, false, m_focuser->LastRefusal()));
                    FocusMoveSaid(false);
                }
            }
            return true;
        }

        case ID_BTN_AUTOFOCUS:
            // Phase 161.3: Ctrl+click starts CALIBRATE FOCUS instead of a
            // sweep (from a position already in focus). A running sweep
            // or calibration is aborted by a plain click, as before.
            if (!m_afRunning && (GetKeyState(VK_CONTROL) & 0x8000) && m_onCalibrateFocus) {
                m_onCalibrateFocus();
                return true;
            }
            // Phase 198.5: Shift+click focuses from far out (an HFD walk,
            // then REFINE), for a planet the focuser is a long way from.
            if (!m_afRunning && (GetKeyState(VK_SHIFT) & 0x8000) && m_onFocusFromFar) {
                m_onFocusFromFar();
                return true;
            }
            if (m_onAutofocus) m_onAutofocus(!m_afRunning);
            return true;

        case ID_BTN_AE_AUTO:
            // Cycle: off -> advisory -> auto -> off
            {
                int next = (m_aeState + 1) % 3;
                SetAEState(next);
                if (m_onAEToggle) m_onAEToggle(next > 0, next == 2);
            }
            return true;

        case ID_BTN_CABLES:
            if (m_onCablesDressed) m_onCablesDressed();
            return true;

        case ID_BTN_RIGSETUP:
            if (m_onRigSetup) m_onRigSetup();
            return true;

        case ID_BTN_READY:
            if (m_onReadinessCheck) m_onReadinessCheck();
            return true;

        case ID_BTN_MOUNT_CTRL:
            // Show and reposition floating mount controller to default position
            if (m_onMountCtrl) m_onMountCtrl();
            return true;

        // NOTE: these four buttons are never actually created - see
        // UpdateJogRateButtons, whose table skips null handles - so these
        // cases are unreachable today and the rate UI lives only in the
        // floating Mount Controller. That is precisely why the arrow keys
        // were stuck: they read m_jogRate, and nothing could change it.
        // SetJogRate below is the live path, called from the sync wiring.
        // Notify, so the floating Mount Controller follows. Until v1.2.0
        // the two panels each owned a SEPARATE m_jogRate, both starting at
        // 9: picking FINE on one left the other - and the ARROW KEYS, which
        // read this one - still slewing at 9. The button highlighted, so it
        // looked applied and was not.
        case ID_BTN_RATE_9: SetJogRate(9); if (m_onJogRateChange) m_onJogRateChange(9); return true;
        case ID_BTN_RATE_8: SetJogRate(8); if (m_onJogRateChange) m_onJogRateChange(8); return true;
        case ID_BTN_RATE_7: SetJogRate(7); if (m_onJogRateChange) m_onJogRateChange(7); return true;
        case ID_BTN_RATE_5: SetJogRate(5); if (m_onJogRateChange) m_onJogRateChange(5); return true;

        case ID_BTN_MOUNT_STOP:
            if (m_mount && m_mount->IsConnected()) {
                m_mount->StopAll();   // cancels a hand-control GoTo too
                m_jogHeld = false; m_activeJogAxis = -1; ReleaseCapture();
            }
            // Also disengage planet lock on emergency stop.
            //
            // Phase 102: this cleared the UI flag and told nobody, so
            // the tracker kept guiding after an emergency stop while
            // the button read off -- the stop stopped the slew and left
            // the thing that was issuing corrections running. Ask for
            // the disengage; the owner confirms it through
            // SetPlanetLockState like any other transition.
            if (m_planetLock) {
                // Clear locally AND ask, in that order. An emergency
                // stop must disengage whether or not anyone is
                // listening, so the local clear is not conditional on
                // the callback being set.
                m_planetLock = false;
                UpdatePlanetLockUI();
                if (m_onPlanetLock) m_onPlanetLock(false);
            }
            return true;

        case ID_BTN_SYNC: {
            // Phase 102. This used to flip m_planetLock and repaint
            // before telling anyone, and nothing was listening: the
            // callback was never set. So the button showed PLANET LOCK
            // ACTIVE with nothing locked, which is worse than a button
            // that does nothing -- it reports a state the app is not in.
            //
            // The press is a request now. The owner of the tracker
            // answers with SetPlanetLockState, so the button can only
            // say ACTIVE once something actually acquired.
            const bool want = !m_planetLock;
            printf("[ControlPanel] Planet lock requested: %s\n",
                   want ? "ON" : "OFF");
            if (m_onPlanetLock) m_onPlanetLock(want);
            return true;
        }

        case ID_BTN_TRACKING: {
            // Toggle tracking on/off
            if (m_mount && m_mount->IsConnected()) {
                // 2026-11-21: unknown asks for ON (core/TrackingConfirm.h).
                auto mode = m_mount->GetTrackingMode();
                const int want = raduk::core::ToggleTarget(
                    m_mount->TrackingModeKnown(), (int)mode,
                    (int)raduk::core::IMount::TrackingMode::ALT_AZ);
                m_mount->SetTrackingMode((raduk::core::IMount::TrackingMode)want);
                // Button text updates on next UpdateReadouts tick
            }
            return true;
        }

        case ID_BTN_PARK: {
            // Park the mount — slew to home position and stop tracking
            if (m_mount && m_mount->IsConnected()) {
                printf("[ControlPanel] Park requested\n");
                m_mount->SetTrackingMode(raduk::core::IMount::TrackingMode::OFF);
                // NexStar doesn't have a formal park command via our protocol;
                // stopping tracking is the closest equivalent.
                // Full park (slew to Az=0, Alt=0) can be added to IMount later.
                if (m_lblGoToStatus)
                    SetWindowTextW(m_lblGoToStatus, L"Tracking stopped (Park)");
            }
            return true;
        }
        case ID_BTN_GOTO_FIND: {
            if (m_editGoToTarget && m_onGoTo) {
                wchar_t buf[64] = {};
                GetWindowTextW(m_editGoToTarget, buf, 64);
                // Convert to narrow string for ephemeris lookup
                char narrow[64] = {};
                WideCharToMultiByte(CP_ACP, 0, buf, -1, narrow, 64, nullptr, nullptr);
                if (narrow[0]) {
                    SetGoToStatus(L"Slewing...");
                    m_onGoTo(std::string(narrow));
                }
            }
            return true;
        }
        case ID_BTN_SOLVE_SYNC: {
            if (m_onSolveSync) {
                SetGoToStatus(L"Plate solving...");
                m_onSolveSync();
            }
            return true;
        }
    }
    return false;
}

// ── Exposure, written the same way everywhere ──────────────────
//
// Phase 98. Four places formatted this with their own ladder of
// thresholds and they had already drifted apart once: the startup
// label used hundredths of a millisecond while the move handler used
// microseconds, so the same slider position read one way until it was
// touched and ten times differently afterwards. One function now.
void ControlPanel::FormatExposure(wchar_t* buf, size_t n, double ms) {
    if (!buf || n == 0) return;
    if      (ms < 1.0)    swprintf(buf, n, L"%.3f", ms);
    else if (ms < 10.0)   swprintf(buf, n, L"%.2f", ms);
    else if (ms < 1000.0) swprintf(buf, n, L"%.1f", ms);
    else                  swprintf(buf, n, L"%.0f", ms);
}

// ── Phase 112: which box belongs to which slider ───────────────

HWND ControlPanel::SliderFor(HWND edit) const {
    if (!edit) return nullptr;
    if (edit == m_editExposure) return m_sliderExposure;
    if (edit == m_editGain)     return m_sliderGain;
    if (edit == m_editGamma)    return m_sliderGamma;
    if (edit == m_editWBR)      return m_sliderWBR;
    if (edit == m_editWBB)      return m_sliderWBB;
    if (edit == m_editUSB)      return m_sliderUSB;
    return nullptr;
}

HWND ControlPanel::EditFor(HWND slider) const {
    if (!slider) return nullptr;
    if (slider == m_sliderExposure) return m_editExposure;
    if (slider == m_sliderGain)     return m_editGain;
    if (slider == m_sliderGamma)    return m_editGamma;
    if (slider == m_sliderWBR)      return m_editWBR;
    if (slider == m_sliderWBB)      return m_editWBB;
    if (slider == m_sliderUSB)      return m_editUSB;
    return nullptr;
}

// The camera write for a slider position, shared by a drag and a typed
// value so the two cannot reach different setters. Exposure is not
// here: its position is a log step and it has its own write.
void ControlPanel::ApplyToCamera(HWND slider, int pos) {
    if (!m_camera) return;
    if (slider == m_sliderGain)  m_camera->SetGain(pos);
    if (slider == m_sliderGamma) m_camera->SetGamma(pos);
    if (slider == m_sliderUSB)   m_camera->SetUSBBandwidth(pos);
    if (slider == m_sliderWBR)
        m_camera->SetWhiteBalance(
            pos, (int)SendMessage(m_sliderWBB, TBM_GETPOS, 0, 0));
    if (slider == m_sliderWBB)
        m_camera->SetWhiteBalance(
            (int)SendMessage(m_sliderWBR, TBM_GETPOS, 0, 0), pos);
}

// Puts the slider's value back in the box, for a value that does not
// parse, so a box can never be left showing something the camera is
// not doing.
void ControlPanel::ShowFieldFromSlider(HWND edit) {
    HWND slider = SliderFor(edit);
    if (!slider) return;
    const int pos = (int)SendMessage(slider, TBM_GETPOS, 0, 0);
    wchar_t buf[32];
    if (edit == m_editExposure)
        FormatExposure(buf, 32, raduk::core::ExposureUsAt(pos) / 1000.0);
    else
        swprintf(buf, 32, L"%d", pos);
    SetWindowTextW(edit, buf);
}

// ── Typed values ───────────────────────────────────────────────
//
// Phase 98 did this for exposure, in milliseconds, which is what its
// box shows. Clamped rather than rejected: somebody typing 500 into a
// box labelled ms has asked for half a second, and the honest response
// is to give them the 60 ms ceiling and show it, not to silently keep
// the old value. Phase 112 extends the same rule to the other five.
//
// A box the operator has not typed in is not a value. Exposure used to
// commit on every focus loss, so clicking through it wrote its text to
// the camera: a DSO profile's "30000+" clamped to 60 ms, and a box left
// holding the caret while AE ran undid AE on the way out. EM_GETMODIFY
// is the difference, and SetWindowText clears it.
void ControlPanel::CommitTypedField(HWND edit) {
    HWND slider = SliderFor(edit);
    if (!slider) return;
    if (!SendMessage(edit, EM_GETMODIFY, 0, 0)) {
        SyncFromCamera();
        return;
    }

    wchar_t txt[48] = {};
    GetWindowTextW(edit, txt, 48);

    if (edit == m_editExposure) {
        using namespace raduk::core;
        const CameraEntry e = ParseCameraEntry(txt, EXP_MIN_US / 1000.0,
                                               EXP_MAX_US / 1000.0);
        if (!e.parsed) { ShowFieldFromSlider(edit); return; }
        SendMessage(slider, TBM_SETPOS, TRUE,
                    (LPARAM)ExposurePosFor(e.value * 1000.0));
        wchar_t buf[32];
        FormatExposure(buf, 32, e.value);
        SetWindowTextW(edit, buf);
        if (m_camera) m_camera->SetExposure(e.value);
        return;
    }

    const double lo = (double)SendMessage(slider, TBM_GETRANGEMIN, 0, 0);
    const double hi = (double)SendMessage(slider, TBM_GETRANGEMAX, 0, 0);
    const raduk::core::CameraEntry e = raduk::core::ParseCameraEntry(txt, lo, hi);
    if (!e.parsed) { ShowFieldFromSlider(edit); return; }
    const int v = (int)std::lround(e.value);
    SendMessage(slider, TBM_SETPOS, TRUE, (LPARAM)v);
    ShowFieldFromSlider(edit);
    ApplyToCamera(slider, v);
}

// Enter in a plain EDIT does not reach the parent as a notification,
// so the box is subclassed for that one key. Escape puts the camera's
// value back, which is the other half of what anyone expects from a
// field they have just mistyped into.
LRESULT CALLBACK ControlPanel::CameraEditProc(HWND h, UINT msg, WPARAM wp,
                                              LPARAM lp, UINT_PTR,
                                              DWORD_PTR ref) {
    auto* self = reinterpret_cast<ControlPanel*>(ref);
    if (msg == WM_KEYDOWN && self) {
        if (wp == VK_RETURN) { self->CommitTypedField(h); return 0; }
        if (wp == VK_ESCAPE) {
            // Off the box first: SyncFromCamera skips the one with the
            // caret, and ShowFieldFromSlider would lose a '+' mark.
            SendMessage(h, EM_SETMODIFY, FALSE, 0);
            SetFocus(self->m_panelHwnd);
            // Phase 129, found by a scenario: this relied on a later sync
            // to put the camera's value back, and nothing syncs on a timer
            // -- so Escape left the abandoned number showing over the
            // setting actually in force. Now, with the caret gone.
            self->SyncFromCamera();
            return 0;
        }
    }
    // Swallow the matching characters, or the box beeps at each one.
    if (msg == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE)) return 0;
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, CameraEditProc, 1);
    return DefSubclassProc(h, msg, wp, lp);
}

HWND ControlPanel::MakeCameraEdit(int x, int y, int w, int h, int id,
                                  const wchar_t* text) {
    HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text,
        WS_CHILD | WS_VISIBLE | ES_RIGHT | ES_AUTOHSCROLL,
        x, y, w, h, m_panelHwnd,
        (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
    SetWindowTheme(e, L"", L"");
    SetWindowSubclass(e, CameraEditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    Theme::StyleEditFrame(e);   // the sunken edge was system white at night
    TagControl(e, Section::Camera);
    return e;
}

// ── WM_HSCROLL ─────────────────────────────────────────────────

bool ControlPanel::HandleScroll(WPARAM wParam, LPARAM lParam) {
    if (!lParam) return false;
    HWND slider = (HWND)lParam;
    int action  = LOWORD(wParam);
    int pos     = (int)SendMessage(slider, TBM_GETPOS, 0, 0);
    wchar_t buf[32];
    if (HandleDewScroll(slider, action)) return true;   // 2026-12-23

    // ── Phase 98: see it while you drag ────────────────────────
    //
    // commit was TB_ENDTRACK || TB_THUMBPOSITION, so during a drag the
    // label moved and the camera was never written. On the old 141 us
    // per pixel exposure slider that forced guess, release, look,
    // re-grab -- the preview could not be judged until the thumb was
    // let go, which is the single most useful moment to judge it.
    //
    // Committing on every TB_THUMBTRACK instead would be fifty to a
    // hundred USB control transfers a second competing with the frame
    // stream, which on this rig is the bandwidth USBManager exists to
    // protect. So a drag applies at most eight times a second, and
    // always once more on release so the final value is never the
    // throttle's casualty.
    const bool dragging = (action == TB_THUMBTRACK);
    const bool released = (action == TB_ENDTRACK);
    if (dragging)      m_draggingSlider = slider;
    else if (released) m_draggingSlider = nullptr;

    bool commit = released || action == TB_THUMBPOSITION ||
                  action == TB_LINEUP   || action == TB_LINEDOWN ||
                  action == TB_PAGEUP   || action == TB_PAGEDOWN ||
                  action == TB_TOP      || action == TB_BOTTOM;
    if (dragging) {
        const double now = (double)GetTickCount64();
        if (now - m_lastLiveApplyMs >= raduk::core::EXP_LIVE_APPLY_MS) {
            m_lastLiveApplyMs = now;
            commit = true;
        }
    }

    if (slider == m_sliderExposure) {
        // Phase 98: the position is a LOG step now, not microseconds.
        // ExposureScale.h owns the mapping so the panel, the profile
        // loader and the auto-exposure writeback cannot disagree about
        // where a given exposure sits.
        const double ms = raduk::core::ExposureUsAt(pos) / 1000.0;
        FormatExposure(buf, 32, ms);
        if (m_editExposure) SetWindowTextW(m_editExposure, buf);
        if (commit && m_camera) m_camera->SetExposure(ms);
        return true;
    }
    if (slider == m_sliderBlack || slider == m_sliderWhite) {
        // Both are reported together: the stretch is one window, and
        // SetStretch has to be able to keep them apart.
        int b = (int)SendMessage(m_sliderBlack, TBM_GETPOS, 0, 0);
        int wv = (int)SendMessage(m_sliderWhite, TBM_GETPOS, 0, 0);
        m_uiBlack = b; m_uiWhite = wv;
        if (m_onStretch) m_onStretch(b, wv);
        return true;
    }
    if (HWND edit = EditFor(slider)) {
        swprintf(buf, 32, L"%d", pos);
        SetWindowTextW(edit, buf);
        if (commit) ApplyToCamera(slider, pos);
        return true;
    }
    return false;
}

// ── UpdateReadouts ─────────────────────────────────────────────

void ControlPanel::SetJogRate(int r) {
    if (r != 5 && r != 7 && r != 8 && r != 9) return;
    m_jogRate = r;
    UpdateJogRateButtons();
    printf("[ControlPanel] Jog rate = %d\n", r);
}

void ControlPanel::UpdateJogRateButtons() {
    // Visually highlight the active speed button using WM_SETTEXT trick
    // Active button gets a marker prefix, inactive buttons are plain
    // This works with owner-draw or default button styles
    struct { HWND btn; int rate; const wchar_t* label; } btns[] = {
        { m_btnRate9, 9, L"9x"   },
        { m_btnRate8, 8, L"FAST" },
        { m_btnRate7, 7, L"MED"  },
        { m_btnRate5, 5, L"FINE" },
    };
    for (auto& b : btns) {
        if (!b.btn) continue;
        // Active = add chevron prefix; inactive = plain label
        wchar_t lbl[32];
        if (m_jogRate == b.rate)
            swprintf(lbl, 32, L"\u25b6 %s", b.label); // \u25B6 prefix
        else
            swprintf(lbl, 32, L"%s", b.label);
        SetWindowTextW(b.btn, lbl);
    }
}

// ── UpdateSlider ───────────────────────────────────────────────
// Programmatically moves a slider and updates its value label.
// Used by Auto-Exposure assistant to sync panel when it applies changes.
void ControlPanel::UpdateSlider(bool isExposure, int val) {
    HWND slider = isExposure ? m_sliderExposure : m_sliderGain;
    HWND edit   = isExposure ? m_editExposure   : m_editGain;

    // ── Phase 98: do not fight the operator's hand ─────────────
    //
    // This is the auto-exposure writeback, and it was a bare
    // TBM_SETPOS with no check for whether the slider was being
    // dragged. With AE in AUTO every tick -- about every two seconds
    // -- could yank the thumb out from under the cursor mid-drag.
    //
    // Skipping the write is the right answer rather than deferring it:
    // AE recomputes from the camera's own values on the next tick, so
    // the only thing lost is one stale correction, and the operator
    // moving the slider by hand is a better statement of intent than
    // a two-second-old suggestion.
    if (slider && slider == m_draggingSlider) return;

    if (slider) {
        // Exposure positions are LOG steps now; val arrives in
        // microseconds, as it always has.
        const int pos = isExposure
            ? raduk::core::ExposurePosFor((double)val) : val;
        SendMessage(slider, TBM_SETPOS, TRUE, (LPARAM)pos);
    }

    // Not while the box has the caret, for the same reason as the
    // slider: the operator is mid-way through typing a number.
    if (edit && GetFocus() != edit) {
        wchar_t buf[32];
        if (isExposure) FormatExposure(buf, 32, val / 1000.0);
        else            swprintf(buf, 32, L"%d", val);
        SetWindowTextW(edit, buf);
    }
}

void ControlPanel::UpdateReadouts() {
    wchar_t buf[64];
    // EAF — fast I2C, always safe
    if (m_focuser && m_focuser->IsOpen()) {
        int pos = m_focuser->GetPosition();
        swprintf(buf, 64, L"%d", pos);
        SetWindowTextW(m_lblFocusPos, buf);
        // 2026-11-24: the MOVE TO box is no longer kept at the position: a
        // box that looked like the position and was GO TO's target let GO TO
        // send a number nobody had typed. The state line says what it does.
        if (m_lblFocusState)
            SetWindowTextW(m_lblFocusState, (raduk::core::FocusStateLine(
                true, m_focuser->PositionTrusted(), m_focuser->IsMoving()) +
                raduk::core::EafLinkSuffix(m_focLink, m_focBattery)).c_str());   // phase 222
        SetWindowTextW(m_lblFocusTemp, raduk::core::Temp(m_focuser->GetTemperature()).c_str());   // 2026-12-15: the unit in Settings
    }
    // Mount — NexStar returns from cache (instant)
    if (m_mount) {
        bool connected = m_mount->IsConnected();

        // Connected status line
        if (m_lblMountConnected) {
            wchar_t devLine[128];
            if (connected) {
                auto cs = m_mount->ConnectionId();
                std::wstring cid(cs.begin(), cs.end());
                swprintf(devLine, 128, L"\u25CF  Celestron 8SE  %s", cid.c_str());
            } else {
                wcscpy_s(devLine, 128, L"\u25CB  Celestron 8SE  (not connected)");
            }
            SetWindowTextW(m_lblMountConnected, devLine);
            // Force colour repaint — WM_CTLCOLORSTATIC will pick connected=true
            InvalidateRect(m_lblMountConnected, nullptr, TRUE);
        }

        if (connected) {
            // RA / Dec
            double ra = 0, dec = 0;
            if (m_mount->GetRADec(ra, dec)) {
                swprintf(buf, 64, L"%hs", raduk::core::IMount::FormatRA(ra).c_str());
                if (m_lblMountRA) SetWindowTextW(m_lblMountRA, buf);
                swprintf(buf, 64, L"%hs", raduk::core::IMount::FormatDec(dec).c_str());
                if (m_lblMountDec) SetWindowTextW(m_lblMountDec, buf);
            }

            // Az / Alt — fed by the render loop's background GetAltAz poll
            // via SetMountAltAz (Phase 67). Until then azimuth was read from
            // the mount every cycle and thrown away, and these two labels
            // only ever read "--".
            if (m_altAzValid) {
                if (m_lblMountAlt) {
                    swprintf(buf, 64, L"%.1f°", m_altDeg);
                    SetWindowTextW(m_lblMountAlt, buf);
                }
                if (m_lblMountAz) {
                    // Cord wrap rides alongside the azimuth rather than
                    // taking its own row: it is the same quantity over
                    // time, and it stays hidden until it means something
                    // so a fresh session is not cluttered by "+0".
                    if (m_showWrap) {
                        swprintf(buf, 64, L"%.1f°   wrap %+.0f°%s",
                                 m_azDeg, m_wrapDeg,
                                 m_wrapOverLimit ? L"  !" : L"");
                    } else {
                        swprintf(buf, 64, L"%.1f°", m_azDeg);
                    }
                    SetWindowTextW(m_lblMountAz, buf);
                }
            } else {
                if (m_lblMountAz)  SetWindowTextW(m_lblMountAz,  L"--°");
                if (m_lblMountAlt) SetWindowTextW(m_lblMountAlt, L"--°");
            }

            // Phase 201: this row was the hour angle, a placeholder that only
            // ever read "--:--:--". It is the pointing drift now.
            if (m_lblMountHA) SetWindowTextW(m_lblMountHA, m_driftText.c_str());

            // Tracking mode
            auto mode = m_mount->GetTrackingMode();
            swprintf(buf, 64, L"%hs", raduk::core::IMount::TrackingModeName(mode));
            if (m_lblMountTrack) SetWindowTextW(m_lblMountTrack, buf);

            // Update Tracking button label to reflect current state
            if (m_btnTracking) {
                bool tracking = (mode != raduk::core::IMount::TrackingMode::OFF);
                SetWindowTextW(m_btnTracking, tracking ? L"Tracking \u2713" : L"Tracking");
            }
        }
    }
}

// ── UpdateCaptureStatus ────────────────────────────────────────

void ControlPanel::UpdateCaptureStatus(bool recording, uint32_t framesRecorded,
                                        uint32_t framesDropped, double elapsedSec,
                                        uint64_t bufferUsed, uint64_t bufferTotal,
                                        uint32_t limitFrames, double limitTimeSec,
                                        bool limitByFrames,
                                        const std::string& outputDir) {
    if (!m_lblRecStatus) return;
    wchar_t buf[256];

    // Cache values for WM_PAINT bars
    m_paintBufUsed    = bufferUsed;
    m_paintBufTotal   = bufferTotal > 0 ? bufferTotal : 1;
    m_paintRecording  = recording;
    m_paintFrames     = framesRecorded;
    m_paintDrops      = framesDropped;
    m_paintElapsed    = elapsedSec;

    // Keep m_status.recording in sync — WM_DRAWITEM reads this field to colour
    // the owner-drawn RECORD button. UpdateStatus() (the 7-arg readout call)
    // updates m_status on a ~500ms timer, so without this sync the button
    // stays stale on the first click and gets one frame behind from then on.
    m_status.recording = recording;
    SetTakeTiffEnabled(!recording);   // phase 148: any route into a recording

    // Disk space — query once, cache for paint
    {
        std::wstring wdir(outputDir.begin(), outputDir.end());
        ULARGE_INTEGER avail = {}, total = {}, dummy = {};
        if (!wdir.empty() &&
            GetDiskFreeSpaceExW(wdir.c_str(), &avail, &total, &dummy)) {
            m_paintDiskFreeGB  = avail.QuadPart / 1073741824.0;
            m_paintDiskTotalGB = total.QuadPart  / 1073741824.0;
        }
    }

    // The memory buffer. 2026-12-23 (the owner): drawn in the storage
    // picture under NOTES, not as a line under CAPTURE.
    if (bufferTotal > 0) {
        uint64_t free = bufferUsed < bufferTotal ? bufferTotal - bufferUsed : 0;
        swprintf(buf, 256, L"%llu of %llu frame slots in use  (%llu free)",
                 bufferUsed, bufferTotal, free);
        // Phase 210.0: while it fills, how long until the safety stop.
        std::wstring line = buf;
        if (recording) {
            const double now = std::chrono::duration<double>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            line += raduk::core::CacheStopEta(m_cacheStopPct,
                m_cacheWatch.Update(now, bufferUsed, (int)bufferTotal, m_cacheStopPct));
        } else {
            m_cacheWatch.Reset();
        }
        if (line != m_ramText || bufferUsed != m_ramUsed || bufferTotal != m_ramTotal || recording != m_ramRecording) {
            m_ramText = line; m_ramUsed = bufferUsed; m_ramTotal = bufferTotal; m_ramRecording = recording;
            if (m_storagePanel) InvalidateRect(m_storagePanel, nullptr, FALSE);
        }
    }

    if (m_lblDiskSpace) {
        swprintf(buf, 256, L"Disk: %.1f GB free / %.0f GB",
                 m_paintDiskFreeGB, m_paintDiskTotalGB);
        SetWindowTextW(m_lblDiskSpace, buf);
    }

    // ── Recording status, with the time remaining ──────────────
    //
    // Phase 98. Elapsed was already formatted here; what the owner
    // asked for and this did not give is how much LONGER it has to
    // run, which on a frame-limited capture is the number that
    // actually matters -- "1400 / 2000 frames" does not tell a tired
    // person whether to stand there or go and do something else.
    //
    // On a frame limit it is estimated from the rate achieved so far,
    // which is the only honest source: the nominal frame rate is not
    // what a run with drops is delivering. Marked with a '~' because
    // it is an estimate, and withheld entirely until there is enough
    // of a run to estimate from -- a prediction off the first half
    // second is noise with a decimal point.
    if (recording) {
        const int mins = (int)(elapsedSec / 60), secs = (int)(elapsedSec) % 60;
        wchar_t rem[48] = L"";
        if (limitByFrames && limitFrames > 0) {
            if (elapsedSec > 1.0 && framesRecorded > 0) {
                const double rate = framesRecorded / elapsedSec;
                const double left = (limitFrames > framesRecorded)
                    ? (limitFrames - framesRecorded) / (rate > 0.0 ? rate : 1.0)
                    : 0.0;
                swprintf(rem, 48, L"   ~%01d:%02d left",
                         (int)(left / 60), (int)left % 60);
            }
        } else if (limitTimeSec > 0.0) {
            // A time limit needs no estimate: the clock is the limit.
            double left = limitTimeSec - elapsedSec;
            if (left < 0.0) left = 0.0;
            swprintf(rem, 48, L"   %01d:%02d left",
                     (int)(left / 60), (int)left % 60);
        }
        swprintf(buf, 128, L"REC  %02d:%02d%ls", mins, secs, rem);
        SetWindowTextW(m_lblRecStatus, buf);

        if (limitByFrames)
            swprintf(buf, 128, L"%u / %u frames  %u drops", framesRecorded, limitFrames, framesDropped);
        else {
            double rem2 = limitTimeSec - elapsedSec;
            if (rem2 < 0) rem2 = 0;
            swprintf(buf, 128, L"%u frames  %.0fs left  %u drops", framesRecorded, rem2, framesDropped);
        }
        SetWindowTextW(m_lblRecFrames, buf);
        // Phase 98: the button's repaint is UpdateStatus's job now, on
        // the state EDGE. These two sites invalidated it on every tick,
        // which once this function is actually called is a repaint
        // twice a second for as long as the app is open.
    } else {
        // Phase 98: and say how long it ran. The elapsed time was
        // already in hand and discarded the moment it mattered most --
        // right after a run, when the operator is deciding whether to
        // do another.
        if (m_flushOn) {
            // 2026-11-24: still going from RAM to disk.
            SetWindowTextW(m_lblRecStatus, m_flushLine.c_str());
        } else if (framesRecorded > 0 && m_paintElapsed > 0.0) {
            swprintf(buf, 128, L"DONE  %02d:%02d",
                     (int)(m_paintElapsed / 60), (int)(m_paintElapsed) % 60);
            SetWindowTextW(m_lblRecStatus, buf);
        } else {
            SetWindowTextW(m_lblRecStatus, L"IDLE");
        }
        if (framesRecorded > 0) {
            swprintf(buf, 128, L"Last: %u frames  %u drops", framesRecorded, framesDropped);
            SetWindowTextW(m_lblRecFrames, buf);
        } else {
            SetWindowTextW(m_lblRecFrames, L"");
        }
    }
}

void ControlPanel::SetFlushStatus(bool flushing, const std::wstring& line) {
    const bool edge = flushing != m_flushOn;
    m_flushOn = flushing;
    m_flushLine = line;
    if (flushing && m_lblRecStatus) SetWindowTextW(m_lblRecStatus, line.c_str());
    if (edge && m_btnRecord) InvalidateRect(m_btnRecord, nullptr, FALSE);
}

// ── Capture config getters ─────────────────────────────────────
//
// Phase 125, found by the first scenario. Since phase 120 the OUTPUT
// tab's controls exist only while that tab is open, and these read the
// controls and nothing else -- so on any other tab every one of them
// gave its fallback. A recording made from the CAMERA tab took 1000
// frames whatever the profile said, was named "Capture_" not
// "Jupiter_", and a sequence planned its runs from the wrong limit.
// The values were never lost: m_ui caches each one on every tab change
// and every profile load. Each getter now reads the live control when
// it exists and that cache when it does not.

static std::wstring LiveText(HWND h, const std::wstring& cached) {
    if (!h) return cached;
    const int len = GetWindowTextLengthW(h);
    std::wstring s((size_t)len + 1, L'\0');
    GetWindowTextW(h, &s[0], len + 1);
    s.resize((size_t)len);
    return s;
}

static std::string Narrow(const std::wstring& w) {
    std::string out;
    for (wchar_t c : w) out += (char)c;
    return out;
}

std::string ControlPanel::GetFilePrefix() const {
    const std::string s = Narrow(LiveText(m_editFilePrefix, m_ui.filePrefix));
    return s.empty() ? "Capture" : s;
}

void ControlPanel::SetTiffMode(int mode) {
    m_ui.tiffMode = mode == 1 ? 1 : 0;
    if (m_comboTiffMode) SendMessage(m_comboTiffMode, CB_SETCURSEL, m_ui.tiffMode, 0);
}

void ControlPanel::SetTiffLast(const std::wstring& text) {
    m_tiffLast = text;
    if (m_lblTiffLast) SetWindowTextW(m_lblTiffLast, m_tiffLast.c_str());
}

// The owner, 2026-12-15: "TIFF can only run when Video is not running.
// So TIFF greys out and disables while any video is running".
void ControlPanel::SetTakeTiffEnabled(bool on) {
    m_takeTiffEnabled = on;
    if (m_btnTakeTiff && (IsWindowEnabled(m_btnTakeTiff) != FALSE) != on) {
        EnableWindow(m_btnTakeTiff, on ? TRUE : FALSE);
        InvalidateRect(m_btnTakeTiff, nullptr, TRUE);
    }
    if (m_comboTiffMode && (IsWindowEnabled(m_comboTiffMode) != FALSE) != on)
        EnableWindow(m_comboTiffMode, on ? TRUE : FALSE);
}

void ControlPanel::SetCaptureFormatIndex(int index) {
    m_ui.captureFormat = (index >= 0 && index <= 2) ? index : 0;
    if (m_comboCaptureFormat)
        SendMessage(m_comboCaptureFormat, CB_SETCURSEL, m_ui.captureFormat, 0);
}

std::string ControlPanel::GetFrameType() const {
    const int sel = m_comboFrameType
        ? (int)SendMessage(m_comboFrameType, CB_GETCURSEL, 0, 0)
        : m_ui.frameType;
    switch (sel) {
        case 1:  return "Dark";
        case 2:  return "Flat";
        case 3:  return "Bias";
        default: return "Light";
    }
}

std::string ControlPanel::GetOutputDir() const {
    const std::string s = Narrow(LiveText(m_editOutputDir, m_ui.outputDir));
    return s.empty() ? raduk::core::Paths::Captures() : s;
}

uint32_t ControlPanel::GetLimitFrames() const {
    const int v = _wtoi(LiveText(m_editLimitFrames, m_ui.limitFrames).c_str());
    return (v > 0) ? (uint32_t)v : 1000;
}

double ControlPanel::GetLimitTimeSec() const {
    const double v = _wtof(LiveText(m_editLimitTime, m_ui.limitTime).c_str());
    return (v > 0) ? v : 60.0;
}

int ControlPanel::GetRunCount() const {
    const int v = _wtoi(LiveText(m_editRunCount, m_ui.runCount).c_str());
    return v > 0 ? (v > 999 ? 999 : v) : 0;
}

void ControlPanel::SetRunCountDefault(int n) {
    if (n < 1) n = 1;
    if (!m_ui.runCount.empty()) return;   // the owner's own number wins
    m_ui.runCount = std::to_wstring(n);
    if (m_editRunCount) SetWindowTextW(m_editRunCount, m_ui.runCount.c_str());
}

void ControlPanel::SetRunsRunning(bool running, int ordinal) {
    m_runsRunning = running;
    m_runsOrdinal = ordinal;
    if (!m_btnRunsGo) return;
    wchar_t t[64];
    if (running && !m_runsWait.empty()) swprintf(t, 64, L"STOP #%d: %ls", ordinal, m_runsWait.c_str());
    else if (running && ordinal > 0)    swprintf(t, 64, L"STOP RUNS (%d)", ordinal);
    else if (running)                   swprintf(t, 64, L"STOP RUNS");
    else                                swprintf(t, 64, L"RUN");
    SetWindowTextW(m_btnRunsGo, t);
}

void ControlPanel::SetRunsWait(const std::string& text) {
    m_runsWait.assign(text.begin(), text.end());   // ASCII only
    SetRunsRunning(m_runsRunning, m_runsOrdinal);
}

bool ControlPanel::GetLimitByFrames() const {
    if (m_radioFrames) return SendMessage(m_radioFrames, BM_GETCHECK, 0, 0) == BST_CHECKED;
    return m_ui.limitByFrames != 0;   // unknown (-1) reads as frames, as before
}

// ── Phase 85: profile → panel ──────────────────────────
// Each of these mirrors the formatting its HandleScroll branch uses, so
// a value shown after a load reads identically to the same value shown
// after a drag. They deliberately do NOT call back into the camera:
// ApplyProfile has already done that, and a second write here would
// race it.

void ControlPanel::SetCameraSliders(int gain, int exposureUs, int gamma,
                                    int wbRed, int wbBlue, int usbBandwidth) {
    auto put = [&](HWND sl, HWND edit, int v) {
        if (!sl) return;
        if (sl != m_draggingSlider) SendMessage(sl, TBM_SETPOS, TRUE, v);
        if (edit && GetFocus() != edit) {
            wchar_t buf[32];
            swprintf(buf, 32, L"%d", v);
            SetWindowTextW(edit, buf);
        }
    };
    put(m_sliderGain,  m_editGain,  gain);
    put(m_sliderGamma, m_editGamma, gamma);
    put(m_sliderWBR,   m_editWBR,   wbRed);
    put(m_sliderWBB,   m_editWBB,   wbBlue);
    put(m_sliderUSB,   m_editUSB,   usbBandwidth);

    if (m_sliderExposure && m_sliderExposure != m_draggingSlider) {
        // Phase 98: log steps. The '+' marking below still works and
        // is still needed -- the DSO profile asks for 30 SECONDS and
        // the slider stops at 60 ms -- but it is now decided by
        // ExposureOutOfRange rather than by comparing against what
        // TBM_SETPOS silently clamped to, which is the same question
        // asked where the answer actually lives.
        SendMessage(m_sliderExposure, TBM_SETPOS, TRUE,
                    (LPARAM)raduk::core::ExposurePosFor((double)exposureUs));
        if (m_editExposure && GetFocus() != m_editExposure) {
            wchar_t eb[40];
            FormatExposure(eb, 40, (double)exposureUs / 1000.0);
            if (raduk::core::ExposureOutOfRange((double)exposureUs))
                wcscat_s(eb, 40, L"+");
            SetWindowTextW(m_editExposure, eb);
        }
    }
}

// ── Phase 112: the panel follows the camera ────────────────────
//
// The owner's report: AE should show on the sliders. Part of why it did
// not is that the sliders were not showing the camera at all. Every
// section starts collapsed, so the startup and profile pushes found
// null handles and did nothing, and RebuildControls then built the
// sliders from constants: gain 100, exposure 0.08 ms, gamma 50, whatever
// the camera was doing. Opening CAMERA showed a fiction, nudging a
// slider wrote from it, and each collapse toggle reset it. The rebuild
// now ends here, as does everything that changes a control behind the
// panel's back.
//
// A control the camera does not list is greyed rather than left to
// fail: the SDK refuses the write and the setters return nothing, so
// the slider would move and the image would not. Gamma is the live
// case. See docs/Phase112-Plan-Camera-Review.md.
void ControlPanel::SyncFromCamera() {
    using CamId = raduk::core::ControlId;
    if (!m_camera || !m_camera->IsOpen()) return;
    SetCameraSliders((int)m_camera->GetControlValue(CamId::Gain),
                     (int)m_camera->GetControlValue(CamId::ExposureUs),
                     (int)m_camera->GetControlValue(CamId::Gamma),
                     (int)m_camera->GetControlValue(CamId::WhiteBalanceRed),
                     (int)m_camera->GetControlValue(CamId::WhiteBalanceBlue),
                     (int)m_camera->GetControlValue(CamId::UsbBandwidth));

    struct { CamId id; HWND slider; HWND edit; } rows[] = {
        { CamId::Gamma,            m_sliderGamma, m_editGamma },
        { CamId::WhiteBalanceRed,  m_sliderWBR,   m_editWBR   },
        { CamId::WhiteBalanceBlue, m_sliderWBB,   m_editWBB   },
    };
    for (auto& r : rows) {
        raduk::core::ControlRange range;
        const bool usable = m_camera->GetControlRange(r.id, range) && range.writable;
        if (r.slider) EnableWindow(r.slider, usable);
        if (r.edit) {
            EnableWindow(r.edit, usable);
            if (!usable) SetWindowTextW(r.edit, L"n/a");
        }
    }
}

void ControlPanel::SetFilePrefix(const std::string& prefix) {
    if (prefix.empty()) return;
    wchar_t w[64] = {};
    MultiByteToWideChar(CP_UTF8, 0, prefix.c_str(), -1, w, 63);
    // The cache first, and unconditionally. A profile can be loaded
    // while CAPTURE is collapsed -- a GoTo auto-load with the panel shut
    // is the normal case -- and the control does not exist then. Writing
    // only the window would drop the value, and expanding the section
    // later would restore the PREVIOUS prefix from this same cache while
    // the recorder was using the profile's. Cache then window keeps them
    // one value.
    m_ui.filePrefix = w;
    if (m_editFilePrefix) SetWindowTextW(m_editFilePrefix, w);
}

void ControlPanel::SetCaptureLimit(bool byFrames, uint32_t frames,
                                   double timeSec) {
    wchar_t buf[24];
    // Cached unconditionally, for the same reason as the prefix above.
    if (frames > 0) {
        swprintf(buf, 24, L"%u", frames);
        m_ui.limitFrames = buf;
        if (m_editLimitFrames) SetWindowTextW(m_editLimitFrames, buf);
    }
    if (timeSec > 0.0) {
        swprintf(buf, 24, L"%.0f", timeSec);
        m_ui.limitTime = buf;
        if (m_editLimitTime) SetWindowTextW(m_editLimitTime, buf);
    }
    m_ui.limitByFrames = byFrames ? 1 : 0;
    // The radio pair is what GetLimitByFrames() reads, so it has to move
    // too -- otherwise a time-limited profile loads its seconds into the
    // box and still stops on the frame count.
    if (m_radioFrames) SendMessage(m_radioFrames, BM_SETCHECK,
                                   byFrames ? BST_CHECKED : BST_UNCHECKED, 0);
    if (m_radioTime)   SendMessage(m_radioTime,   BM_SETCHECK,
                                   byFrames ? BST_UNCHECKED : BST_CHECKED, 0);
}

// ── Control creation helpers ───────────────────────────────────

HWND ControlPanel::MakeLabel(const wchar_t* text, int x, int y, int w, int h, int id) {
    return CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT,
        x, y, w, h, m_panelHwnd,
        (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
}

// Phase 99: MakeSectionLabel was removed here: a painter with no callers
// is not a spare part; it is a thing a later reader will wire up by
// mistake. (The same rule removed DrawSectionHeader on 2026-11-28.)

void ControlPanel::RefreshFilterLabel() {
    if (!m_lblFilter) return;
    const auto& rig = raduk::core::RigConfig::Get();
    wchar_t buf[96];
    // Name and band together: the name is what the user recognises on
    // the camera, the band is what the dispersion model actually used.
    // Showing only the name would hide a hand-edited rig.ini whose
    // edges no longer match the preset it is still called after.
    swprintf(buf, 96, L"Filter: %hs (%.0f-%.0fnm)",
             rig.filterName.c_str(), rig.filterLowNm, rig.filterHighNm);
    SetWindowTextW(m_lblFilter, buf);
}

HWND ControlPanel::MakeValueLabel(const wchar_t* text, int x, int y, int w, int h, int id) {
    // Right-aligned, like FC's value readouts
    return CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_RIGHT,
        x, y, w, h, m_panelHwnd,
        (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
}

HWND ControlPanel::MakeEditBox(const wchar_t* text, int x, int y, int w, int h, int id) {
    HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text,
        WS_CHILD | WS_VISIBLE | ES_LEFT | ES_NUMBER | ES_AUTOHSCROLL,
        x, y, w, h, m_panelHwnd,
        (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
    Theme::StyleEditFrame(e);   // the sunken edge was system white at night
    return e;
}

void ControlPanel::RepaintSliders() {
    Theme::RepaintSliders(m_panelHwnd);
}

HWND ControlPanel::MakeSlider(int x, int y, int w, int h,
                               int lo, int hi, int val, int id) {
    HWND s = CreateWindowExW(0, TRACKBAR_CLASSW, nullptr,
        WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
        x, y, w, h, m_panelHwnd,
        (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
    // Phase 132.3a: de-themed and custom-drawn (WM_NOTIFY), so the track
    // follows night vision and the rail and thumb come from the tokens.
    Theme::StyleSlider(s);
    // TBM_SETRANGE packs both bounds into MAKELPARAM, which is two
    // SIGNED 16-BIT halves. The exposure slider asks for 1..60000 us,
    // and 60000 does not fit: it came back as 60000 - 65536 = -5536, so
    // the control had a maximum BELOW its minimum and pinned itself at
    // 1 us. The slider could not be dragged at all, and auto-exposure
    // writing to it through UpdateSlider was silently ignored too.
    //
    // TBM_SETRANGEMIN/MAX take the value as a full 32-bit lParam, so
    // they have no such ceiling. Every other slider here is under 32767
    // and was never affected, which is why this survived.
    SendMessage(s, TBM_SETRANGEMIN, FALSE, (LPARAM)lo);
    SendMessage(s, TBM_SETRANGEMAX, TRUE,  (LPARAM)hi);
    SendMessage(s, TBM_SETPOS,      TRUE,  (LPARAM)val);

    // ── Phase 98: the keyboard was unusable ────────────────────
    //
    // Neither of these was ever set, so the defaults applied: line
    // size 1 and page size range/5. On the exposure slider, which ran
    // 1 to 60000 microseconds, that meant an arrow key moved ONE
    // MICROSECOND -- sixty thousand presses to cross -- and a page key
    // jumped twelve milliseconds, with nothing whatsoever in between.
    // The keyboard was useless in both directions at once.
    //
    // A hundredth of the range per arrow and a tenth per page gives
    // both a fine nudge and a coarse jump on every slider here,
    // whatever its units.
    const int span = (hi > lo) ? (hi - lo) : 1;
    const int line = (span / 100 > 0) ? span / 100 : 1;
    const int page = (span / 10  > 0) ? span / 10  : 1;
    SendMessage(s, TBM_SETLINESIZE, 0, (LPARAM)line);
    SendMessage(s, TBM_SETPAGESIZE, 0, (LPARAM)page);
    // Strip UxTheme so WM_CTLCOLORSCROLLBAR takes effect for Elite Raduk colors
    SetWindowTheme(s, L"", L"");
    return s;
}

HWND ControlPanel::MakeButton(const wchar_t* text, int x, int y, int w, int h, int id) {
    return CreateWindowExW(0, L"BUTTON", text,
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,      // phase 119.4
        x, y, w, h, m_panelHwnd,
        (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
}

HWND ControlPanel::MakeComboBox(int x, int y, int w, int h, int id) {
    return CreateWindowExW(0, L"COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
        x, y, w, h, m_panelHwnd,
        (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
}

// ── Mount control ownership ────────────────────────────────────

void ControlPanel::SetRCControl(bool take) {
    if (take == m_rcInControl) return;
    if (!take && m_mount && m_mount->IsConnected()) {
        // Both axes, unconditionally. This used to call OnJogStop()
        // first, which stopped the ONE axis the panel was jogging --
        // and the panel no longer jogs at all. The two lines below
        // were always the stronger half of that pair, so nothing is
        // lost by them being all of it.
        m_mount->StopSlew(0);
        m_mount->StopSlew(1);
        m_jogHeld = false;
        m_activeJogAxis = -1;
    }
    m_rcInControl = take;
    printf("[ControlPanel] RC control: %s\n", take ? "on" : "off");
}

void ControlPanel::UpdatePlanetLockUI() {
    raduk::core::ProbeW("[BUTTON]", m_planetLock ? L"PLANET LOCK -> TRACKING (lit)"
                                                 : L"PLANET LOCK -> PLANET LOCK");
    if (!m_btnSync || !m_lblMountControl) return;
    InvalidateRect(m_btnSync, nullptr, TRUE); // triggers WM_DRAWITEM repaint
    // Phase 70: the label is driven by SetAcquisitionStatus now, which
    // updates every tick with the real stage. Writing a fixed string
    // here as well made the two fight, and the stale one usually won.
    if (m_acqStatus.empty()) {
        SetWindowTextW(m_lblMountControl, m_planetLock ? L"PLANET LOCK ACTIVE" : L"");
        InvalidateRect(m_lblMountControl, nullptr, TRUE);
    }
}

// ── Analysis / Histogram ───────────────────────────────────────

void ControlPanel::UpdateAnalysis(const raduk::core::AnalysisResult& analysis) {
    // Only repaint if values changed meaningfully — avoids 60fps strip repaints
    bool changed = !m_hasAnalysis
        || (int)(analysis.seeingScore * 10) != (int)(m_analysis.seeingScore * 10)
        || (int)(analysis.sharpnessPct)     != (int)(m_analysis.sharpnessPct);

    m_analysis    = analysis;
    m_hasAnalysis = analysis.valid;

    // No repaint from here any more.
    //
    // This used to invalidate a 110px band at m_contentBottom for the
    // histogram. The histogram moved onto the preview and into its own
    // window, and this was left behind, still firing on every change in
    // seeing or sharpness -- which is most frames.
    //
    // Two things were wrong with it by then. The band had become the
    // STATUS section rather than the histogram, so an unrelated reading
    // was driving status repaints. And the rectangle was in unscrolled
    // coordinates while PaintAll draws the strip at
    // (m_contentBottom - m_scrollY + 2), so the moment the panel was
    // scrolled the clip region and the drawing were in different
    // places: the strip painted into a band that did not contain it,
    // and what was already on screen stayed there.
    (void)changed;
}

// ── UpdateTemperature ─────────────────────────────────────────


// The panel's old GDI palette and painters (kBg()..kRed(), MakeFont,
// DrawBar, DrawSectionHeader) were removed 2026-11-28: nothing drew with
// them once STATUS moved to its own window and the headers became child
// controls. Colours come from Theme.h.

// good saved value with an empty string.
void ControlPanel::SnapshotUi() {
    auto grab = [](HWND h, std::wstring& dst) {
        if (!h) return;
        int len = GetWindowTextLengthW(h);
        std::wstring s;
        s.resize((size_t)len + 1);
        GetWindowTextW(h, &s[0], len + 1);
        s.resize((size_t)len);
        dst = s;
    };
    grab(m_editFilePrefix,    m_ui.filePrefix);
    grab(m_editOutputDir,     m_ui.outputDir);
    grab(m_editLimitFrames,   m_ui.limitFrames);
    grab(m_editLimitTime,     m_ui.limitTime);
    grab(m_editRunCount,      m_ui.runCount);
    grab(m_editGoToTarget,    m_ui.goToTarget);
    grab(m_editNotes,         m_ui.notes);
    grab(m_editGateThreshold, m_ui.gateThreshold);
    // The gate tick, which was the one value with no store outside its
    // own control -- so collapsing CAPTURE lost it and turned the gate
    // off at the same time.
    if (m_btnGateEnable)
        m_ui.gateEnabled =
            (SendMessage(m_btnGateEnable, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1 : 0;
    if (m_comboFrameType)
        m_ui.frameType = (int)SendMessage(m_comboFrameType, CB_GETCURSEL, 0, 0);
    if (m_radioFrames)
        m_ui.limitByFrames =
            (SendMessage(m_radioFrames, BM_GETCHECK, 0, 0) == BST_CHECKED) ? 1 : 0;
}

void ControlPanel::RestoreUi() {
    auto put = [](HWND h, const std::wstring& v) {
        if (h && !v.empty()) SetWindowTextW(h, v.c_str());
    };
    put(m_editFilePrefix,    m_ui.filePrefix);
    put(m_editOutputDir,     m_ui.outputDir);
    put(m_editLimitFrames,   m_ui.limitFrames);
    put(m_editLimitTime,     m_ui.limitTime);
    put(m_editRunCount,      m_ui.runCount);
    put(m_editGoToTarget,    m_ui.goToTarget);
    put(m_editNotes,         m_ui.notes);
    put(m_editGateThreshold, m_ui.gateThreshold);
    if (m_btnGateEnable && m_ui.gateEnabled >= 0)
        SendMessage(m_btnGateEnable, BM_SETCHECK,
                    m_ui.gateEnabled == 1 ? BST_CHECKED : BST_UNCHECKED, 0);
    if (m_comboFrameType && m_ui.frameType >= 0)
        SendMessage(m_comboFrameType, CB_SETCURSEL, m_ui.frameType, 0);
    if (m_ui.limitByFrames >= 0) {
        if (m_radioFrames)
            SendMessage(m_radioFrames, BM_SETCHECK,
                        m_ui.limitByFrames ? BST_CHECKED : BST_UNCHECKED, 0);
        if (m_radioTime)
            SendMessage(m_radioTime, BM_SETCHECK,
                        m_ui.limitByFrames ? BST_UNCHECKED : BST_CHECKED, 0);
    }
}

void ControlPanel::RebuildControls(int clientW, bool fromResize) {
    if (!m_panelHwnd) return;

    // Keep what the user typed before the windows holding it are gone.
    SnapshotUi();

    // Destroy all existing children
    m_ctrlSection.clear();
    m_sectionHeaders.clear();
    EnumChildWindows(m_panelHwnd, [](HWND child, LPARAM) -> BOOL {
        DestroyWindow(child); return TRUE;
    }, 0);

    // Reset all HWND members
    m_editExposure = m_editGain = m_editGamma = nullptr;
    m_editUSB = m_editWBR = m_editWBB = nullptr;
    m_sliderGain = m_sliderExposure = m_sliderGamma  = nullptr;
    m_sliderUSB  = m_sliderWBR = m_sliderWBB    = nullptr;
    m_lblFocusPos = m_lblFocusTemp = nullptr;
    m_btnFocusIn5000 = m_btnFocusIn100 = m_btnFocusStop = nullptr;
    m_btnFocusOut100 = m_btnFocusOut5000 = nullptr;
    m_btnFocusIn1000 = m_btnFocusIn10 = nullptr;
    m_btnFocusOut10  = m_btnFocusOut1000 = nullptr;
    m_editFocusGoto  = m_btnFocusGoto    = nullptr;
    m_lblFocusState  = m_lblFocusLast    = nullptr;
    m_btnAutofocus   = m_lblAFStatus     = nullptr;
    m_lblADCStatus   = nullptr;
    m_btnAEAuto      = m_lblAEStatus     = nullptr;
    m_usbPanel = nullptr;
    m_dewPanel = nullptr; m_dew12v = nullptr;   // 2026-12-23
    for (int h = 0; h < raduk::core::dew::kHeaters; ++h) {
        for (HWND& b : m_dewMode[h]) b = nullptr;
        m_dewPower[h] = m_dewAggr[h] = m_dewPowerLbl[h] = m_dewAggrLbl[h] = nullptr;
    }
    m_storagePanel = nullptr;
    m_lblMountRA = m_lblMountDec = m_lblMountTrack = m_lblMountControl = nullptr;
    m_lblMountAz = m_lblMountAlt = m_lblMountHA = m_lblMountConnected = nullptr;
    m_btnTracking = m_btnPark = m_btnMountStop = nullptr;
    m_btnRate9 = m_btnRate8 = m_btnRate7 = m_btnRate5 = nullptr;
    m_btnMountCtrl = nullptr;
    m_btnSync    = nullptr;
    m_lblSkyMapLock = m_lblSkyMapTarget = nullptr;
    m_lblGoToStatus  = nullptr;
    m_editGoToTarget = m_btnGoToFind = nullptr;
    m_editFilePrefix = m_btnBrowseDir = m_editOutputDir = nullptr;
    m_btnToSer = m_btnPlay = nullptr;
    m_editRunCount = m_btnRunsGo = nullptr;
    m_comboFrameType = nullptr;
    m_comboCaptureFormat = nullptr;
    m_comboTiffMode = m_btnTakeTiff = m_lblTiffLast = nullptr;   // phase 148
    m_btnRGBAlign = m_sliderRGBManual = m_lblRGBAlign = nullptr;
    m_btnFX = nullptr;
    m_btnNight = nullptr;
    m_btnChannel = nullptr;
    m_editLimitFrames = m_editLimitTime = nullptr;
    m_radioFrames = m_radioTime = nullptr;
    m_editGateThreshold = m_btnGateEnable = nullptr;
    m_btnCalDark = m_btnCalFlat = m_btnCalClear = m_lblCalStatus = nullptr;
    m_sliderBlack = m_sliderWhite = m_lblStretch = nullptr;
    m_editNotes = nullptr;
    m_btnRecord  = nullptr;
    m_lblRecStatus = m_lblRecFrames = nullptr;
    m_lblDiskSpace = nullptr;
    m_btnZoom = m_btnFullscreen = nullptr;
    m_comboProfile = nullptr;
    m_btnProfileLoad = m_btnProfileSave = m_btnProfileEdit = nullptr;

    // ── Layout constants ──────────────────────────────────────────
    // WS_VSCROLL takes ~17px from the right of the client area.
    // Reserve it so controls never draw behind the scrollbar.
    const int scrollW = GetSystemMetrics(SM_CXVSCROLL) + 2; // +2 gap
    const int x  = 10;
    const int w  = clientW - 10 - scrollW; // right edge = before scrollbar
    const int w2 = (w - 4) / 2;
    // Phase 119: 13 and 20 were set against a substitute font. With real
    // Barlow Condensed a 13 px row cut the tails off p, g and y. Then the
    // owner asked for larger text, with the room the tabs freed: the
    // panel's type is STRONG now, and every fixed column below grew by
    // the same third.
    const int SH = 21;
    const int BH = 30;
    // Phase 98: 14 was shorter than a trackbar's own thumb wants, and
    // the rows sat on a 17 px pitch -- three pixels of clear space
    // between one slider and the next, six of them stacked. A
    // near-miss grabbed the neighbour. 20 px on a 24 px pitch is a
    // real target; the panel scrolls, so the extra height costs
    // nothing but scroll.
    const int SL = 26;

    int y = 4;
    wchar_t secBuf[64];
    const int HD = 28;  // section header height — taller for circle icon

    auto sec = [&](const char* title) {
        if (y > 4) y += 3;
        swprintf(secBuf, 64, L"%hs", title);
        HWND hdr = CreateWindowExW(0, L"STATIC", secBuf,
            WS_CHILD | WS_VISIBLE | SS_OWNERDRAW | SS_NOTIFY,
            x, y, w, HD, m_panelHwnd, nullptr,
            GetModuleHandle(nullptr), nullptr);
        m_ctrlSection[hdr] = Section::Header;
        m_sectionHeaders.insert(hdr);
        y += HD + 2;
    };

    auto secC = [&](const char* title, Section s) {
        if (TabOf(s) != m_tab) return;
        if (y > 4) y += 3;
        swprintf(secBuf, 64, L"%hs", title);
        HWND hdr = CreateWindowExW(0, L"STATIC", secBuf,
            WS_CHILD | WS_VISIBLE | SS_OWNERDRAW,
            x, y, w, HD, m_panelHwnd, nullptr,
            GetModuleHandle(nullptr), nullptr);
        m_ctrlSection[hdr] = s;
        m_sectionHeaders.insert(hdr);
        y += HD + 2;
    };

    // Phase 120: the tabs, and a row of the buttons ToolbarStrip drives.
    {
        static const wchar_t* kTabs[kTabCount] = {L"CAMERA", L"FOCUS", L"MOUNT", L"OUTPUT", L"DEW"};
        const int tw = (w - (kTabCount - 1) * 2) / kTabCount;
        for (int i = 0; i < kTabCount; i++)
            MakeButton(kTabs[i], x + i * (tw + 2), y, tw, BH + 6, kTabFirstId + i);
        y += BH + 6 + Theme::Space::SM;
    }
    auto stripRow = [&](const ToolbarItem* items, int n) {
        const int bw = (w - (n - 1) * 2) / n;
        for (int i = 0; i < n; i++) {
            HWND b = MakeButton(items[i].label, x + i * (bw + 2), y, bw, BH, items[i].id);
            if (m_stripAdopt) m_stripAdopt(items[i].id, b);
        }
        y += BH + 4;
    };
    if (m_stripAdopt) {
        for (const ToolbarItem& d : kCameraItems) m_stripAdopt(d.id, nullptr);
        for (const ToolbarItem& d : kMountItems)  m_stripAdopt(d.id, nullptr);
    }

    // IMAGE section — zoom and fullscreen only
    if (m_tab == 0) stripRow(kCameraItems, ItemCount(kCameraItems));
    if (m_tab == 2) stripRow(kMountItems, ItemCount(kMountItems));
    secC("IMAGE", Section::Image);
    if (InTab(Section::Image)) {
    {
        int vW = (w - 2) / 2;
        m_btnZoom       = MakeButton(L"ZOOM: FIT", x,      y, vW, BH, ID_BTN_ZOOM);
        m_btnFullscreen = MakeButton(L"FULLSCR",   x+vW+2, y, vW, BH, ID_BTN_FULLSCREEN);
        y += BH + 2;
    }
    // RGB Align — Phase 23
    {
        int btnW = 100;
        m_btnRGBAlign = MakeButton(L"RGB ALIGN", x, y, btnW, BH, ID_BTN_RGB_ALIGN);
        m_lblRGBAlign = MakeLabel(L"ALIGN  off", x + btnW + 4, y, w - btnW - 4, SH);
        TagControl(m_lblRGBAlign, Section::Image);
        y += BH + 2;

        // Manual offset slider: range 0-40, center 20 = 0px offset
        TagControl(MakeLabel(L"Manual:", x, y, 66, SH), Section::Image);
        m_sliderRGBManual = MakeSlider(x+68, y, w-68, SL, 0, 40, 20, ID_SLIDER_RGB_MANUAL);
        y += SL + 3;
    }
    // FX + Night Vision buttons — side by side
    {
        int half = (w - 2) / 2;
        m_btnFX    = MakeButton(L"[FX] NORMAL", x,          y, half, BH, ID_BTN_FX);
        m_btnNight = MakeButton(L"[N] NIGHT",   x+half+2,   y, half, BH, ID_BTN_NIGHT);
        TagControl(m_btnFX,    Section::Image);
        TagControl(m_btnNight, Section::Image);
        y += BH + 2;
    }
    // Single-Channel Display button — full width
    m_btnChannel = MakeButton(L"[H] CH: ALL", x, y, w, BH, ID_BTN_CHANNEL);
    TagControl(m_btnChannel, Section::Image);
    y += BH + 2;
    // Phases 27 & 28: calibration frames. In IMAGE because what they
    // change is what you SEE -- the recording stays raw.
    {
        const int bw = (w - 4) / 3;
        m_btnCalDark  = MakeButton(L"DARK",  x,            y, bw, BH, ID_BTN_CAL_DARK);
        m_btnCalFlat  = MakeButton(L"FLAT",  x+bw+2,       y, bw, BH, ID_BTN_CAL_FLAT);
        m_btnCalClear = MakeButton(L"CLEAR", x+(bw+2)*2,   y, bw, BH, ID_BTN_CAL_CLEAR);
        TagControls({ m_btnCalDark, m_btnCalFlat, m_btnCalClear },
                    Section::Image);
        y += BH + 2;
        m_lblCalStatus = MakeValueLabel(m_calStatus.c_str(), x, y, w, SH,
                                        ID_LBL_CAL_STATUS);
        TagControl(m_lblCalStatus, Section::Image);
        y += SH + 2;
    }
    // Phase 37: display stretch. Sliders rather than typed values
    // because finding a black point is a feel-it-out operation -- you
    // drag until the background goes black without eating the target.
    {
        const int LW = 56, VW = 0;
        TagControl(MakeLabel(L"Black", x, y, LW, SH), Section::Image);
        m_sliderBlack = MakeSlider(x+LW+2, y, w-LW-2, SL, 0, 251, 0,
                                   ID_SLIDER_BLACK);
        TagControl(m_sliderBlack, Section::Image);
        y += SL + 2;
        TagControl(MakeLabel(L"White", x, y, LW, SH), Section::Image);
        m_sliderWhite = MakeSlider(x+LW+2, y, w-LW-2, SL, 4, 255, 255,
                                   ID_SLIDER_WHITE);
        TagControl(m_sliderWhite, Section::Image);
        y += SL + 2;
        m_lblStretch = MakeValueLabel(m_stretchLabel.c_str(), x, y, w, SH,
                                      ID_LBL_STRETCH);
        TagControl(m_lblStretch, Section::Image);
        y += SH + 2;
        (void)VW;
    }
    } // end Image

    // ── PROFILE ───────────────────────────────────────────────────
    // ── CAMERA ────────────────────────────────────────────────────
    secC("CAMERA", Section::Camera);
    if (InTab(Section::Camera)) {
    // Every row ends in a box the width of exposure's. Phase 112.
    const int LBLW = 76;   // left label column width
    const int EDW  = 68;   // wide enough for "60.000" plus a caret
    auto makeSliderRow = [&](const wchar_t* lbl, int lo, int hi, int val, int id,
                              int editId, HWND& slider, HWND& edit,
                              const wchar_t* initTxt) {
        TagControl(MakeLabel(lbl, x, y, LBLW, SH), Section::Camera);
        slider = MakeSlider(x+LBLW+2, y, w-LBLW-2-EDW-2, SL, lo, hi, val, id);
        edit   = MakeCameraEdit(x+w-EDW, y, EDW, SL, editId, initTxt);
        y += SL + 4;
    };

    // Use default initial values — ASICamera has no getters for current settings
    int initGain = 100, initExp = 80, initGamma = 50, initUSB = 80;
    wchar_t gainBuf[16], expBuf[16], gammaBuf[16], usbBuf[16];
    swprintf(gainBuf,  16, L"%d",    initGain);
    // Phase 71 (review): the slider is in MICROSECONDS, as the move
    // handler and its comment have always said. This line used 0.01
    // (hundredths of a millisecond), so the same slider position was
    // labelled one way at startup and ten times differently the
    // moment it was touched -- and the startup label was the wrong
    // one, since the camera follows the move handler.
    swprintf(expBuf,   16, L"%.2fms",(float)initExp / 1000.0f);
    swprintf(gammaBuf, 16, L"%d",    initGamma);
    swprintf(usbBuf,   16, L"%d",    initUSB);

    makeSliderRow(L"Gain",     0, 570,   initGain,  ID_SLIDER_GAIN,  ID_EDIT_GAIN,  m_sliderGain,  m_editGain,  gainBuf);

    // ── Exposure: LOG scale, and a box to type in ─────────────
    //
    // Phase 98, from the owner's report that the sliders are hard to
    // interact with. The slider was linear over 1 to 60,000 us on 425
    // pixels of travel -- 141 us per pixel -- and measured, that put
    //
    //     the Moon, 1-5 ms      28 px of 425,  6.7% of the travel
    //     Jupiter,  5-20 ms    106 px,        25%
    //     Saturn,  20-60 ms    283 px,        67%
    //
    // Two thirds of the control went to the longest exposures and
    // 3.00 ms could not be set at all: the reachable neighbours were
    // 2.966 and 3.107. Exposure is judged in stops -- 2 to 4 ms
    // matters exactly as much as 20 to 40 -- so a linear scale gives
    // the first a tenth of the room it gives the second.
    //
    // On the log scale the three bands get 25%, 21% and 17%, and every
    // step is 2.53% whatever the value. See src/core/ExposureScale.h.
    //
    // And an EDIT BOX, because a slider is the wrong instrument for an
    // exact number however it is scaled. Gain, exposure, gamma, WB and
    // USB were all read-only labels; the file prefix, frame limit,
    // time limit and gate threshold all had edit boxes. The camera
    // section was the one place with no numeric entry, and dragging
    // was the only input method it had.
    {
        using namespace raduk::core;
        TagControl(MakeLabel(L"Exposure", x, y, LBLW, SH), Section::Camera);
        m_sliderExposure = MakeSlider(x+LBLW+2, y, w-LBLW-2-EDW-2, SL,
                                      0, EXP_SLIDER_STEPS,
                                      ExposurePosFor((double)initExp),
                                      ID_SLIDER_EXP);
        // The arrow and page sizes MakeSlider derives from the range
        // are right here by construction: a step is a step.
        SendMessage(m_sliderExposure, TBM_SETLINESIZE, 0,
                    (LPARAM)EXP_LINE_STEPS);
        SendMessage(m_sliderExposure, TBM_SETPAGESIZE, 0,
                    (LPARAM)EXP_PAGE_STEPS);
        m_editExposure = MakeCameraEdit(x+w-EDW, y, EDW, SL,
                                        ID_EDIT_EXPOSURE, expBuf);
        y += SL + 4;
    }
    makeSliderRow(L"Gamma",    1, 100,   initGamma, ID_SLIDER_GAMMA, ID_EDIT_GAMMA, m_sliderGamma, m_editGamma, gammaBuf);

    // WB row — two half-width sliders, tighter geometry
    {
        const int WBLW = 64;  // "WB Red" / "WB Blue" label width
        const int WBEW = 50;  // box width; three digits and a caret
        int hw = (w - 4) / 2;
        TagControl(MakeLabel(L"WB Red",  x,      y, WBLW, SH), Section::Camera);
        m_sliderWBR = MakeSlider(x+WBLW, y, hw-WBLW-WBEW-1, SL, 0, 100, 52, ID_SLIDER_WBR);
        m_editWBR   = MakeCameraEdit(x+hw-WBEW, y, WBEW, SL, ID_EDIT_WBR, L"52");
        TagControl(MakeLabel(L"WB Blue", x+hw+2, y, WBLW, SH), Section::Camera);
        m_sliderWBB = MakeSlider(x+hw+2+WBLW, y, hw-WBLW-WBEW-1, SL, 0, 100, 47, ID_SLIDER_WBB);
        m_editWBB   = MakeCameraEdit(x+w-WBEW, y, WBEW, SL, ID_EDIT_WBB, L"47");
        y += SL + 3;
    }
    makeSliderRow(L"USB %",    40, 100,  initUSB,   ID_SLIDER_USB,   ID_EDIT_USB,   m_sliderUSB,   m_editUSB,   usbBuf);
    TagControls({ m_sliderGain, m_sliderExposure, m_sliderGamma,
                  m_sliderUSB, m_sliderWBR, m_sliderWBB }, Section::Camera);

    // Phase 12 — Auto-Exposure row: [AE ADVISORY] label + [AUTO] toggle button
    {
        int btnW = 52;
        m_lblAEStatus = MakeValueLabel(m_aeStatus.c_str(), x, y, w - btnW - 2, SH, ID_LBL_AE_STATUS);
        TagControl(m_lblAEStatus, Section::Camera);
        m_btnAEAuto = MakeButton(L"AE OFF", x + w - btnW, y - 2, btnW, BH, ID_BTN_AE_AUTO);
        SetWindowTheme(m_btnAEAuto, L"", L"");
        TagControl(m_btnAEAuto, Section::Camera);
        // The button is rebuilt with everything else; AE is not.
        SetAEState(m_aeState);
        y += BH + 2;
    }
    } // end Camera

    // ── USB ── phase 197.0 ────────────────────────────────────────
    // The owner, 2026-12-05: what is plugged in, into what, what controls
    // it, and whether it is causing trouble. The text comes from
    // core/UsbTelemetry.h through SetUsbLines once a second; these are
    // plain labels so the panel's scroll, tabs and night vision apply.
    secC("USB", Section::Usb);
    if (InTab(Section::Usb)) {
        // 2026-12-23: one drawn block where the 18 lines were.
        m_usbPanel = CreateWindowExW(0, L"STATIC", L"",
            WS_CHILD | WS_VISIBLE | SS_OWNERDRAW | SS_NOTIFY,
            x, y, w, kUsbLines * SH, m_panelHwnd, (HMENU)(INT_PTR)ID_USB_PANEL,
            GetModuleHandle(nullptr), nullptr);
        TagControl(m_usbPanel, Section::Usb);
        y += kUsbLines * SH + 4;
    }

    // ── FOCUSER ───────────────────────────────────────────────────
    secC("FOCUSER", Section::EAF);
    if (InTab(Section::EAF)) {
    m_lblFocusPos = MakeValueLabel(L"0", x, y, w, 36, ID_LBL_FOCUS_POS);
    TagControl(m_lblFocusPos, Section::EAF);
    y += 38;
    // 2026-11-24, the owner: "this panel of the focuser is inconsistent ...
    // make it more obvious what is going on". The state under the number;
    // one row of steps in order, each with its number, IN and OUT named;
    // MOVE TO with its own GO TO; and what the last press did.
    m_lblFocusState = MakeLabel(L"", x, y, w, SH, ID_LBL_FOCUS_STATE);
    TagControl(m_lblFocusState, Section::EAF);
    y += SH + 2;
    TagControl(MakeLabel(L"\u25C0 IN  (lower numbers)", x, y, w / 2, SH), Section::EAF);
    {
        HWND outL = MakeLabel(L"(higher numbers)  OUT \u25B6", x + w / 2, y, w - w / 2, SH);
        SetWindowLongPtr(outL, GWL_STYLE, (GetWindowLongPtr(outL, GWL_STYLE) & ~SS_LEFT) | SS_RIGHT);
        TagControl(outL, Section::EAF);
    }
    y += SH + 1;
    {
        const int n = 9, bW = (w - (n - 1)) / n;
        HWND* slots[9] = { &m_btnFocusIn5000, &m_btnFocusIn1000, &m_btnFocusIn100, &m_btnFocusIn10,
                           &m_btnFocusStop,
                           &m_btnFocusOut10, &m_btnFocusOut100, &m_btnFocusOut1000, &m_btnFocusOut5000 };
        const int ids[9] = { ID_BTN_FOCUS_IN5000, ID_BTN_FOCUS_IN1000, ID_BTN_FOCUS_IN100, ID_BTN_FOCUS_IN10,
                             ID_BTN_FOCUS_STOP,
                             ID_BTN_FOCUS_OUT10, ID_BTN_FOCUS_OUT100, ID_BTN_FOCUS_OUT1000, ID_BTN_FOCUS_OUT5000 };
        for (int i = 0; i < n; ++i) {
            const std::wstring label = raduk::core::FocusStepLabel(raduk::core::kFocusPanelSteps[i]);
            const int bx = x + i * (bW + 1);
            *slots[i] = MakeButton(label.c_str(), bx, y, i == n - 1 ? x + w - bx : bW, BH, ids[i]);
        }
        y += BH + 3;
    }
    {
        const int lw = 72, gw = 96;
        TagControl(MakeLabel(L"MOVE TO", x, y + 2, lw, SH), Section::EAF);
        // Empty until typed: it no longer copies the position, so GO TO
        // can only send a number someone entered.
        m_editFocusGoto = MakeEditBox(L"", x + lw, y - 1, w - lw - gw - 4, BH, ID_EDIT_FOCUS_GOTO);
        m_btnFocusGoto  = MakeButton(L"GO TO", x + w - gw, y - 1, gw, BH, ID_BTN_FOCUS_GOTO);
        y += BH + 3;
    }
    m_lblFocusLast = MakeLabel(L"Last: nothing yet", x, y, w, SH, ID_LBL_FOCUS_LAST);
    TagControl(m_lblFocusLast, Section::EAF);
    y += SH + 2;
    TagControl(MakeLabel(L"TEMP:", x, y, 46, SH), Section::EAF);
    m_lblFocusTemp = MakeValueLabel(L"--", x+48, y, 150, SH, ID_LBL_FOCUS_TEMP);   // "62.6°F" (or °C, Settings)
    y += SH + 4;

    m_btnAutofocus = MakeButton(L"AUTO FOCUS", x, y, w, BH+2, ID_BTN_AUTOFOCUS);
    SetWindowLongW(m_btnAutofocus, GWL_STYLE,
        GetWindowLongW(m_btnAutofocus, GWL_STYLE) & ~BS_PUSHBUTTON | BS_OWNERDRAW);
    SetWindowTheme(m_btnAutofocus, L"", L"");
    y += BH + 4;
    m_lblAFStatus = MakeValueLabel(L"", x, y, w, SH, ID_LBL_AF_STATUS);
    TagControl(m_lblAFStatus, Section::EAF);
    y += SH + 2;

    // ADC dispersion readout — updates live from mount altitude
    m_lblADCStatus = MakeValueLabel(L"ADC: --", x, y, w, SH, ID_LBL_ADC_STATUS);
    TagControl(m_lblADCStatus, Section::EAF);
    y += SH + 2;

    // Phase 83: the band the figure above was computed over. The ADC
    // number is meaningless without it — the same altitude disperses
    // 1.6" through a UV/IR cut and 0.4" through an IR pass filter —
    // and the filter is a physical part that leaves with the camera,
    // so the app cannot observe which one is fitted. Naming it beside
    // the figure it drives is what makes a wrong setting visible.
    m_lblFilter = MakeValueLabel(L"", x, y, w, SH, ID_LBL_FILTER);
    TagControl(m_lblFilter, Section::EAF);
    RefreshFilterLabel();
    y += SH + 2;
    } // end Focuser

    // ── TELESCOPE — Scope Controls (SharpCap-style) ──────────────
    secC("TELESCOPE", Section::Mount);
    if (InTab(Section::Mount)) {

    // ── Device name + connected status ────────────────────────
    // "● Celestron 8SE (NexStar)  COM3   Connected"
    {
        bool connected = m_mount && m_mount->IsConnected();
        wchar_t devLine[128];
        if (connected) {
            std::wstring cid;
            auto cs = m_mount->ConnectionId();
            cid.assign(cs.begin(), cs.end());
            swprintf(devLine, 128, L"\u25CF  Celestron 8SE  %s", cid.c_str());
        } else {
            wcscpy_s(devLine, 128, L"\u25CB  Celestron 8SE  (not connected)");
        }
        m_lblMountConnected = MakeLabel(devLine, x, y, w, SH, ID_LBL_MOUNT_CONNECTED);
        TagControl(m_lblMountConnected, Section::Mount);
        y += SH + 3;
    }

    // ── Coordinate readout grid (left ~55%, right = rate+jog) ─
    // Layout:
    //  Col A: label (26px)  Col B: value (fills to midpoint)
    //  Right block: rate buttons stacked + d-pad + STOP
    //
    // Left column: Az / Alt / RA / Dec / HA  (5 rows × (SH+1))
    // Right block starts at x + coordW + 6, width = w - coordW - 6

    const int LBLC  = 38;          // coordinate label column width
    const int VALC  = w - LBLC - 4; // value column fills remaining width
    const int ROWH  = SH + 2;

    // Helper — make one coord row: label + monospace value
    auto coordRow = [&](const wchar_t* lbl, HWND& val, int id) {
        TagControl(MakeLabel(lbl, x, y, LBLC, SH), Section::Mount);
        val = MakeValueLabel(L"--:--:--", x + LBLC, y, VALC, SH, id);
        TagControl(val, Section::Mount);
        y += ROWH;
    };

    coordRow(L"Az",  m_lblMountAz,  ID_LBL_MOUNT_AZ);
    coordRow(L"Alt", m_lblMountAlt, ID_LBL_MOUNT_ALT);
    coordRow(L"RA",  m_lblMountRA,  ID_LBL_MOUNT_RA);
    coordRow(L"Dec", m_lblMountDec, ID_LBL_MOUNT_DEC);
    coordRow(L"Drift", m_lblMountHA, ID_LBL_MOUNT_HA);   // phase 201 (was HA, never filled)
    y += 3;

    // MOUNT CTRL button — shows/repositions the floating mount controller
    // The floating controller has all jog/stop/rate/tracking/park controls
    {
        // Four across: MOUNT CTRL | CABLES OK | SETUP | READY.
        // At PANEL_WIDTH 560 that is about 131 px each, comfortable for
        // the longest label at this font. The panel width is fixed, so
        // this cannot be squeezed by resizing the window.
        int hw = (w - 6) / 4;
        m_btnMountCtrl = MakeButton(L"MOUNT CTRL", x, y, hw, BH, ID_BTN_MOUNT_CTRL);
        TagControl(m_btnMountCtrl, Section::Mount);
        // Phase 67: the other half of this row was empty. CABLES resets
        // the cord-wrap total after the cables have been physically
        // freed - press it when you dress them, so the count that warns
        // you later is measured from a known-good state.
        m_btnCables = MakeButton(L"CABLES OK", x + hw + 2, y, hw, BH, ID_BTN_CABLES);
        TagControl(m_btnCables, Section::Mount);
        // Orientation, keep-out sector and wrap limit, drawn so the
        // stored numbers can be checked against the actual garden.
        m_btnRigSetup = MakeButton(L"SETUP", x + (hw + 2) * 2, y, hw, BH,
                                   ID_BTN_RIGSETUP);
        TagControl(m_btnRigSetup, Section::Mount);
        // Phase 72: reopens the readiness check. Startup shows it only
        // on a failure, which is correct, but a failed check is usually
        // something you go and fix -- and then want to re-test without
        // relaunching.
        m_btnReady = MakeButton(L"READY", x + (hw + 2) * 3, y, hw, BH,
                                ID_BTN_READY);
        TagControl(m_btnReady, Section::Mount);
        y += BH + 2;
    }

    // ── Tracking status label + PLANET LOCK / SKYMAP ──────────
    // Row: TRK [status]   [●SKYMAP LOCKED]   [PLANET LOCK btn]
    const int lockIndW = w - 100 - 124 - 4;
    TagControl(MakeLabel(L"TRK", x, y, 30, SH), Section::Mount);
    m_lblMountTrack = MakeValueLabel(L"OFF", x+32, y, 66, SH, ID_LBL_MOUNT_TRACK);
    TagControl(m_lblMountTrack, Section::Mount);
    m_lblSkyMapLock = MakeLabel(L"", x+100, y, lockIndW, SH, ID_LBL_SKYMAP_LOCK);
    TagControl(m_lblSkyMapLock, Section::Mount);
    m_lblMountControl = MakeLabel(L"", x+100, y, w-100-124, SH, ID_LBL_MOUNT_CONTROL);
    TagControl(m_lblMountControl, Section::Mount);
    m_btnSync = CreateWindowExW(0, L"BUTTON", L"PLANET LOCK",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        x+w-124, y-2, 124, BH, m_panelHwnd,
        (HMENU)(INT_PTR)ID_BTN_SYNC, GetModuleHandle(nullptr), nullptr);
    SetWindowTheme(m_btnSync, L"", L"");
    y += BH + 1;

    m_lblSkyMapTarget = MakeValueLabel(L"", x+w-124, y, 124, SH, ID_LBL_SKYMAP_TARGET);
    TagControl(m_lblSkyMapTarget, Section::Mount);
    y += SH + 2;

    if (m_skyMapLocked) {
        SetWindowTextW(m_lblSkyMapLock,   L"\u25CF  SKYMAP LOCKED");
        SetWindowTextW(m_lblSkyMapTarget, m_skyMapTarget.c_str());
    }

    // ── GoTo target + plate solve ──────────────────────────────
    TagControl(MakeLabel(L"TGT:", x, y, 38, SH), Section::Mount);
    m_editGoToTarget = MakeEditBox(L"Jupiter", x+42, y-2, w-42-98, BH, ID_EDIT_GOTO_TARGET);
    SetWindowLong(m_editGoToTarget, GWL_STYLE,
        GetWindowLong(m_editGoToTarget, GWL_STYLE) & ~ES_NUMBER);
    m_btnGoToFind = MakeButton(L"GOTO", x+w-92, y-2, 92, BH, ID_BTN_GOTO_FIND);
    y += BH + 3;

    m_btnSolveSync = MakeButton(L"POINT SOLVE \u2192 SYNC", x, y, w, BH, ID_BTN_SOLVE_SYNC);
    y += BH + 2;
    m_lblGoToStatus = MakeValueLabel(L"", x, y, w, SH, ID_LBL_GOTO_STATUS);
    TagControl(m_lblGoToStatus, Section::Mount);
    y += SH + 2;
    } // end Telescope

    // ── CAPTURE ───────────────────────────────────────────────────
    secC("CAPTURE", Section::Capture);
    if (InTab(Section::Capture)) {
    // Phase 85: the target picker moved in here from its own PROFILE
    // section. The two described the same thing from opposite ends -- a
    // profile carries a file prefix and a frame limit, and the boxes
    // below are a file prefix and a frame limit -- and because nothing
    // pushed the profile's copies into these boxes, the boxes silently
    // won every time. One header makes that overlap visible instead of
    // hiding it behind two collapsed ones.
    {
        const int BTN_W  = 84;
        const int BTN_GAP = 2;
        const int LBL_W  = 58;
        const int btnsTotalW = BTN_W * 3 + BTN_GAP * 2;
        TagControl(MakeLabel(L"Target:", x, y, LBL_W, SH), Section::Capture);
        int cbX = x + LBL_W + 2;
        int cbW = w - LBL_W - 2 - btnsTotalW - 4;
        m_comboProfile   = MakeComboBox(cbX, y-1, cbW, 140, ID_COMBO_PROFILE);
        TagControl(m_comboProfile, Section::Capture);
        int bx = cbX + cbW + 4;
        m_btnProfileLoad = MakeButton(L"LOAD", bx,                     y, BTN_W, BH, ID_BTN_PROFILE_LOAD);
        m_btnProfileSave = MakeButton(L"SAVE", bx + BTN_W + BTN_GAP,   y, BTN_W, BH, ID_BTN_PROFILE_SAVE);
        m_btnProfileEdit = MakeButton(L"EDIT", bx + (BTN_W+BTN_GAP)*2, y, BTN_W, BH, ID_BTN_PROFILE_EDIT);
        TagControls({ m_btnProfileLoad, m_btnProfileSave, m_btnProfileEdit },
                    Section::Capture);
        y += BH + 3;
    }
    TagControl(MakeLabel(L"Prefix:", x, y, 58, SH), Section::Capture);
    m_editFilePrefix = MakeEditBox(L"Jupiter", x+60, y-2, w-60-36, BH, ID_EDIT_FILE_PREFIX);
    SetWindowLong(m_editFilePrefix, GWL_STYLE,
        GetWindowLong(m_editFilePrefix, GWL_STYLE) & ~ES_NUMBER);
    m_btnBrowseDir = MakeButton(L"...", x+w-32, y-2, 32, BH, ID_BTN_BROWSE_DIR);
    y += BH + 1;

    // Frame type dropdown — Light / Dark / Flat / Bias, and beside it the
    // file format, on the same row so CAPTURE does not grow.
    {
        int lblW = 58;
        const int fmtW = 76;
        TagControl(MakeLabel(L"Type:", x, y, lblW, SH), Section::Capture);
        m_comboFrameType = CreateWindowExW(0, L"COMBOBOX", L"",
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
            x + lblW + 2, y - 2, w - lblW - 2 - fmtW - 2, 80, m_panelHwnd,
            (HMENU)(INT_PTR)ID_COMBO_FRAME_TYPE, GetModuleHandle(nullptr), nullptr);
        if (m_comboFrameType) {
            // Apply panel font immediately so items render at correct size
            HFONT hf = (HFONT)SendMessage(m_panelHwnd, WM_GETFONT, 0, 0);
            if (hf) SendMessage(m_comboFrameType, WM_SETFONT, (WPARAM)hf, FALSE);
            SendMessageW(m_comboFrameType, CB_ADDSTRING, 0, (LPARAM)L"Light");
            SendMessageW(m_comboFrameType, CB_ADDSTRING, 0, (LPARAM)L"Dark");
            SendMessageW(m_comboFrameType, CB_ADDSTRING, 0, (LPARAM)L"Flat");
            SendMessageW(m_comboFrameType, CB_ADDSTRING, 0, (LPARAM)L"Bias");
            SendMessage(m_comboFrameType, CB_SETCURSEL, 0, 0);
        }
        TagControl(m_comboFrameType, Section::Capture);
        m_comboCaptureFormat = CreateWindowExW(0, L"COMBOBOX", L"",
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
            x + w - fmtW, y - 2, fmtW, 80, m_panelHwnd,
            (HMENU)(INT_PTR)ID_COMBO_CAPTURE_FORMAT, GetModuleHandle(nullptr), nullptr);
        if (m_comboCaptureFormat) {
            HFONT hf = (HFONT)SendMessage(m_panelHwnd, WM_GETFONT, 0, 0);
            if (hf) SendMessage(m_comboCaptureFormat, WM_SETFONT, (WPARAM)hf, FALSE);
            SendMessageW(m_comboCaptureFormat, CB_ADDSTRING, 0, (LPARAM)L"SER");
            SendMessageW(m_comboCaptureFormat, CB_ADDSTRING, 0, (LPARAM)L"FITS");
            SendMessageW(m_comboCaptureFormat, CB_ADDSTRING, 0, (LPARAM)L"AVI");   // phase 147
            SendMessage(m_comboCaptureFormat, CB_SETCURSEL, m_ui.captureFormat, 0);
        }
        TagControl(m_comboCaptureFormat, Section::Capture);
        y += BH + 1;
    }
    // 2026-11-11: [TO SER] at the end of the folder row -- the recordings
    // it converts live in that folder, and SER or FITS is chosen just above.
    // 2026-11-10: [PLAY] before it, for looking through a SER from there.
    {
        const int serW = 64, playW = 48;
        m_editOutputDir = MakeEditBox(raduk::core::ToWide(raduk::core::Paths::Captures()).c_str(),
                                       x, y-1, w - serW - playW - 8, BH-2, ID_EDIT_OUTPUT_DIR);
        m_btnPlay  = MakeButton(L"PLAY", x + w - serW - playW - 4, y - 2, playW, BH, ID_BTN_PLAY);
        m_btnToSer = MakeButton(L"TO SER", x + w - serW, y - 2, serW, BH, ID_BTN_TO_SER);
    }
    SetWindowLong(m_editOutputDir, GWL_STYLE,
        GetWindowLong(m_editOutputDir, GWL_STYLE) & ~ES_NUMBER);
    y += BH + 1;
    {
        m_radioFrames = CreateWindowExW(0, L"BUTTON", L"Frames:",
            WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | WS_GROUP,
            x, y, 76, SH, m_panelHwnd,
            (HMENU)(INT_PTR)ID_RADIO_FRAMES, GetModuleHandle(nullptr), nullptr);
        m_editLimitFrames = MakeEditBox(L"1000", x+80, y-1, 70, BH-2, ID_EDIT_LIMIT_FRAMES);
        m_radioTime = CreateWindowExW(0, L"BUTTON", L"Sec:",
            WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
            x+162, y, 56, SH, m_panelHwnd,
            (HMENU)(INT_PTR)ID_RADIO_TIME, GetModuleHandle(nullptr), nullptr);
        m_editLimitTime = MakeEditBox(L"60", x+222, y-1, w-222, BH-2, ID_EDIT_LIMIT_TIME);
        SendMessage(m_radioFrames, BM_SETCHECK, BST_CHECKED, 0);
        y += BH + 2;
    }
    // 2026-12-06 (the owner): "Runs also needs to Run from output in real
    // simple ways like configure the number of Runs and go." How many,
    // then RUN: it records what is in the frame now, with the focus and
    // exposure it has, each run as long as the limit above. No GoTo and
    // no lock; pressed again it stops.
    {
        TagControl(MakeLabel(L"RUNS:", x, y, 76, SH), Section::Capture);
        m_editRunCount = MakeEditBox(m_ui.runCount.empty() ? L"5" : m_ui.runCount.c_str(),
                                     x+80, y-1, 70, BH-2, ID_EDIT_RUN_COUNT);
        TagControl(m_editRunCount, Section::Capture);
        m_btnRunsGo = MakeButton(L"RUN", x+162, y-2, w-162, BH, ID_BTN_RUNS_GO);
        TagControl(m_btnRunsGo, Section::Capture);
        SetRunsRunning(m_runsRunning, m_runsOrdinal);
        y += BH + 2;
    }
    // Quality gate row
    {
        TagControl(MakeLabel(L"MIN SEEING:", x, y, 100, SH), Section::Default);
        m_editGateThreshold = MakeEditBox(L"0.0", x+104, y-1, 56, BH-2, ID_EDIT_GATE_THRESHOLD);
        TagControl(MakeLabel(L"/10", x+164, y, 34, SH), Section::Default);
        m_btnGateEnable = CreateWindowExW(0, L"BUTTON", L"GATE",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            x+206, y, 70, SH, m_panelHwnd,
            (HMENU)(INT_PTR)ID_BTN_GATE_ENABLE, GetModuleHandle(nullptr), nullptr);
        SetWindowTheme(m_btnGateEnable, L"", L"");
        y += BH + 2;
    }

    // ── Phase 98: the recording timer ──────────────────────────
    //
    // The owner asked for a timer on the recording. One had been
    // WRITTEN -- UpdateCaptureStatus formats "REC mm:ss" and the
    // frames-against-limit line -- and it was dead twice over: it had
    // no callers at all, AND its first statement is
    // `if (!m_lblRecStatus) return;` while these two labels were
    // declared and never created. So it would have aborted on its
    // first line even if something had called it.
    //
    // That same dead function is also why the RECORD button stuck:
    // it is the only thing that invalidated the owner-drawn button on
    // a state change, so a run that stopped on its own frame limit
    // left the button showing STOP RECORDING forever. One dead
    // function, two reported symptoms.
    //
    // Both labels now exist, directly under the button they describe.
    m_lblRecStatus = MakeValueLabel(L"IDLE", x, y, w, SH + 4,
                                    ID_LBL_REC_STATUS);
    TagControl(m_lblRecStatus, Section::Capture);
    y += SH + 5;
    m_lblRecFrames = MakeValueLabel(L"", x, y, w, SH, ID_LBL_REC_FRAMES);
    TagControl(m_lblRecFrames, Section::Capture);
    y += SH + 2;
    // Phase 99's RAM line (the frame slots in use against the slots there
    // are) is drawn in the storage picture under NOTES since 2026-12-23.
    y += 1;
    } // end Capture

    // ── STILL IMAGE (TIFF) ───────────────────────────────────────
    // Phase 148. The owner, 2026-12-15: "TIFF should be a separate button
    // where you click it and it takes the picture ... because it is an
    // image and not a video it should be an entirely separate part of the
    // panel. Move Notes lower to make room". Its own section, under
    // CAPTURE and above NOTES, on the same tab.
    secC("STILL IMAGE (TIFF)", Section::Still);
    if (InTab(Section::Still)) {
        const int lblW = 58, btnW = 96;
        TagControl(MakeLabel(L"Data:", x, y, lblW, SH), Section::Still);
        m_comboTiffMode = CreateWindowExW(0, L"COMBOBOX", L"",
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
            x + lblW + 2, y - 2, w - lblW - 2 - btnW - 4, 80, m_panelHwnd,
            (HMENU)(INT_PTR)ID_COMBO_TIFF_MODE, GetModuleHandle(nullptr), nullptr);
        if (m_comboTiffMode) {
            HFONT hf = (HFONT)SendMessage(m_panelHwnd, WM_GETFONT, 0, 0);
            if (hf) SendMessage(m_comboTiffMode, WM_SETFONT, (WPARAM)hf, FALSE);
            SendMessageW(m_comboTiffMode, CB_ADDSTRING, 0, (LPARAM)L"RAW (as sent)");
            SendMessageW(m_comboTiffMode, CB_ADDSTRING, 0, (LPARAM)L"RGB (debayered)");
            SendMessage(m_comboTiffMode, CB_SETCURSEL, m_ui.tiffMode, 0);
        }
        TagControl(m_comboTiffMode, Section::Still);
        m_btnTakeTiff = MakeButton(L"TAKE TIFF", x + w - btnW, y - 2, btnW, BH, ID_BTN_TAKE_TIFF);
        TagControl(m_btnTakeTiff, Section::Still);
        y += BH + 1;
        m_lblTiffLast = MakeValueLabel(m_tiffLast.c_str(), x, y, w, SH, ID_LBL_TIFF_LAST);
        TagControl(m_lblTiffLast, Section::Still);
        y += SH + 3;
        SetTakeTiffEnabled(!m_status.recording);   // greyed if a video is already running
    } // end Still

    // ── NOTES ────────────────────────────────────────────────────
    secC("NOTES  (saved with profile)", Section::Notes);
    if (InTab(Section::Notes)) {
    m_editNotes = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL,
        x, y, w, 72, m_panelHwnd,
        (HMENU)(INT_PTR)ID_EDIT_NOTES, GetModuleHandle(nullptr), nullptr);
    TagControl(m_editNotes, Section::Notes);
    y += 72 + 4;
    // 2026-12-23: the storage picture in the open space under NOTES.
    y += 6;
    m_storagePanel = CreateWindowExW(0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE | SS_OWNERDRAW | SS_NOTIFY,
        x, y, w, kStorageH, m_panelHwnd, (HMENU)(INT_PTR)ID_STORAGE_PANEL,
        GetModuleHandle(nullptr), nullptr);
    TagControl(m_storagePanel, Section::Notes);
    y += kStorageH + 4;
    } // end Notes

    // ── DEW (2026-12-23): the Smart DewHeater Controller 2x ─────────
    secC("DEW HEATER", Section::Dew);
    if (InTab(Section::Dew)) {
        m_dewPanel = CreateWindowExW(0, L"STATIC", L"",
            WS_CHILD | WS_VISIBLE | SS_OWNERDRAW | SS_NOTIFY,
            x, y, w, kDewH, m_panelHwnd, (HMENU)(INT_PTR)ID_DEW_PANEL,
            GetModuleHandle(nullptr), nullptr);
        TagControl(m_dewPanel, Section::Dew);
        y += kDewH + 6;
        const int LW = 128;                       // the left column
        static const wchar_t* kModes[3] = { L"OFF", L"MANUAL", L"AUTO" };
        for (int h = 0; h < raduk::core::dew::kHeaters; ++h) {
            wchar_t t[32];
            swprintf(t, 32, L"%d  %hs", h + 1, m_dewHave && !m_dewPic.heater[h].name.empty()
                                                   ? m_dewPic.heater[h].name.c_str() : (h ? "CAMERA" : "RING"));
            TagControl(MakeLabel(t, x, y + (BH - SH) / 2, LW - 4, SH), Section::Dew);
            const int bw = (w - LW - 4) / 3;
            for (int m = 0; m < 3; ++m) {
                m_dewMode[h][m] = MakeButton(kModes[m], x + LW + m * (bw + 2), y, bw, BH,
                                             ID_DEW_MODE_FIRST + h * 3 + m);
                TagControl(m_dewMode[h][m], Section::Dew);
            }
            y += BH + 3;
            m_dewPowerLbl[h] = MakeLabel(L"POWER", x, y + (SL - SH) / 2, LW - 4, SH);
            m_dewPower[h] = MakeSlider(x + LW, y, w - LW, SL, 0, 100, m_dewPowerPct[h], ID_DEW_POWER_1 + h);
            SendMessage(m_dewPower[h], TBM_SETLINESIZE, 0, 5);
            SendMessage(m_dewPower[h], TBM_SETPAGESIZE, 0, 10);
            TagControls({ m_dewPowerLbl[h], m_dewPower[h] }, Section::Dew);
            y += SL + 3;
            m_dewAggrLbl[h] = MakeLabel(L"AUTO LEVEL", x, y + (SL - SH) / 2, LW - 4, SH);
            m_dewAggr[h] = MakeSlider(x + LW, y, w - LW, SL, 1, raduk::core::dew::kMaxAggression,
                                      m_dewAggrVal[h], ID_DEW_AGGR_1 + h);
            SendMessage(m_dewAggr[h], TBM_SETPAGESIZE, 0, 1);
            TagControls({ m_dewAggrLbl[h], m_dewAggr[h] }, Section::Dew);
            y += SL + 8;
        }
        m_dew12v = MakeButton(L"12 V OUTPUT: OFF", x, y, w, BH, ID_DEW_12V);
        TagControl(m_dew12v, Section::Dew);
        y += BH + 4;
        DewSyncControls();
    } // end Dew

    // Tag sections
    TagControls({ m_lblFocusPos, m_lblFocusTemp, m_lblFocusState, m_lblFocusLast }, Section::EAF);
    TagControls({ m_lblMountRA, m_lblMountDec,
                  m_lblMountTrack, m_lblMountControl }, Section::Mount);

    // Phase 120: RECORD is on every tab, at the foot of the panel, so
    // it is found in the same place with any tab open.
    {
        RECT pc = {};
        GetClientRect(m_panelHwnd, &pc);
        const int foot = (int)pc.bottom - (BH + 8) - Theme::Space::SM;
        const int ry = (foot > y + Theme::Space::SM) ? foot : y + Theme::Space::SM;
        m_btnRecord = MakeButton(L"\u25BA  RECORD", x, ry, w, BH+8, ID_BTN_RECORD);
        SetWindowTheme(m_btnRecord, L"", L"");
        y = ry + BH + 10;
    }

    m_contentBottom = y + 4;
    int totalH = m_contentBottom + 8;  // controls + dynamic GDI strip

    // ── Scroll bar setup ──────────────────────────────────────
    // During Create(), GetClientRect may return 0 height because the panel
    // hasn't been laid out yet. Fall back to the main window client height.
    {
        RECT cr; GetClientRect(m_panelHwnd, &cr);
        int panelH = cr.bottom;
        if (panelH < 1) {
            RECT mr; GetClientRect(m_mainHwnd, &mr);
            panelH = mr.bottom;
        }
        if (panelH < 1) panelH = 800; // safe fallback

        SCROLLINFO si = {};
        si.cbSize = sizeof(si);
        si.fMask  = SIF_RANGE | SIF_PAGE | SIF_POS;
        si.nMin   = 0;
        si.nMax   = totalH;
        si.nPage  = (UINT)panelH;
        si.nPos   = 0;
        SetScrollInfo(m_panelHwnd, SB_VERT, &si, TRUE);

        // Show scrollbar only when content exceeds panel height
        ShowScrollBar(m_panelHwnd, SB_VERT, totalH > panelH);

        // Always reset scroll offset on rebuild — controls start at y=4
        m_scrollY = 0;
    }

    UpdatePlanetLockUI();

    // Apply fonts to all newly created controls
    // Moved to Type::BODY with the taller rows above (phase 119). The
    // layout is still literal offsets, not measured, so a long label in
    // a fixed column can clip: that one is judged at a screen.
    HFONT hPanelFont = CreateFontW(-Theme::Type::STRONG, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Barlow Condensed");
    if (hPanelFont) {
        SendMessage(m_panelHwnd, WM_SETFONT, (WPARAM)hPanelFont, TRUE);
        EnumChildWindows(m_panelHwnd, [](HWND child, LPARAM lp) -> BOOL {
            SendMessage(child, WM_SETFONT, (WPARAM)lp, FALSE);
            return TRUE;
        }, (LPARAM)hPanelFont);
    }
    HFONT hHdrFont = CreateFontW(-Theme::Type::STRONG,
                                 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Barlow Condensed");
    if (hHdrFont) {
        for (HWND hdr : m_sectionHeaders)
            SendMessage(hdr, WM_SETFONT, (WPARAM)hHdrFont, FALSE);
        for (auto& kv : m_ctrlSection)
            if (kv.second == Section::Header)
                SendMessage(kv.first, WM_SETFONT, (WPARAM)hHdrFont, FALSE);
    }

    // Strip UxTheme from all buttons/edits/combos
    EnumChildWindows(m_panelHwnd, [](HWND child, LPARAM) -> BOOL {
        wchar_t cls[32] = {};
        GetClassNameW(child, cls, 32);
        if (wcscmp(cls, L"Button")   == 0 ||
            wcscmp(cls, L"Edit")     == 0 ||
            wcscmp(cls, L"ComboBox") == 0)
            SetWindowTheme(child, L"", L"");
        return TRUE;
    }, 0);

    // Re-push cached status strings — HWNDs are new after rebuild
    if (!m_lastGoToStatus.empty() && m_lblGoToStatus)
        SetWindowTextW(m_lblGoToStatus, m_lastGoToStatus.c_str());
    if (m_afRunning && m_btnAutofocus)
        SetWindowTextW(m_btnAutofocus, L"ABORT AF");

    // Re-populate profile combo — destroyed and recreated on every rebuild
    if (m_comboProfile && !m_cachedProfileNames.empty()) {
        SendMessageA(m_comboProfile, CB_RESETCONTENT, 0, 0);
        for (const auto& n : m_cachedProfileNames)
            SendMessageA(m_comboProfile, CB_ADDSTRING, 0, (LPARAM)n.c_str());
        SendMessage(m_comboProfile, CB_SETCURSEL, (WPARAM)m_cachedProfileIndex, 0);
    }

    // Same idea as the cached status strings above, for everything the
    // user typed or chose. Must come last: the controls have to exist.
    RestoreUi();
    SyncFromCamera();
}


// Phase 125. Scenarios press by the words on the button, upper case.
bool ControlPanel::PressByName(const std::string& name) {
    struct N { const char* name; int id; };
    static const N kNames[] = {
        { "RECORD",      ID_BTN_RECORD },
        { "AUTO FOCUS",  ID_BTN_AUTOFOCUS },
        { "AUTOFOCUS",   ID_BTN_AUTOFOCUS },
        { "AE AUTO",     ID_BTN_AE_AUTO },
        { "PLANET LOCK", ID_BTN_SYNC },
        { "POINT SOLVE", ID_BTN_SOLVE_SYNC },
        { "STOP",        ID_BTN_MOUNT_STOP },
        { "TRACKING",    ID_BTN_TRACKING },
        { "FOCUS STOP",  ID_BTN_FOCUS_STOP },
    };
    for (const N& n : kNames)
        if (_stricmp(n.name, name.c_str()) == 0)
            return HandleCommand(MAKEWPARAM(n.id, BN_CLICKED),
                                 (LPARAM)GetDlgItem(m_panelHwnd, n.id));
    return false;
}

bool ControlPanel::OpenTabByName(const std::string& name) {
    static const char* kTabNames[kTabCount] = { "CAMERA", "FOCUS", "MOUNT", "OUTPUT", "DEW" };
    for (int i = 0; i < kTabCount; ++i)
        if (_stricmp(kTabNames[i], name.c_str()) == 0) { SetTab(i); return true; }
    return false;
}

// ── 2026-12-23: the USB block, drawn ─────────────────────────────
// The owner: "update the USB activity panel with graphic representations".
// From core/UsbTelemetry.h UsbPicture: the advice with its tone, the
// camera's stream as a bar against its link with the USB % ceiling
// marked, then each controller as a trunk with a branch to each device,
// a tick on the branch for each hub it is behind, a speed badge, and its
// flag. Night vision through Theme like every other control.
namespace {
COLORREF UsbMix(COLORREF a, COLORREF b, double t) {
    auto m = [t](int x, int y) { return (BYTE)std::lround(x + (y - x) * t); };
    return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
}
void UsbFill(HDC dc, int l, int t, int r, int b, COLORREF c) {
    RECT rc = { l, t, r, b };
    if (r > l && b > t) FillRect(dc, &rc, Theme::Brush(c));
}
void UsbFrame(HDC dc, int l, int t, int r, int b, COLORREF c) {
    RECT rc = { l, t, r, b };
    if (r > l && b > t) FrameRect(dc, &rc, Theme::Brush(c));
}
int UsbText(HDC dc, HFONT f, COLORREF c, const std::string& s, int l, int t, int r, int b, UINT fmt) {
    HGDIOBJ old = SelectObject(dc, f);
    SetTextColor(dc, Theme::NV(c));
    RECT rc = { l, t, r, b };
    const std::wstring w = raduk::core::ToWide(s);
    const int h = DrawTextW(dc, w.c_str(), -1, &rc, fmt | DT_NOPREFIX);
    SelectObject(dc, old);
    return h;
}
int UsbTextWidth(HDC dc, HFONT f, const std::string& s) {
    HGDIOBJ old = SelectObject(dc, f);
    RECT rc = { 0, 0, 2000, 100 };
    const std::wstring w = raduk::core::ToWide(s);
    DrawTextW(dc, w.c_str(), -1, &rc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    return rc.right - rc.left;
}
COLORREF UsbToneRgb(raduk::core::usb::Tone t) {
    using T = raduk::core::usb::Tone;
    return t == T::Bad ? Theme::Rgb::RED : t == T::Caution ? Theme::Rgb::AMBER
         : t == T::Good ? Theme::Rgb::GREEN : t == T::Normal ? Theme::Rgb::TEXT : Theme::Rgb::TEXT_DIM;
}
// A small drawing of what the device is, in a 14 x 12 box at (x, y).
void UsbGlyph(HDC dc, raduk::core::usb::Role r, int x, int y, COLORREF c) {
    using R = raduk::core::usb::Role;
    HPEN pen = CreatePen(PS_SOLID, 1, Theme::NV(c));
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    switch (r) {
        case R::Camera:     // a body and its lens
            Rectangle(dc, x, y + 3, x + 11, y + 12);
            Ellipse(dc, x + 3, y + 5, x + 9, y + 11);
            Rectangle(dc, x + 11, y + 5, x + 14, y + 10);
            break;
        case R::Focuser:    // a knob with its grip
            Ellipse(dc, x + 1, y + 1, x + 12, y + 12);
            Ellipse(dc, x + 4, y + 4, x + 9, y + 9);
            break;
        case R::Mount:      // a head on a tripod
            Rectangle(dc, x + 4, y, x + 10, y + 4);
            MoveToEx(dc, x + 7, y + 4, nullptr); LineTo(dc, x + 1, y + 12);
            MoveToEx(dc, x + 7, y + 4, nullptr); LineTo(dc, x + 13, y + 12);
            MoveToEx(dc, x + 7, y + 4, nullptr); LineTo(dc, x + 7, y + 12);
            break;
        case R::Storage:    // a drum
            Ellipse(dc, x + 1, y, x + 13, y + 4);
            MoveToEx(dc, x + 1, y + 2, nullptr); LineTo(dc, x + 1, y + 10);
            MoveToEx(dc, x + 12, y + 2, nullptr); LineTo(dc, x + 12, y + 10);
            Arc(dc, x + 1, y + 8, x + 13, y + 12, x + 1, y + 10, x + 13, y + 10);
            break;
        case R::Keyboard:   // keys
            Rectangle(dc, x, y + 3, x + 14, y + 11);
            for (int k = 0; k < 4; ++k) SetPixel(dc, x + 3 + k * 3, y + 6, Theme::NV(c));
            MoveToEx(dc, x + 4, y + 8, nullptr); LineTo(dc, x + 10, y + 8);
            break;
        case R::Mouse:
            Ellipse(dc, x + 3, y + 1, x + 11, y + 12);
            MoveToEx(dc, x + 7, y + 1, nullptr); LineTo(dc, x + 7, y + 5);
            break;
        case R::Serial:     // a plug
            Rectangle(dc, x + 2, y + 4, x + 12, y + 11);
            MoveToEx(dc, x + 5, y + 1, nullptr); LineTo(dc, x + 5, y + 4);
            MoveToEx(dc, x + 9, y + 1, nullptr); LineTo(dc, x + 9, y + 4);
            break;
        default:
            Ellipse(dc, x + 3, y + 3, x + 10, y + 10);
            break;
    }
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}
COLORREF UsbSevRgb(raduk::core::usb::Sev s) {
    using S = raduk::core::usb::Sev;
    return s == S::Act ? Theme::Rgb::RED : s == S::Watch ? Theme::Rgb::AMBER : Theme::Rgb::TEXT;
}
} // namespace

void ControlPanel::DrawUsbPanel(const DRAWITEMSTRUCT* dis) {
    namespace usb = raduk::core::usb;
    const RECT rcAll = dis->rcItem;
    const int W = rcAll.right - rcAll.left, H = rcAll.bottom - rcAll.top;
    if (W <= 0 || H <= 0) return;
    HDC dc = CreateCompatibleDC(dis->hDC);
    HBITMAP bmp = CreateCompatibleBitmap(dis->hDC, W, H);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    UsbFill(dc, 0, 0, W, H, Theme::Rgb::DEEP);

    auto font = [](int px, bool bold, const wchar_t* face) {
        return CreateFontW(-px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    };
    HFONT fBody = font(15, false, Theme::FONT_LABEL);
    HFONT fBold = font(15, true, Theme::FONT_LABEL);
    HFONT fMono = font(10, true, Theme::FONT_DATA);
    const UINT one = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS;
    const int R = 17;   // one device row
    int y = 2;

    if (!m_usbHave) {
        UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, "USB: looking at what is plugged in...", 4, y, W - 2, y + R, one | DT_LEFT);
    } else {
        const usb::UsbPicture& p = m_usbPic;
        // The advice: a dot in its tone, the sentence wrapped (two lines at most).
        const COLORREF adv = UsbToneRgb(p.adviceTone);
        UsbFill(dc, 4, y + 5, 11, y + 12, adv);
        RECT calc = { 0, 0, W - 18, 1000 };
        {
            HGDIOBJ o = SelectObject(dc, fBody);
            const std::wstring w = raduk::core::ToWide(p.advice);
            DrawTextW(dc, w.c_str(), -1, &calc, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(dc, o);
        }
        const int advH = (std::min)((int)(calc.bottom - calc.top), 2 * R);
        UsbText(dc, fBody, adv, p.advice, 16, y, W - 2, y + advH, DT_WORDBREAK | DT_END_ELLIPSIS | DT_LEFT);
        y += advH + 3;
        std::string sum = p.summary;
        if (p.emulator) sum += "  (emulator: the camera is simulated, not on USB)";
        UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, sum, 4, y, W - 2, y + R, one | DT_LEFT);
        y += R;

        // The camera's stream against its link, the USB % ceiling marked.
        if (p.haveStream && p.linkMBs > 0) {
            UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, p.streamText, 4, y, W - 2, y + R, one | DT_LEFT);
            y += R;
            const int bx0 = 4, bx1 = W - 4, bh = 8;
            const double full = (std::max)(p.linkMBs, p.needMBs);
            auto X = [&](double v) { return bx0 + (int)std::lround((bx1 - bx0) * (std::min)(1.0, v / full)); };
            UsbFill(dc, bx0, y, bx1, y + bh, Theme::Rgb::PANEL);
            const COLORREF fc = p.needMBs > p.ceilingMBs ? Theme::Rgb::RED
                              : p.needMBs > 0.9 * p.ceilingMBs ? Theme::Rgb::AMBER : Theme::Rgb::ACCENT;
            UsbFill(dc, bx0, y, X(p.needMBs), y + bh, fc);
            UsbFrame(dc, bx0, y, bx1, y + bh, Theme::Rgb::BORDER);
            if (p.usbPercent > 0 && p.usbPercent < 100) {
                const int xc = X(p.ceilingMBs);
                UsbFill(dc, xc - 1, y - 3, xc + 1, y + bh + 3, Theme::Rgb::AMBER);
            }
            y += bh + 5;
        }

        // Controllers and their devices.
        size_t total = 0, drawn = 0;
        for (const auto& c : p.ctrls) total += c.devices.size() + 1;
        total += p.gone.size();
        bool cut = false;
        for (const auto& c : p.ctrls) {
            if (y + 2 * R > H) { cut = true; break; }
            // The controller: a block, its number, its name.
            UsbFill(dc, 4, y + 3, 14, y + R - 3, Theme::Rgb::ACCENT);
            const std::string cn = "C" + std::to_string(c.index);
            UsbText(dc, fBold, Theme::Rgb::TEXT, cn, 18, y, 44, y + R, one | DT_LEFT);
            UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, c.name, 44, y, W - 2, y + R, one | DT_LEFT);
            ++drawn;
            const int trunkTop = y + R - 3;
            y += R;
            int lastMid = trunkTop;
            for (size_t k = 0; k < c.devices.size(); ++k) {
                if (y + R > H - (k + 1 < c.devices.size() ? R : 0)) { cut = true; break; }
                const usb::PicDevice& d = c.devices[k];
                const int mid = y + R / 2;
                lastMid = mid;
                // Branch off the trunk, a tick for each hub on the way.
                const int bx = 9, ex = 20 + d.hubs * 9;
                UsbFill(dc, bx, mid, ex, mid + 1, Theme::Rgb::BORDER);
                for (int h = 0; h < d.hubs; ++h) {
                    const int hx = 17 + h * 9;
                    UsbFrame(dc, hx - 2, mid - 3, hx + 3, mid + 4, Theme::Rgb::TEXT_DIM);
                }
                // A flag: a bar down the row's left edge.
                const COLORREF sc = UsbSevRgb(d.sev);
                int x = ex + 2;
                if (d.sev >= usb::Sev::Watch) UsbFill(dc, x, y + 2, x + 2, y + R - 2, sc);
                x += 4;
                // The speed badge.
                const int bw = 66;
                const COLORREF badge = d.slowForIt ? Theme::Rgb::AMBER
                                     : d.speedTier == 3 ? Theme::Rgb::GREEN
                                     : d.speedTier == 2 ? Theme::Rgb::ACCENT
                                     : Theme::Rgb::TEXT_DIM;
                if (!d.speed.empty()) {
                    if (d.speedTier >= 2 || d.slowForIt) UsbFill(dc, x, y + 2, x + bw, y + R - 2, UsbMix(Theme::Rgb::DEEP, badge, 0.35));
                    UsbFrame(dc, x, y + 2, x + bw, y + R - 2, badge);
                    UsbText(dc, fMono, badge, d.speed, x, y + 2, x + bw, y + R - 2, one | DT_CENTER);
                }
                x += bw + 5;
                // What it is, drawn; the app's own devices in the signal colour.
                const bool ours = d.detail.find("in use") != std::string::npos;
                const COLORREF gc = d.sev >= usb::Sev::Watch ? sc : ours ? Theme::Rgb::ACCENT : Theme::Rgb::TEXT_DIM;
                UsbGlyph(dc, d.role, x, y + 2, gc);
                x += 19;
                // Role, name, what it is to the app; the flag's words at the right.
                const COLORREF rc = d.sev >= usb::Sev::Watch ? sc : Theme::Rgb::TEXT;
                const int rw = UsbTextWidth(dc, fBold, d.roleText);
                UsbText(dc, fBold, rc, d.roleText, x, y, x + rw + 1, y + R, one | DT_LEFT);
                x += rw + 6;
                int right = W - 2;
                std::string tail = !d.tag.empty() ? d.tag : d.detail;
                if (!tail.empty()) {
                    const int tw = (std::min)(UsbTextWidth(dc, fBody, tail), (W - x) / 2);
                    UsbText(dc, fBody, !d.tag.empty() && d.sev >= usb::Sev::Watch ? sc : Theme::Rgb::TEXT_DIM, tail,
                            right - tw, y, right, y + R, one | DT_RIGHT);
                    right -= tw + 6;
                }
                UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, d.name, x, y, right, y + R, one | DT_LEFT);
                y += R;
                ++drawn;
            }
            UsbFill(dc, 9, trunkTop, 10, lastMid + 1, Theme::Rgb::BORDER);
            if (cut) break;
            y += 2;
        }
        for (const auto& g : p.gone) {
            if (cut || y + R > H) { cut = true; break; }
            UsbText(dc, fBold, Theme::Rgb::AMBER, "GONE", 6, y, 44, y + R, one | DT_LEFT);
            UsbGlyph(dc, g.role, 46, y + 2, Theme::Rgb::AMBER);
            UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, g.roleText + "  " + g.name + "  unplugged " + g.goneAgo,
                    66, y, W - 2, y + R, one | DT_LEFT);
            y += R;
            ++drawn;
        }
        if (cut && drawn < total) {
            char b[96];
            snprintf(b, sizeof(b), "+%zu more: see the log's [USB] lines", total - drawn);
            UsbFill(dc, 0, H - R, W, H, Theme::Rgb::DEEP);
            UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, b, 4, H - R, W - 2, H, one | DT_LEFT);
        }
    }

    BitBlt(dis->hDC, rcAll.left, rcAll.top, W, H, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    DeleteObject(fBody); DeleteObject(fBold); DeleteObject(fMono);
}


// ── 2026-12-23: the DEW tab ──────────────────────────────────────
// The owner: "build a heater control panel into the tabs. It needs to
// control this [the Celestron Smart DewHeater Controller 2x], which will
// have a dew ring." The block is core/DewView.h's Picture: the link, the
// air, then the temperatures on one strip -- red below the dew point,
// amber just above it, green where a ring keeps the glass dry -- with the
// air and each ring marked on it; each heater's power as a bar; the
// supply and the 12 V jack; one line of advice. The buttons and sliders
// under it only ask: main.cpp sends, the next poll redraws.
namespace {
COLORREF DewToneRgb(raduk::core::dew::Tone t) {
    using T = raduk::core::dew::Tone;
    return t == T::Bad ? Theme::Rgb::RED : t == T::Caution ? Theme::Rgb::AMBER
         : t == T::Good ? Theme::Rgb::GREEN : Theme::Rgb::TEXT_DIM;
}
} // namespace

void ControlPanel::SetDewPicture(const raduk::core::dew::Picture& p) {
    if (m_dewHave && p == m_dewPic) return;   // most polls change nothing on screen
    m_dewPic = p;
    m_dewHave = true;
    for (int h = 0; h < raduk::core::dew::kHeaters; ++h) {
        const auto& v = p.heater[h];
        if (!v.present) continue;
        // The controller's own values become what MANUAL and AUTO send.
        if (v.mode == raduk::core::dew::Mode::Manual && !v.off) m_dewPowerPct[h] = v.percent;
        if (v.mode == raduk::core::dew::Mode::Auto && v.aggression >= 1) m_dewAggrVal[h] = v.aggression;
    }
    if (m_dewPanel) InvalidateRect(m_dewPanel, nullptr, FALSE);
    DewSyncControls();
}

bool ControlPanel::DewModeActive(int id) const {
    if (id < ID_DEW_MODE_FIRST || id > ID_DEW_MODE_LAST || !m_dewHave || !m_dewPic.connected) return false;
    const int h = (id - ID_DEW_MODE_FIRST) / 3, m = (id - ID_DEW_MODE_FIRST) % 3;
    const auto& v = m_dewPic.heater[h];
    if (!v.present) return false;
    using M = raduk::core::dew::Mode;
    return m == 0 ? (v.mode == M::Manual && v.off)
         : m == 1 ? (v.mode == M::Manual && !v.off)
         :          v.mode == M::Auto;
}

void ControlPanel::DewSyncControls() {
    const bool on = m_dewHave && m_dewPic.connected;
    for (int h = 0; h < raduk::core::dew::kHeaters; ++h) {
        const bool here = on && m_dewPic.heater[h].present;
        for (HWND b : m_dewMode[h]) if (b) { EnableWindow(b, here); InvalidateRect(b, nullptr, FALSE); }
        if (m_dewPower[h]) {
            EnableWindow(m_dewPower[h], here);
            if (m_draggingSlider != m_dewPower[h]) SendMessage(m_dewPower[h], TBM_SETPOS, TRUE, m_dewPowerPct[h]);
        }
        if (m_dewAggr[h]) {
            EnableWindow(m_dewAggr[h], here);
            if (m_draggingSlider != m_dewAggr[h]) SendMessage(m_dewAggr[h], TBM_SETPOS, TRUE, m_dewAggrVal[h]);
        }
        wchar_t t[32];
        if (m_dewPowerLbl[h]) { swprintf(t, 32, L"POWER  %d %%", m_dewPowerPct[h]); SetWindowTextW(m_dewPowerLbl[h], t); }
        if (m_dewAggrLbl[h]) { swprintf(t, 32, L"AUTO LEVEL  %d", m_dewAggrVal[h]); SetWindowTextW(m_dewAggrLbl[h], t); }
    }
    if (m_dew12v) {
        EnableWindow(m_dew12v, on && m_dewPic.haveOut12);
        SetWindowTextW(m_dew12v, m_dewPic.out12On ? L"12 V OUTPUT: ON  (press to turn off)"
                                                  : L"12 V OUTPUT: OFF  (press to turn on)");
    }
}

bool ControlPanel::HandleDewCommand(int id) {
    using K = raduk::core::dew::Command::Kind;
    if (id >= ID_DEW_MODE_FIRST && id <= ID_DEW_MODE_LAST) {
        const int h = (id - ID_DEW_MODE_FIRST) / 3, m = (id - ID_DEW_MODE_FIRST) % 3;
        if (m == 0) DewSend({ K::Off, h, 0 });
        else if (m == 1) DewSend({ K::Manual, h, m_dewPowerPct[h] > 0 ? m_dewPowerPct[h] : 50 });
        else DewSend({ K::Auto, h, m_dewAggrVal[h] });
        return true;
    }
    if (id == ID_DEW_12V) {
        DewSend({ K::Out12, 0, m_dewPic.out12On ? 0 : 1 });
        return true;
    }
    return false;
}

// A slider sends once, when it is let go (or stepped by a key): a heater
// is not a preview, and a drag would be a dozen AUX writes.
bool ControlPanel::HandleDewScroll(HWND slider, int action) {
    using K = raduk::core::dew::Command::Kind;
    for (int h = 0; h < raduk::core::dew::kHeaters; ++h) {
        const bool power = slider && slider == m_dewPower[h], aggr = slider && slider == m_dewAggr[h];
        if (!power && !aggr) continue;
        const int pos = (int)SendMessage(slider, TBM_GETPOS, 0, 0);
        if (action == TB_THUMBTRACK) m_draggingSlider = slider;
        else if (action == TB_ENDTRACK) m_draggingSlider = nullptr;
        if (power) m_dewPowerPct[h] = pos; else m_dewAggrVal[h] = pos;
        wchar_t t[32];
        if (power && m_dewPowerLbl[h]) { swprintf(t, 32, L"POWER  %d %%", pos); SetWindowTextW(m_dewPowerLbl[h], t); }
        if (aggr && m_dewAggrLbl[h]) { swprintf(t, 32, L"AUTO LEVEL  %d", pos); SetWindowTextW(m_dewAggrLbl[h], t); }
        // TB_ENDTRACK follows every drag and every key step: one send.
        if (action == TB_ENDTRACK) {
            if (power) DewSend({ pos > 0 ? K::Manual : K::Off, h, pos });
            else DewSend({ K::Auto, h, pos });
        }
        return true;
    }
    return false;
}

bool ControlPanel::PressDew(const std::string& what) {
    if (_stricmp(what.c_str(), "12V") == 0) { HandleDewCommand(ID_DEW_12V); return true; }
    int h = 0; char mode[16] = {}; int val = -1;
    const int n = sscanf_s(what.c_str(), "%d %15s %d", &h, mode, (unsigned)sizeof mode, &val);
    if (n < 2 || h < 1 || h > raduk::core::dew::kHeaters) return false;
    --h;
    if (_stricmp(mode, "OFF") == 0) { HandleDewCommand(ID_DEW_MODE_FIRST + h * 3); return true; }
    if (_stricmp(mode, "MANUAL") == 0) {
        if (n == 3) m_dewPowerPct[h] = std::clamp(val, 0, 100);
        HandleDewCommand(ID_DEW_MODE_FIRST + h * 3 + 1);
        return true;
    }
    if (_stricmp(mode, "AUTO") == 0) {
        if (n == 3) m_dewAggrVal[h] = std::clamp(val, 1, raduk::core::dew::kMaxAggression);
        HandleDewCommand(ID_DEW_MODE_FIRST + h * 3 + 2);
        return true;
    }
    return false;
}

void ControlPanel::DrawDewPanel(const DRAWITEMSTRUCT* dis) {
    namespace dew = raduk::core::dew;
    const RECT rcAll = dis->rcItem;
    const int W = rcAll.right - rcAll.left, H = rcAll.bottom - rcAll.top;
    if (W <= 0 || H <= 0) return;
    HDC dc = CreateCompatibleDC(dis->hDC);
    HBITMAP bmp = CreateCompatibleBitmap(dis->hDC, W, H);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    UsbFill(dc, 0, 0, W, H, Theme::Rgb::DEEP);

    auto font = [](int px, bool bold, const wchar_t* face) {
        return CreateFontW(-px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    };
    HFONT fBody = font(15, false, Theme::FONT_LABEL);
    HFONT fBold = font(15, true, Theme::FONT_LABEL);
    HFONT fMono = font(10, true, Theme::FONT_DATA);
    const UINT one = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS;
    const int R = 18;
    int y = 2;
    const dew::Picture& p = m_dewPic;

    // The link: a dot in its tone and where the controller is.
    UsbFill(dc, 4, y + 5, 11, y + 12, m_dewHave ? DewToneRgb(p.linkTone) : Theme::Rgb::TEXT_DIM);
    UsbText(dc, fBold, Theme::Rgb::TEXT, "SMART DEWHEATER 2x", 16, y, W - 2, y + R, one | DT_LEFT);
    const int lw = UsbTextWidth(dc, fBold, "SMART DEWHEATER 2x") + 24;
    UsbText(dc, fBody, m_dewHave ? DewToneRgb(p.linkTone) : Theme::Rgb::TEXT_DIM,
            m_dewHave ? p.linkText : std::string("looking for the controller..."),
            lw, y, W - 2, y + R, one | DT_LEFT);
    y += R + 2;

    auto advice = [&](int top) {
        if (p.advice.empty()) return;
        const COLORREF c = DewToneRgb(p.adviceTone);
        UsbFill(dc, 4, top + 5, 11, top + 12, c);
        UsbText(dc, fBody, c, p.advice, 16, top, W - 2, (std::min)(H - 2, top + 2 * R),
                DT_WORDBREAK | DT_END_ELLIPSIS | DT_LEFT);
    };

    if (!m_dewHave || !p.connected) {
        static const char* kHow[] = {
            "Plug the controller's USB-C into this PC and power it from 12 V.",
            "It is found by its USB id; set DewHeaterPort in rig.ini to pin a COM port.",
            "Close CPWI or any ASCOM driver that holds its port.",
            "Unplugged, it keeps heating on its own settings.",
        };
        for (const char* s : kHow) {
            UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, s, 16, y, W - 2, y + R, one | DT_LEFT);
            y += R;
        }
        advice(y + 6);
    } else {
        // The air.
        UsbText(dc, fBody, DewToneRgb(p.envTone), p.envText, 4, y, W - 2, y + R, one | DT_LEFT);
        y += R + 2;

        // The strip: numbers over the ring marks, the bar, the scale under it.
        const int sx0 = 8, sx1 = W - 8, top = y + 12, bh = 16;
        const double lo = p.stripLoC, hi = p.stripHiC;
        auto X = [&](double c) { return sx0 + (int)std::lround((sx1 - sx0) * std::clamp((c - lo) / (hi - lo), 0.0, 1.0)); };
        if (p.haveEnv) {
            const int xd = X(p.dewC), xn = X(p.dewC + dew::kNearDewC);
            UsbFill(dc, sx0, top, xd, top + bh, UsbMix(Theme::Rgb::DEEP, Theme::Rgb::RED, 0.45));
            UsbFill(dc, xd, top, xn, top + bh, UsbMix(Theme::Rgb::DEEP, Theme::Rgb::AMBER, 0.40));
            UsbFill(dc, xn, top, sx1, top + bh, UsbMix(Theme::Rgb::DEEP, Theme::Rgb::GREEN, 0.30));
        } else {
            UsbFill(dc, sx0, top, sx1, top + bh, Theme::Rgb::PANEL);
        }
        UsbFrame(dc, sx0, top, sx1, top + bh, Theme::Rgb::BORDER);
        // The scale: a tick each degree, a number every 2 (5 on a wide strip).
        const int step = (hi - lo) > 24 ? 5 : 2;
        for (int c = (int)std::ceil(lo); c <= (int)std::floor(hi); ++c) {
            const int xc = X(c);
            const bool major = (c % step) == 0;
            UsbFill(dc, xc, top + bh, xc + 1, top + bh + (major ? 4 : 2), Theme::Rgb::BORDER);
            if (major) {
                char t[8]; snprintf(t, sizeof t, "%d", c);
                UsbText(dc, fMono, Theme::Rgb::TEXT_DIM, t, xc - 15, top + bh + 3, xc + 15, top + bh + 15, one | DT_CENTER);
            }
        }
        if (p.haveEnv) {
            const int xd = X(p.dewC), xa = X(p.airC);
            UsbFill(dc, xd - 1, top - 3, xd + 1, top + bh + 3, Theme::Rgb::TEXT);   // the dew point
            UsbText(dc, fMono, Theme::Rgb::TEXT, "DEW", xd - 30, top - 13, xd - 3, top - 1, one | DT_RIGHT);
            UsbFill(dc, xa, top + 2, xa + 1, top + bh - 2, Theme::Rgb::TEXT_DIM);  // the air
            // Its label goes on the side no ring mark is close to.
            bool ringRight = false;
            for (int h = 0; h < dew::kHeaters; ++h)
                if (p.heater[h].present && p.heater[h].haveRing) {
                    const int xr = X(p.heater[h].ringC);
                    if (xr >= xa - 4 && xr <= xa + 36) ringRight = true;
                }
            if (ringRight && xa - 36 > sx0)
                UsbText(dc, fMono, Theme::Rgb::TEXT_DIM, "AIR", xa - 36, top + 1, xa - 3, top + bh - 1, one | DT_RIGHT);
            else
                UsbText(dc, fMono, Theme::Rgb::TEXT_DIM, "AIR", xa + 3, top + 1, xa + 40, top + bh - 1, one | DT_LEFT);
        }
        for (int h = 0; h < dew::kHeaters; ++h) {
            const auto& v = p.heater[h];
            if (!v.present || !v.haveRing) continue;
            const int xr = X(v.ringC);
            const COLORREF base = v.haveMargin ? DewToneRgb(v.tone) : Theme::Rgb::ACCENT;
            const COLORREF c = Theme::NV(base);
            HPEN pen = CreatePen(PS_SOLID, 1, c);
            HBRUSH br = CreateSolidBrush(c);
            HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, br);
            POINT tri[3] = { { xr - 5, top - 1 }, { xr + 5, top - 1 }, { xr, top + 7 } };
            Polygon(dc, tri, 3);
            SelectObject(dc, ob); SelectObject(dc, op);
            DeleteObject(br); DeleteObject(pen);
            UsbFill(dc, xr, top + 6, xr + 1, top + bh, base);
            UsbText(dc, fMono, base, v.name, xr + 7, top - 13, xr + 90, top - 1, one | DT_LEFT);
        }
        y = top + bh + 18;

        // Each heater: its name and mode, the watts, a power bar, what it means.
        for (int h = 0; h < dew::kHeaters; ++h) {
            const auto& v = p.heater[h];
            char t[64]; snprintf(t, sizeof t, "HEATER %d  %s", h + 1, v.name.c_str());
            UsbText(dc, fBold, Theme::Rgb::TEXT, t, 4, y, 170, y + R, one | DT_LEFT);
            const COLORREF mc = v.mode == dew::Mode::Shorted ? Theme::Rgb::RED
                              : v.off ? Theme::Rgb::TEXT_DIM : Theme::Rgb::ACCENT;
            UsbText(dc, fBold, mc, v.modeText, 170, y, W / 2 + 40, y + R, one | DT_LEFT);
            if (v.present) {
                snprintf(t, sizeof t, "%.1f W", v.watts);
                UsbText(dc, fBody, Theme::Rgb::TEXT, t, W / 2, y, W - 4, y + R, one | DT_RIGHT);
            }
            y += R;
            const int bx0 = 4, bx1 = W - 4, bb = 7;
            UsbFill(dc, bx0, y, bx1, y + bb, Theme::Rgb::PANEL);
            if (v.present && v.percent > 0)
                UsbFill(dc, bx0, y, bx0 + (bx1 - bx0) * v.percent / 100, y + bb,
                        v.mode == dew::Mode::Shorted ? Theme::Rgb::RED : Theme::Rgb::ACCENT);
            UsbFrame(dc, bx0, y, bx1, y + bb, Theme::Rgb::BORDER);
            y += bb + 2;
            UsbText(dc, fBody, DewToneRgb(v.tone), v.text, 4, y, W - 2, y + R, one | DT_LEFT);
            y += R + 4;
        }

        // The 12 V jack and the supply.
        UsbText(dc, fBody, p.out12On ? Theme::Rgb::TEXT : Theme::Rgb::TEXT_DIM, p.out12Text, 4, y, W / 2, y + R, one | DT_LEFT);
        UsbText(dc, fBody, DewToneRgb(p.supplyTone), p.supplyText, W / 2, y, W - 4, y + R, one | DT_RIGHT);
        y += R + 2;
        advice(y);
    }

    BitBlt(dis->hDC, rcAll.left, rcAll.top, W, H, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    DeleteObject(fBody); DeleteObject(fBold); DeleteObject(fMono);
}

// ── 2026-12-23: the storage picture under NOTES, drawn ─────────────
// The owner: "a graphical view in this open space here of the storage
// that is available". From core/StorageView.h: the capture drive as a
// bar (used, then the CAPTURE plan laid on the free part, then free),
// with ticks where 100 GB and 20 GB would be left; the recording time
// the stream as it is now has left; the plan's size and whether it fits;
// then the other fixed drives, smaller.
void ControlPanel::DrawStoragePanel(const DRAWITEMSTRUCT* dis) {
    namespace st = raduk::core::storage;
    const RECT rcAll = dis->rcItem;
    const int W = rcAll.right - rcAll.left, H = rcAll.bottom - rcAll.top;
    if (W <= 0 || H <= 0) return;
    HDC dc = CreateCompatibleDC(dis->hDC);
    HBITMAP bmp = CreateCompatibleBitmap(dis->hDC, W, H);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    UsbFill(dc, 0, 0, W, H, Theme::Rgb::DEEP);
    auto font = [](int px, bool bold, const wchar_t* face) {
        return CreateFontW(-px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    };
    HFONT fBody = font(15, false, Theme::FONT_LABEL);
    HFONT fBold = font(15, true, Theme::FONT_LABEL);
    HFONT fBig  = font(26, true, Theme::FONT_LABEL);
    HFONT fHead = font(12, true, Theme::FONT_LABEL);
    const UINT one = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS;
    auto toneRgb = [](st::Tone t) {
        return t == st::Tone::Bad ? Theme::Rgb::RED : t == st::Tone::Caution ? Theme::Rgb::AMBER
             : t == st::Tone::Dim ? Theme::Rgb::TEXT_DIM : Theme::Rgb::GREEN;
    };
    int y = 2;
    UsbText(dc, fHead, Theme::Rgb::TEXT_DIM, "STORAGE", 4, y, W - 2, y + 14, one | DT_LEFT);
    y += 18;
    if (!m_storageHave) {
        UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, "Reading the drives...", 4, y, W - 2, y + 18, one | DT_LEFT);
    } else {
        const st::Picture& p = m_storagePic;
        if (p.haveCapture) {
            // The capture drive: a drum, its letter large, what is free.
            UsbGlyph(dc, raduk::core::usb::Role::Storage, 4, y + 8, Theme::Rgb::ACCENT);
            const std::string letter = std::string(1, p.cap.letter) + ":";
            UsbText(dc, fBig, Theme::Rgb::TEXT, letter, 24, y, 70, y + 30, one | DT_LEFT);
            UsbText(dc, fHead, Theme::Rgb::TEXT_DIM, "CAPTURE DRIVE", 66, y + 2, W / 2, y + 16, one | DT_LEFT);
            UsbText(dc, fBold, toneRgb(p.cap.tone), p.cap.freeText, W / 2, y, W - 4, y + 16, one | DT_RIGHT);
            UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, p.cap.totalText, W / 2, y + 15, W - 4, y + 31, one | DT_RIGHT);
            y += 34;
            // The bar: used, the plan, free.
            const int bx0 = 4, bx1 = W - 4, bh = 22;
            auto X = [&](double f) { return bx0 + (int)std::lround((bx1 - bx0) * (std::max)(0.0, (std::min)(1.0, f))); };
            UsbFill(dc, bx0, y, bx1, y + bh, Theme::Rgb::PANEL);
            const int xu = X(p.cap.usedFrac);
            UsbFill(dc, bx0, y, xu, y + bh, UsbMix(Theme::Rgb::PANEL, Theme::Rgb::TEXT_DIM, 0.55));
            if (p.havePlan) {
                const COLORREF pc = toneRgb(p.planTone);
                const int xp = X(p.cap.usedFrac + p.planFrac);
                UsbFill(dc, xu, y + 3, (std::max)(xp, xu + 2), y + bh - 3, pc);
                if (!p.planFits) UsbFill(dc, bx1 - 3, y - 3, bx1, y + bh + 3, Theme::Rgb::RED);   // past the end
            }
            // Where 100 GB and 20 GB would be left.
            UsbFrame(dc, bx0, y, bx1, y + bh, Theme::Rgb::BORDER);
            if (p.cap.totalBytes > 0) {
                const double t = p.cap.totalBytes;
                if (t > st::kCautionFreeBytes) { const int x = X(1.0 - st::kCautionFreeBytes / t); UsbFill(dc, x, y - 3, x + 1, y + bh + 3, Theme::Rgb::AMBER); }
                if (t > st::kBadFreeBytes)     { const int x = X(1.0 - st::kBadFreeBytes / t);     UsbFill(dc, x, y - 3, x + 1, y + bh + 3, Theme::Rgb::RED); }
            }
            y += bh + 4;
            // The key.
            int kx = 4;
            auto key = [&](COLORREF c, const char* t) {
                UsbFill(dc, kx, y + 4, kx + 10, y + 12, c);
                const int tw = UsbTextWidth(dc, fBody, t);
                UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, t, kx + 14, y, kx + 14 + tw + 2, y + 16, one | DT_LEFT);
                kx += 14 + tw + 14;
            };
            char usedT[32]; snprintf(usedT, sizeof(usedT), "used %.0f%%", p.cap.usedFrac * 100.0);
            key(UsbMix(Theme::Rgb::PANEL, Theme::Rgb::TEXT_DIM, 0.55), usedT);
            if (p.havePlan) key(toneRgb(p.planTone), "this plan");
            key(Theme::Rgb::PANEL, "free");
            UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, "| 100 GB  | 20 GB left", kx, y, W - 4, y + 16, one | DT_LEFT);
            y += 20;
            UsbText(dc, fBody, Theme::Rgb::TEXT, p.rateText, 4, y, W - 4, y + 18, one | DT_LEFT);
            y += 18;
            UsbText(dc, fBody, toneRgb(p.planTone), p.planText, 4, y, W - 4, y + 18, one | DT_LEFT);
            y += 24;
        } else {
            UsbText(dc, fBody, Theme::Rgb::AMBER, p.noCapture, 4, y, W - 4, y + 18, one | DT_LEFT);
            y += 24;
        }
        // The memory buffer: frames held in RAM on their way to the drive,
        // with the safety stop marked.
        if (m_ramTotal > 0 && y + 44 < H) {
            const double f = (double)m_ramUsed / (double)m_ramTotal;
            const double stopF = (m_cacheStopPct > 0 && m_cacheStopPct < 100) ? m_cacheStopPct / 100.0 : 0.0;
            UsbText(dc, fHead, Theme::Rgb::TEXT_DIM, "MEMORY BUFFER", 4, y, W / 2, y + 14, one | DT_LEFT);
            char pctT[48];
            snprintf(pctT, sizeof(pctT), "%.0f%% full%s", f * 100.0, m_ramRecording ? "" : "  (not recording)");
            const COLORREF rc = f > 0.8 ? Theme::Rgb::RED : f > 0.5 ? Theme::Rgb::AMBER
                              : m_ramRecording ? Theme::Rgb::GREEN : Theme::Rgb::TEXT_DIM;
            UsbText(dc, fBold, rc, pctT, W / 2, y - 1, W - 4, y + 15, one | DT_RIGHT);
            y += 17;
            const int bx0 = 4, bx1 = W - 4, bh = 12;
            UsbFill(dc, bx0, y, bx1, y + bh, Theme::Rgb::PANEL);
            UsbFill(dc, bx0, y, bx0 + (int)std::lround((bx1 - bx0) * (std::min)(1.0, f)), y + bh, rc);
            UsbFrame(dc, bx0, y, bx1, y + bh, Theme::Rgb::BORDER);
            if (stopF > 0) {
                const int xs = bx0 + (int)std::lround((bx1 - bx0) * stopF);
                UsbFill(dc, xs - 1, y - 3, xs + 1, y + bh + 3, Theme::Rgb::RED);
            }
            y += bh + 3;
            std::string ramLine = raduk::core::ToUtf8(m_ramText);
            if (stopF > 0) ramLine += "   | safety stop at " + std::to_string(m_cacheStopPct) + "%";
            UsbText(dc, fBody, Theme::Rgb::TEXT_DIM, ramLine, 4, y, W - 4, y + 17, one | DT_LEFT);
            y += 22;
        }
        if (!p.others.empty() && y + 20 < H) {
            UsbText(dc, fHead, Theme::Rgb::TEXT_DIM, "OTHER DRIVES", 4, y, W - 2, y + 14, one | DT_LEFT);
            y += 16;
            for (const auto& r : p.others) {
                if (y + 18 > H) break;
                const std::string l = std::string(1, r.letter) + ":";
                UsbText(dc, fBold, Theme::Rgb::TEXT, l, 4, y, 28, y + 18, one | DT_LEFT);
                const int bx0 = 30, bx1 = W - 150;
                UsbFill(dc, bx0, y + 6, bx1, y + 12, Theme::Rgb::PANEL);
                UsbFill(dc, bx0, y + 6, bx0 + (int)std::lround((bx1 - bx0) * r.usedFrac), y + 12,
                        r.tone == st::Tone::Good ? UsbMix(Theme::Rgb::PANEL, Theme::Rgb::TEXT_DIM, 0.55) : toneRgb(r.tone));
                UsbFrame(dc, bx0, y + 6, bx1, y + 12, Theme::Rgb::BORDER);
                UsbText(dc, fBody, toneRgb(r.tone) == Theme::Rgb::GREEN ? Theme::Rgb::TEXT_DIM : toneRgb(r.tone),
                        r.freeText + " " + r.totalText, bx1 + 6, y, W - 4, y + 18, one | DT_RIGHT);
                y += 19;
            }
        }
    }
    BitBlt(dis->hDC, rcAll.left, rcAll.top, W, H, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    DeleteObject(fBody); DeleteObject(fBold); DeleteObject(fBig); DeleteObject(fHead);
}

} // namespace raduk::gui
