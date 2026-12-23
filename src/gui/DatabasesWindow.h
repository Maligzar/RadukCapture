#pragma once
// ============================================================
// DatabasesWindow.h — 2026-12-23: the DB button's window, drawn
//
// The owner: "the DATABASE button now returns a written summary. Replace
// it with a graphical summary plus action buttons." What it shows is an
// app::DatabasesPicture (app/DatabasesView.h, a pure function of the same
// state, tested on Linux):
//
//   left   the growing databases against the warning, as a gauge with
//          the 80% and 100% marks, then one bar per database (its WAL
//          log the lighter end), its size beside it
//   right  the backup card: a ring of the time since the last good backup
//          against the auto interval (full: due, or never), the last
//          backup, where backups go, AUTO, a run's progress, a problem
//   bottom the action buttons (REFRESH, BACK UP NOW or CANCEL,
//          DESTINATION..., AUTO, WARN AT), the controller's own
//
// GDI on the window chrome, like LinesWindow, so night vision applies
// through Theme.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "WindowChrome.h"
#include "Theme.h"
#include "../app/DatabasesView.h"
#include "../core/TextConv.h"

#pragma comment(lib, "dwmapi.lib")

namespace raduk::gui {

class DatabasesWindow {
public:
    using Picture = raduk::app::DatabasesPicture;
    using Tone = raduk::app::ViewLine::Tone;

    void SetButtonCallback(std::function<void(const std::string&)> f) { m_onButton = std::move(f); }

    bool Create(HWND parent, int x, int y, int w, int h) {
        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = WndProc;
        wc.hInstance     = GetModuleHandle(nullptr);
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = L"RadukDatabases";
        RegisterClassExW(&wc);
        m_hwnd = CreateWindowExW(0, wc.lpszClassName, L"Databases",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX,
                                 x, y, w, h, parent, nullptr, GetModuleHandle(nullptr), this);
        if (!m_hwnd) return false;
        BOOL dark = TRUE;
        DwmSetWindowAttribute(m_hwnd, 20, &dark, sizeof(dark));
        DwmSetWindowAttribute(m_hwnd, 19, &dark, sizeof(dark));
        chrome::Flags f;
        f.minimize = false;
        m_chrome.Attach(m_hwnd, f);
        return true;
    }
    void Destroy() {
        m_chrome.Release();
        if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
    }

    HWND Handle() const { return m_hwnd; }
    bool IsVisible() const { return m_hwnd && IsWindowVisible(m_hwnd); }
    void Show()   { if (m_hwnd) { ShowWindow(m_hwnd, SW_SHOW); SetForegroundWindow(m_hwnd); } }
    void Hide()   { if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE); }

    // From the readout (about 2 Hz). Repaints only when something changed.
    void Update(const Picture& p) {
        if (Same(p, m_pic)) return;
        m_pic = p;
        if (m_hwnd && IsVisible()) InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    // The scenario runner: press a button by its id, as a click would.
    bool ScenarioPress(const std::string& id) {
        for (const auto& b : m_pic.buttons)
            if (b.id == id) {
                if (!b.enabled) return false;
                if (m_onButton) m_onButton(id);
                return true;
            }
        return false;
    }

private:
    static bool Same(const Picture& a, const Picture& b) {
        if (a.headline != b.headline || a.gaugeBig != b.gaugeBig || a.gaugeSmall != b.gaugeSmall ||
            a.ageBig != b.ageBig || a.lastLine != b.lastLine || a.dest != b.dest || a.autoText != b.autoText ||
            a.problem != b.problem || a.running != b.running || a.stageText != b.stageText ||
            std::fabs(a.progress - b.progress) > 0.004 || std::fabs(a.ageFrac - b.ageFrac) > 0.004 ||
            a.bars.size() != b.bars.size() || a.buttons.size() != b.buttons.size())
            return false;
        for (size_t i = 0; i < a.bars.size(); i++)
            if (a.bars[i].name != b.bars[i].name || a.bars[i].size != b.bars[i].size || a.bars[i].note != b.bars[i].note)
                return false;
        for (size_t i = 0; i < a.buttons.size(); i++)
            if (a.buttons[i].id != b.buttons[i].id || a.buttons[i].label != b.buttons[i].label ||
                a.buttons[i].enabled != b.buttons[i].enabled)
                return false;
        return true;
    }

    static COLORREF ToneRgb(Tone t) {
        switch (t) {
            case Tone::Good: return Theme::Rgb::ACCENT3;
            case Tone::Warn: return Theme::Rgb::ACCENT2;
            case Tone::Bad:  return Theme::Rgb::ACCENT4;
            case Tone::Dim:  return Theme::Rgb::TEXT_DIM;
            case Tone::Normal: return Theme::Rgb::TEXT;
            default:         return Theme::Rgb::ACCENT;
        }
    }
    static COLORREF Mix(COLORREF a, COLORREF b, double t) {
        auto m = [t](int x, int y) { return (BYTE)std::lround(x + (y - x) * t); };
        return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
    }
    static HFONT MakeFont(int px, bool bold, const char* face) {
        return CreateFontA(-px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    }
    static void Fill(HDC dc, int l, int t, int r, int b, COLORREF c) {
        RECT rc = { l, t, r, b };
        if (r > l && b > t) FillRect(dc, &rc, Theme::Brush(c));
    }
    static void Frame(HDC dc, int l, int t, int r, int b, COLORREF c) {
        RECT rc = { l, t, r, b };
        FrameRect(dc, &rc, Theme::Brush(c));
    }
    static void Text(HDC dc, HFONT f, COLORREF c, const std::string& s, int l, int t, int r, int b, UINT fmt) {
        HGDIOBJ old = SelectObject(dc, f);
        SetTextColor(dc, Theme::NV(c));
        RECT rc = { l, t, r, b };
        const std::wstring w = raduk::core::ToWide(s);
        DrawTextW(dc, w.c_str(), -1, &rc, fmt | DT_NOPREFIX);
        SelectObject(dc, old);
    }
    // A thick arc, clockwise from 12 o'clock, `frac` of the way round.
    static void Ring(HDC dc, int cx, int cy, int r, int thick, double frac, COLORREF track, COLORREF fill) {
        auto pen = [&](COLORREF c) {
            LOGBRUSH lb = { BS_SOLID, Theme::NV(c), 0 };
            return ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_FLAT, thick, &lb, 0, nullptr);
        };
        HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        HPEN pt = pen(track);
        HGDIOBJ oldPen = SelectObject(dc, pt);
        Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
        frac = (std::max)(0.0, (std::min)(1.0, frac));
        if (frac > 0.002) {
            HPEN pf = pen(fill);
            SelectObject(dc, pf);
            if (frac >= 0.999) Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
            else {
                const double a = 2.0 * 3.14159265358979 * frac;
                const int ex = cx + (int)std::lround(r * std::sin(a)), ey = cy - (int)std::lround(r * std::cos(a));
                const int old = SetArcDirection(dc, AD_CLOCKWISE);
                Arc(dc, cx - r, cy - r, cx + r, cy + r, cx, cy - r, ex, ey);
                SetArcDirection(dc, old);
            }
            SelectObject(dc, pt);
            DeleteObject(pf);
        }
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
        DeleteObject(pt);
    }

    void Draw(HDC dc, const RECT& body) {
        const int W = body.right, H = body.bottom;
        Fill(dc, 0, 0, W, H, Theme::Rgb::DEEP);
        SetBkMode(dc, TRANSPARENT);
        HFONT head = MakeFont(20, true, "Barlow Condensed");
        HFONT big  = MakeFont(30, true, "Barlow Condensed");
        HFONT lab  = MakeFont(13, true, "Barlow Condensed");
        HFONT body14 = MakeFont(13, false, "Space Mono");
        HFONT smallF = MakeFont(12, false, "Space Mono");
        HFONT btn  = MakeFont(15, true, "Barlow Condensed");
        const UINT one = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS;
        const int pad = 14, btnH = 34;

        Text(dc, head, m_pic.headTone == Tone::Normal ? Theme::Rgb::TEXT : ToneRgb(m_pic.headTone),
             m_pic.headline, pad, pad - 4, W - pad, pad + 22, one | DT_LEFT);

        const int top = pad + 30, bottom = H - pad - btnH - 12;
        const int split = (int)(W * 0.58);

        // ── Left: the gauge, then a bar per database ──
        int y = top;
        const int lx = pad, rx = split - pad;
        Text(dc, lab, Theme::Rgb::TEXT_DIM, "GROWING DATABASES", lx, y, rx, y + 16, one | DT_LEFT);
        y += 18;
        Text(dc, big, ToneRgb(m_pic.gaugeTone), m_pic.gaugeBig, lx, y, lx + 130, y + 34, one | DT_LEFT);
        Text(dc, body14, Theme::Rgb::TEXT_DIM, m_pic.gaugeSmall, lx + 132, y + 8, rx, y + 30, one | DT_LEFT);
        y += 38;
        {
            const int gh = 18, gw = rx - lx;
            const double scale = 1.0 / 1.25;   // the track runs to 125% of the warning
            Fill(dc, lx, y, rx, y + gh, Theme::Rgb::PANEL);
            const int fillW = (int)std::lround(gw * (std::min)(1.25, m_pic.gaugeFrac) * scale);
            if (m_pic.read) Fill(dc, lx, y, lx + (std::max)(fillW, m_pic.gaugeFrac > 0 ? 2 : 0), y + gh, ToneRgb(m_pic.gaugeTone));
            Frame(dc, lx, y, rx, y + gh, Theme::Rgb::BORDER);
            const int x80 = lx + (int)std::lround(gw * 0.8 * scale), x100 = lx + (int)std::lround(gw * 1.0 * scale);
            Fill(dc, x80 - 1, y - 4, x80 + 1, y + gh + 4, Theme::Rgb::ACCENT2);
            Fill(dc, x100 - 1, y - 4, x100 + 1, y + gh + 4, Theme::Rgb::ACCENT4);
            Text(dc, smallF, Theme::Rgb::TEXT_DIM, "80%", x80 - 30, y + gh + 4, x80 + 30, y + gh + 18, one | DT_CENTER);
            Text(dc, smallF, Theme::Rgb::TEXT_DIM, "WARN", x100 - 30, y + gh + 4, x100 + 30, y + gh + 18, one | DT_CENTER);
            y += gh + 30;
        }
        Text(dc, lab, Theme::Rgb::TEXT_DIM, "EACH DATABASE", lx, y, rx, y + 16, one | DT_LEFT);
        y += 20;
        // A row a database: its name and size on one line, the bar under them,
        // the note (WAL, no backup needed, not made yet) beside the bar's end.
        const int sizeW = 80, noteW = 130;
        for (const auto& b : m_pic.bars) {
            if (y + 36 > bottom) break;
            const COLORREF nameC = b.exists ? (b.grows ? Theme::Rgb::TEXT : Theme::Rgb::TEXT_DIM) : Theme::Rgb::TEXT_DIM;
            Text(dc, body14, nameC, b.name, lx, y, rx - sizeW - 6, y + 16, one | DT_LEFT);
            Text(dc, body14, nameC, b.size, rx - sizeW, y, rx, y + 16, one | DT_RIGHT);
            const int bx0 = lx, bx1 = rx - noteW - 8, bw = bx1 - bx0, by = y + 19;
            Fill(dc, bx0, by, bx1, by + 10, Theme::Rgb::PANEL);
            if (b.exists) {
                const COLORREF c = b.grows ? Theme::Rgb::ACCENT : Theme::Rgb::TEXT_DIM;
                const int w = (std::max)(2, (int)std::lround(bw * b.frac));
                const int ww = (int)std::lround(bw * (std::min)(b.walFrac, b.frac));
                Fill(dc, bx0, by, bx0 + w - ww, by + 10, c);
                if (ww > 0) Fill(dc, bx0 + w - ww, by, bx0 + w, by + 10, Mix(c, Theme::Rgb::TEXT, 0.55));
            } else {
                Frame(dc, bx0, by, bx1, by + 10, Theme::Rgb::BORDER);
            }
            if (!b.note.empty())
                Text(dc, smallF, Theme::Rgb::TEXT_DIM, b.note, bx1 + 8, by - 3, rx, by + 13, one | DT_RIGHT);
            y += 38;
        }

        // ── Right: the backup card ──
        const int cl = split, cr = W - pad, ct = top, cb = bottom;
        Fill(dc, cl, ct, cr, cb, Theme::Rgb::PANEL);
        Frame(dc, cl, ct, cr, cb, Theme::Rgb::BORDER);
        const int ix = cl + 12, irx = cr - 12;
        int cy = ct + 8;
        Text(dc, lab, Theme::Rgb::TEXT_DIM, "LAST BACKUP", ix, cy, irx, cy + 16, one | DT_LEFT);
        cy += 20;
        {
            const int r = (std::max)(28, (std::min)(48, (irx - ix) / 5));
            const int rcx = ix + r + 6, rcy = cy + r + 4;
            Ring(dc, rcx, rcy, r, 9, m_pic.ageFrac, Theme::Rgb::BORDER, ToneRgb(m_pic.ageTone));
            Text(dc, head, ToneRgb(m_pic.ageTone), m_pic.ageBig, rcx - r, rcy - 14, rcx + r, rcy + 8, one | DT_CENTER);
            Text(dc, smallF, Theme::Rgb::TEXT_DIM, m_pic.ageSmall == "backed up" ? "" : "ago", rcx - r, rcy + 6, rcx + r, rcy + 20, one | DT_CENTER);
            const int tx = rcx + r + 14;
            Text(dc, body14, Theme::Rgb::TEXT, m_pic.lastLine, tx, cy + 6, irx, cy + 22, one | DT_LEFT);
            const COLORREF autoC = m_pic.autoText.rfind("AUTO ON", 0) == 0 ? Theme::Rgb::ACCENT3 : Theme::Rgb::TEXT_DIM;
            // AUTO as a chip.
            const int chipW = 150;
            Frame(dc, tx, cy + 30, (std::min)(irx, tx + chipW), cy + 50, autoC);
            Text(dc, lab, autoC, m_pic.autoText, tx + 6, cy + 30, (std::min)(irx, tx + chipW) - 4, cy + 50, one | DT_LEFT);
            Text(dc, smallF, Theme::Rgb::TEXT_DIM, m_pic.ageSmall == "backed up" ? "BACK UP NOW makes the first" : "the ring fills over the auto interval",
                 tx, cy + 56, irx, cy + 70, one | DT_LEFT);
            cy = rcy + r + 14;
        }
        Text(dc, lab, Theme::Rgb::TEXT_DIM, "GOES TO", ix, cy, irx, cy + 16, one | DT_LEFT);
        cy += 17;
        Text(dc, body14, ToneRgb(m_pic.destTone), m_pic.dest, ix, cy, irx, cy + 18, one | DT_PATH_ELLIPSIS | DT_LEFT);
        cy += 26;
        if (m_pic.running) {
            Text(dc, lab, Theme::Rgb::ACCENT, "BACKING UP: " + m_pic.stageText, ix, cy, irx, cy + 16, one | DT_LEFT);
            cy += 18;
            Fill(dc, ix, cy, irx, cy + 12, Theme::Rgb::DEEP);
            Fill(dc, ix, cy, ix + (int)std::lround((irx - ix) * (std::max)(0.0, m_pic.progress)), cy + 12, Theme::Rgb::ACCENT);
            Frame(dc, ix, cy, irx, cy + 12, Theme::Rgb::BORDER);
            cy += 20;
        }
        if (!m_pic.problem.empty() && cy + 18 < cb) {
            Text(dc, body14, Theme::Rgb::ACCENT2, m_pic.problem, ix, cy, irx, cb - 6, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        }

        // ── The action buttons ──
        m_rects.clear();
        const int n = (int)m_pic.buttons.size();
        if (n > 0) {
            const int bw = (W - pad * (n + 1)) / n;
            for (int i = 0; i < n; i++) {
                const auto& b = m_pic.buttons[(size_t)i];
                RECT r = { pad + i * (bw + pad), H - pad - btnH, pad + i * (bw + pad) + bw, H - pad };
                m_rects.push_back(r);
                const COLORREF acc = ToneRgb(b.tone == Tone::Normal ? Tone::Accent : b.tone);
                Fill(dc, r.left, r.top, r.right, r.bottom, b.enabled ? Theme::Rgb::PANEL : Theme::Rgb::DEEP);
                Frame(dc, r.left, r.top, r.right, r.bottom, b.enabled ? acc : Theme::Rgb::BORDER);
                if (b.enabled) Fill(dc, r.left, r.bottom - 3, r.right, r.bottom, acc);
                Text(dc, btn, b.enabled ? acc : Theme::Rgb::TEXT_DIM, b.label, r.left + 4, r.top, r.right - 4, r.bottom, one | DT_CENTER);
            }
        }
        DeleteObject(head); DeleteObject(big); DeleteObject(lab); DeleteObject(body14); DeleteObject(smallF); DeleteObject(btn);
    }

    void Click(int x, int y) {
        const POINT p = { x, y };
        for (size_t i = 0; i < m_rects.size() && i < m_pic.buttons.size(); i++)
            if (PtInRect(&m_rects[i], p)) {
                const auto& b = m_pic.buttons[i];
                if (b.enabled && m_onButton) m_onButton(b.id);
                return;
            }
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        DatabasesWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = static_cast<DatabasesWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->m_hwnd = hwnd;
        } else {
            self = reinterpret_cast<DatabasesWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
        LRESULT chromeResult = 0;
        if (self->m_chrome.Filter(hwnd, msg, wp, lp, chromeResult)) return chromeResult;
        switch (msg) {
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC hdc = BeginPaint(hwnd, &ps);
                RECT cr; GetClientRect(hwnd, &cr);
                const int top = self->m_chrome.CaptionHeight();
                // Off screen first: the bars and the ring are many smallF fills.
                HDC mem = CreateCompatibleDC(hdc);
                HBITMAP bmp = CreateCompatibleBitmap(hdc, (std::max)(1L, cr.right), (std::max)(1L, cr.bottom));
                HGDIOBJ oldBmp = SelectObject(mem, bmp);
                self->m_chrome.DrawGdi(mem, cr.right);
                POINT was;
                SetViewportOrgEx(mem, 0, top, &was);
                RECT body = { 0, 0, cr.right, cr.bottom - top };
                self->m_top = top;
                self->Draw(mem, body);
                SetViewportOrgEx(mem, was.x, was.y, nullptr);
                BitBlt(hdc, 0, 0, cr.right, cr.bottom, mem, 0, 0, SRCCOPY);
                SelectObject(mem, oldBmp);
                DeleteObject(bmp);
                DeleteDC(mem);
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_LBUTTONUP:
                self->Click((short)LOWORD(lp), (short)HIWORD(lp) - self->m_top);
                return 0;
            case WM_SIZE:
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) { self->Hide(); return 0; }
                break;
            case WM_CLOSE:
                self->Hide();
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    HWND         m_hwnd = nullptr;
    WindowChrome m_chrome;
    Picture      m_pic;
    std::vector<RECT> m_rects;
    int          m_top = 0;
    std::function<void(const std::string&)> m_onButton;
};

} // namespace raduk::gui
