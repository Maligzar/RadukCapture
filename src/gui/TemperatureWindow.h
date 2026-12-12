#pragma once
// ============================================================
// TemperatureWindow.h -- Phase 42d; phase 174.4: Focus and temperature
//
// 2026-12-12, the owner: "As the temp changes, focus needs to adjust.
// Seeing this as a graphical line would help us establish telemetry
// between focus settings, temp, humidity, cloud conditions."
//
// So this is no longer two temperature traces. On one time axis, a
// night long (core/FocusEnv.h keeps a point every 10 s for 12 h):
//
//   FOCUS   the focuser's position, each autofocus run (AF) and keeper
//           move (K) marked where it happened;
//   TEMP    the focuser (the signal colour), the area's air from the
//           weather source, its dew point (dashed), the camera sensor
//           (dim: it heats itself, so it is no thermometer), and any
//           plugged-in temperature (the dew heater controller, later);
//   AIR     humidity and cloud, 0-100 %.
//
// and on the right, focus against the focuser's temperature with the
// model's line (core/FocusTempModel.h), every night shifted onto the
// latest night's offset, and where focus is now. A header gives the
// numbers: the air, how far the tube is from it, the dew point, the
// focuser's trend, and how far the model says focus has walked since
// the last autofocus.
//
// Fed from the readout loop (PushNow, ~2 Hz) and the autofocus thread
// (AddMarker, SetModel), so everything it holds is behind one mutex.
// Collected whether visible or not: a night of history is only useful
// if it was being kept before you thought to look.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <mutex>
#include <string>
#include <vector>
#include "WindowChrome.h"
#include "BundledFonts.h"
#include "Theme.h"
#include "../core/FocusEnv.h"

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dwmapi.lib")

namespace raduk::gui {

class TemperatureWindow {
    using Sample = core::focusenv::Sample;
public:
    bool Create(HWND parent, int x, int y, int w, int h) {
        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = WndProc;
        wc.hInstance     = GetModuleHandle(nullptr);
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(Theme::NV(Theme::Rgb::BG_VOID));
        wc.lpszClassName = L"RadukTemperature";
        RegisterClassExW(&wc);

        m_hwnd = CreateWindowExW(
            0, L"RadukTemperature", L"Focus and temperature",
            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX | WS_MAXIMIZEBOX,
            x, y, w, h, parent, nullptr, GetModuleHandle(nullptr), this);
        if (!m_hwnd) return false;

        BOOL dark = TRUE;
        DwmSetWindowAttribute(m_hwnd, 20, &dark, sizeof(dark));
        DwmSetWindowAttribute(m_hwnd, 19, &dark, sizeof(dark));

        if (!InitD2D()) { DestroyWindow(m_hwnd); m_hwnd = nullptr; return false; }
        {
            chrome::Flags f;
            f.minimize = false;
            m_chrome.Attach(m_hwnd, f);
        }
        // Open on its screen, without stealing focus from the main window.
        ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
        return true;
    }

    void Destroy() {
        m_chrome.Release();
        ReleaseD2D();
        if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
    }

    HWND Handle() const { return m_hwnd; }
    bool IsVisible() const { return m_hwnd && IsWindowVisible(m_hwnd); }
    void Show()   { if (m_hwnd) { ShowWindow(m_hwnd, SW_SHOW); SetForegroundWindow(m_hwnd); } }
    void Hide()   { if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE); }
    void Toggle() { if (!m_hwnd) return; IsVisible() ? Hide() : Show(); }

    // From the readout loop, ~2 Hz. A NaN field is no reading.
    void PushNow(const core::focusenv::Sample& s, const core::focusenv::WeatherNote& wx,
                 const std::string& dewRisk) {
        bool kept;
        {
            std::lock_guard<std::mutex> lk(m_mx);
            kept = m_hist.Push(s);
            m_wx = wx; m_dewRisk = dewRisk;
        }
        // The chart moves every 10 s; the header's numbers every 2 s.
        if (IsVisible() && (kept || s.unixMs - m_lastPaintMs >= 2000)) {
            m_lastPaintMs = s.unixMs;
            InvalidateRect(m_hwnd, nullptr, FALSE);
        }
    }

    // From the autofocus thread: an autofocus run or a keeper move.
    void AddMarker(const core::focusenv::Marker& m) {
        { std::lock_guard<std::mutex> lk(m_mx); m_hist.Mark(m); }
        if (IsVisible()) InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    // The model for the target and filter in use, and its points.
    void SetModel(const std::string& label, const core::focustemp::Fit& fit,
                  core::focusenv::Scatter sc) {
        {
            std::lock_guard<std::mutex> lk(m_mx);
            m_fit = fit; m_hasFit = true;
            m_scatter = std::move(sc);
            m_modelLabel.assign(label.begin(), label.end());
        }
        if (IsVisible()) InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    // The focuser's trend over the last hour, C per hour (NaN until half
    // an hour of readings): written with each sweep, so the model's points
    // say how settled the tube was.
    double FocuserRateCPerHour() {
        std::lock_guard<std::mutex> lk(m_mx);
        return core::focusenv::RateCPerHour(m_hist.Points(), &Sample::focC);
    }

    // A temperature from a source plugged in later (core/FocusEnv.h kAux).
    void SetAuxName(int slot, const std::string& name) {
        if (slot < 0 || slot >= core::focusenv::kAux) return;
        std::lock_guard<std::mutex> lk(m_mx);
        m_hist.auxName[slot] = name;
    }

    bool IsFullscreen() const { return m_fullscreen; }
    // The rectangle to come back to from full screen, for the saved
    // layout: a full-screen window's own rect is just its monitor.
    RECT WindowedRect() const { return m_fullscreen ? m_windowedRect : CurrentRect(); }
    RECT CurrentRect() const { RECT r = {}; if (m_hwnd) GetWindowRect(m_hwnd, &r); return r; }

    void ToggleFullscreen() {
        if (!m_hwnd) return;
        if (!m_fullscreen) {
            m_savedPlacement.length = sizeof(WINDOWPLACEMENT);
            GetWindowPlacement(m_hwnd, &m_savedPlacement);
            GetWindowRect(m_hwnd, &m_windowedRect);   // what a saved layout restores
            MONITORINFO mi = { sizeof(mi) };
            if (!GetMonitorInfo(MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST), &mi))
                return;
            SetWindowLongW(m_hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
            SetWindowPos(m_hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right  - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            m_fullscreen = true;
        } else {
            SetWindowLongW(m_hwnd, GWL_STYLE,
                           WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX |
                           WS_MAXIMIZEBOX | WS_VISIBLE);
            SetWindowPlacement(m_hwnd, &m_savedPlacement);
            SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            m_fullscreen = false;
        }
        SetFocus(m_hwnd);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

private:
    bool InitD2D() {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &m_factory)))
            return false;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                       __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(&m_dwrite))))
            return false;
        RECT rc; GetClientRect(m_hwnd, &rc);
        m_w = rc.right; m_h = rc.bottom;
        if (FAILED(m_factory->CreateHwndRenderTarget(
                D2D1::RenderTargetProperties(),
                D2D1::HwndRenderTargetProperties(m_hwnd, D2D1::SizeU(m_w, m_h)),
                &m_rt)))
            return false;
        const D2D1_STROKE_STYLE_PROPERTIES dash = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
            D2D1_LINE_JOIN_MITER, 10.0f, D2D1_DASH_STYLE_DASH, 0.0f);
        m_factory->CreateStrokeStyle(dash, nullptr, 0, &m_dash);
        const D2D1_STROKE_STYLE_PROPERTIES dot = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
            D2D1_LINE_JOIN_ROUND, 10.0f, D2D1_DASH_STYLE_DOT, 0.0f);
        m_factory->CreateStrokeStyle(dot, nullptr, 0, &m_dot);
        CreateBrushes();
        MakeFonts();
        return true;
    }

    void CreateBrushes() {
        if (!m_rt) return;
        // Phase 132.3c's rule: the signal colour is the focuser (the
        // thing focus follows), text is the air, dim is everything that
        // is context. At night hue is gone, so the luminance does it,
        // and the dew point and cloud are dashed besides.
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT), &m_text);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::ACCENT), &m_accent);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::TEXT_DIM), &m_dim);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::BORDER), &m_line);
        m_rt->CreateSolidColorBrush(Theme::Color(Theme::AMBER), &m_warn);
        m_brushGen = Theme::PaletteGeneration();
    }

    void ReleaseBrushes() {
        auto rel = [](ID2D1SolidColorBrush*& b) { if (b) { b->Release(); b = nullptr; } };
        rel(m_text); rel(m_accent); rel(m_dim); rel(m_line); rel(m_warn);
    }

    void MakeFonts() {
        if (!m_dwrite) return;
        auto make = [&](IDWriteTextFormat*& f, float size) {
            if (f) { f->Release(); f = nullptr; }
            m_dwrite->CreateTextFormat(raduk::gui::Fonts::FamilyFor(L"Space Mono"),
                raduk::gui::Fonts::CollectionFor(L"Space Mono"),
                DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &f);
            if (f) {
                f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            }
        };
        // The header is the part read from across the room.
        make(m_font,  (std::max)(11.0f, (std::min)(20.0f, (float)m_w / 95.0f)));
        make(m_small, (std::max)(9.0f,  (std::min)(14.0f, (float)m_w / 130.0f)));
    }

    void ReleaseD2D() {
        ReleaseBrushes();
        auto rel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
        rel(m_font); rel(m_small); rel(m_dash); rel(m_dot);
        rel(m_rt); rel(m_dwrite); rel(m_factory);
    }

    void OnResize(int w, int h) {
        if (w <= 0 || h <= 0) return;
        m_w = w; m_h = h;
        if (m_rt) m_rt->Resize(D2D1::SizeU(w, h));
        MakeFonts();
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    void Text(const std::wstring& s, IDWriteTextFormat* f, ID2D1SolidColorBrush* b,
              float x, float y, float w, float h,
              DWRITE_TEXT_ALIGNMENT a = DWRITE_TEXT_ALIGNMENT_LEADING) {
        if (!f || !b || s.empty() || w <= 0) return;
        f->SetTextAlignment(a);
        m_rt->DrawText(s.c_str(), (UINT32)s.size(), f, D2D1::RectF(x, y, x + w, y + h), b,
                       D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    // One series in a lane: segments between finite neighbours (a gap is
    // a gap), at most about one point per pixel.
    template <class Get>
    void Series(const std::vector<Sample>& pts, Get get, const core::focusenv::Range& r,
                float x0, float y0, float w, float h, int64_t t0, int64_t t1,
                ID2D1SolidColorBrush* b, float width, ID2D1StrokeStyle* style = nullptr) {
        if (!b || !r.Valid() || pts.size() < 2 || t1 <= t0) return;
        const size_t stride = (std::max)((size_t)1, pts.size() / (size_t)(std::max)(w, 1.0f));
        bool have = false;
        D2D1_POINT_2F prev = {};
        for (size_t i = 0; i < pts.size(); i += stride) {
            const double v = get(pts[i]);
            if (!std::isfinite(v)) { have = false; continue; }
            const float px = x0 + (float)((double)(pts[i].unixMs - t0) / (double)(t1 - t0)) * w;
            const float py = y0 + h - (float)((v - r.lo) / (r.hi - r.lo)) * h;
            const D2D1_POINT_2F p = D2D1::Point2F(px, py);
            if (have) m_rt->DrawLine(prev, p, b, width, style);
            prev = p; have = true;
        }
    }

    static std::wstring Clock(int64_t unixMs) {
        const time_t t = (time_t)(unixMs / 1000);
        tm lt = {};
        localtime_s(&lt, &t);
        wchar_t b[16];
        swprintf(b, 16, L"%02d:%02d", lt.tm_hour, lt.tm_min);
        return b;
    }

    static std::wstring CF(double lo, double hi) {
        wchar_t b[64];
        swprintf(b, 64, L"%.0f-%.0f°C %.0f-%.0f°F", lo, hi, lo * 1.8 + 32.0, hi * 1.8 + 32.0);
        return b;
    }

    void Draw() {
        if (!m_rt || !m_font || !m_small) return;
        if (m_brushGen != Theme::PaletteGeneration()) {
            ReleaseBrushes();
            CreateBrushes();
        }
        // A copy, so the autofocus thread never waits on a paint.
        std::vector<Sample> pts;
        std::vector<core::focusenv::Marker> marks;
        core::focusenv::History hist;
        core::focusenv::WeatherNote wx;
        core::focusenv::Scatter sc;
        core::focustemp::Fit fit;
        bool hasFit;
        std::string dewRisk;
        std::wstring modelLabel;
        {
            std::lock_guard<std::mutex> lk(m_mx);
            hist = m_hist;
            wx = m_wx; sc = m_scatter; fit = m_fit; hasFit = m_hasFit;
            dewRisk = m_dewRisk; modelLabel = m_modelLabel;
        }
        pts.assign(hist.Points().begin(), hist.Points().end());
        marks.assign(hist.Markers().begin(), hist.Markers().end());

        m_rt->BeginDraw();
        m_rt->Clear(Theme::Color(Theme::BG_VOID));

        const float pad = 12.0f;
        const float top = (float)m_chrome.CaptionHeight() + 6.0f;
        const float fh = m_font->GetFontSize() * 1.5f;
        const float sh = m_small->GetFontSize() * 1.45f;
        const float W = (float)m_w, H = (float)m_h;

        // ── header ──
        if (hist.HasNow()) {
            const bool dew = dewRisk == "warning" || dewRisk == "elevated";
            Text(core::focusenv::HeaderAir(hist.Now(), wx), m_font, dew ? m_warn : m_text,
                 pad, top, W - 2 * pad, fh);
            Text(core::focusenv::HeaderFocus(hist, hasFit ? &fit : nullptr), m_font, m_accent,
                 pad, top + fh, W - 2 * pad, fh);
        } else {
            Text(L"Waiting for the first reading", m_font, m_dim, pad, top, W - 2 * pad, fh);
        }

        // ── layout ──
        const float bodyTop = top + 2 * fh + 8.0f;
        const float bodyBot = H - pad - sh;            // the time axis below
        const bool scatterOn = W >= 760.0f;
        const float scW = scatterOn ? (std::min)(W * 0.32f, 520.0f) : 0.0f;
        const float labW = m_small->GetFontSize() * 11.0f;
        const float lx = pad + labW, lw = W - pad - lx - (scatterOn ? scW + 24.0f : 0.0f);
        const float bodyH = bodyBot - bodyTop;
        if (bodyH > 60.0f && lw > 80.0f) {
            const float gap = 8.0f;
            const float hFoc = (bodyH - 2 * gap) * 0.34f, hTmp = (bodyH - 2 * gap) * 0.42f;
            const float hAir = bodyH - 2 * gap - hFoc - hTmp;
            const float yFoc = bodyTop, yTmp = yFoc + hFoc + gap, yAir = yTmp + hTmp + gap;

            int64_t t0 = pts.empty() ? 0 : pts.front().unixMs;
            int64_t t1 = pts.empty() ? 0 : pts.back().unixMs;
            // The axis spans what has been collected, at least 15 minutes,
            // so the line grows from the left instead of a short run being
            // stretched to look like a night that is not there yet.
            t1 = (std::max)(t1, t0 + 15 * 60000LL);

            auto frame = [&](float y, float h) {
                m_rt->DrawRectangle(D2D1::RectF(lx, y, lx + lw, y + h), m_line, 1.0f);
            };
            frame(yFoc, hFoc); frame(yTmp, hTmp); frame(yAir, hAir);

            // FOCUS
            std::vector<double> v;
            for (const auto& p : pts) v.push_back(p.focPos);
            for (const auto& m : marks) { v.push_back(m.from); v.push_back(m.to); }
            const auto rFoc = core::focusenv::RangeOf(v, 200.0);   // a few steps of jitter is not a walk
            Series(pts, [](const Sample& s) { return s.focPos; }, rFoc, lx, yFoc, lw, hFoc, t0, t1, m_accent, 1.8f);
            Text(L"FOCUS", m_small, m_accent, pad, yFoc, labW, sh);
            if (rFoc.Valid()) {
                wchar_t b[48];
                swprintf(b, 48, L"%.0f", rFoc.hi); Text(b, m_small, m_dim, pad, yFoc + sh, labW, sh);
                swprintf(b, 48, L"%.0f", rFoc.lo); Text(b, m_small, m_dim, pad, yFoc + hFoc - sh, labW, sh);
            }

            // TEMP
            v.clear();
            for (const auto& p : pts) {
                v.push_back(p.focC); v.push_back(p.airC); v.push_back(p.dewC); v.push_back(p.camC);
                for (int a = 0; a < core::focusenv::kAux; ++a) v.push_back(p.aux[a]);
            }
            const auto rTmp = core::focusenv::RangeOf(v, 2.0);
            Series(pts, [](const Sample& s) { return s.camC; }, rTmp, lx, yTmp, lw, hTmp, t0, t1, m_dim, 1.0f);
            Series(pts, [](const Sample& s) { return s.dewC; }, rTmp, lx, yTmp, lw, hTmp, t0, t1, m_dim, 1.5f, m_dash);
            for (int a = 0; a < core::focusenv::kAux; ++a)
                if (!hist.auxName[a].empty())
                    Series(pts, [a](const Sample& s) { return s.aux[a]; }, rTmp, lx, yTmp, lw, hTmp, t0, t1, m_text, 1.2f, m_dot);
            Series(pts, [](const Sample& s) { return s.airC; }, rTmp, lx, yTmp, lw, hTmp, t0, t1, m_text, 1.5f);
            Series(pts, [](const Sample& s) { return s.focC; }, rTmp, lx, yTmp, lw, hTmp, t0, t1, m_accent, 2.0f);
            Text(L"TEMP", m_small, m_text, pad, yTmp, labW, sh);
            Text(L"focuser", m_small, m_accent, pad, yTmp + sh, labW, sh);
            Text(L"air", m_small, m_text, pad, yTmp + 2 * sh, labW, sh);
            Text(L"- - dew point", m_small, m_dim, pad, yTmp + 3 * sh, labW, sh);
            Text(L"camera", m_small, m_dim, pad, yTmp + 4 * sh, labW, sh);
            if (rTmp.Valid()) Text(CF(rTmp.lo, rTmp.hi), m_small, m_dim, pad, yTmp + hTmp - sh, labW, sh);

            // AIR: humidity and cloud, 0-100
            const core::focusenv::Range r100{0.0, 100.0};
            Series(pts, [](const Sample& s) { return s.cloudPct; }, r100, lx, yAir, lw, hAir, t0, t1, m_dim, 1.5f, m_dash);
            Series(pts, [](const Sample& s) { return s.humPct; }, r100, lx, yAir, lw, hAir, t0, t1, m_text, 1.5f);
            Text(L"RH", m_small, m_text, pad, yAir, labW, sh);
            Text(L"- - cloud", m_small, m_dim, pad, yAir + sh, labW, sh);
            Text(L"0-100%", m_small, m_dim, pad, yAir + hAir - sh, labW, sh);

            // Markers, through all three lanes.
            for (const auto& m : marks) {
                if (m.unixMs < t0 || m.unixMs > t1) continue;
                const float mx = lx + (float)((double)(m.unixMs - t0) / (double)(t1 - t0)) * lw;
                const bool af = m.kind == core::focusenv::MarkKind::Sweep;
                ID2D1SolidColorBrush* b = af && m.ok ? m_accent : m_dim;
                m_rt->DrawLine(D2D1::Point2F(mx, yFoc), D2D1::Point2F(mx, yAir + hAir), b, 1.0f,
                               m.ok ? nullptr : m_dash);
                Text(af ? (m.ok ? L"AF" : L"AF?") : L"K", m_small, b, mx + 2.0f, yFoc, 40.0f, sh);
            }

            // Time axis.
            if (!pts.empty()) {
                Text(Clock(t0), m_small, m_dim, lx, bodyBot, 80.0f, sh);
                Text(Clock(t1), m_small, m_dim, lx + lw - 80.0f, bodyBot, 80.0f, sh,
                     DWRITE_TEXT_ALIGNMENT_TRAILING);
                const int64_t hour = 3600000LL;
                for (int64_t t = (t0 / hour + 1) * hour; t < t1; t += hour) {
                    const float tx = lx + (float)((double)(t - t0) / (double)(t1 - t0)) * lw;
                    m_rt->DrawLine(D2D1::Point2F(tx, bodyTop), D2D1::Point2F(tx, bodyBot), m_line, 1.0f);
                    if (tx - lx > 90.0f && lx + lw - tx > 90.0f)
                        Text(Clock(t), m_small, m_dim, tx - 40.0f, bodyBot, 80.0f, sh, DWRITE_TEXT_ALIGNMENT_CENTER);
                }
            }
        }

        // ── focus against temperature ──
        if (scatterOn && bodyH > 120.0f) {
            const float sx = W - pad - scW, sy = bodyTop, sw = scW;
            Text(L"FOCUS vs FOCUSER TEMP", m_small, m_text, sx, sy, sw, sh);
            Text(modelLabel.empty() ? L"no target yet" : modelLabel, m_small, m_dim, sx, sy + sh, sw, sh);
            const float px = sx + m_small->GetFontSize() * 4.5f, py = sy + 2 * sh + 4.0f;
            const float pw = sx + sw - px, ph = bodyBot - 3 * sh - py;
            if (ph > 40.0f && pw > 60.0f) {
                m_rt->DrawRectangle(D2D1::RectF(px, py, px + pw, py + ph), m_line, 1.0f);
                // Where focus is now, on tonight's line, if tonight has one.
                const Sample& n = hist.Now();
                const bool tonight = sc.night == core::focustemp::NightOf(n.unixMs / 1000);
                const bool nowOn = hist.HasNow() && tonight &&
                                   std::isfinite(n.focC) && std::isfinite(n.focPos);
                std::vector<double> tx, ty;
                for (const auto& p : sc.pts) { tx.push_back(p.tempC); ty.push_back(p.pos); }
                if (sc.line) {
                    tx.push_back(sc.tLo); tx.push_back(sc.tHi);
                    ty.push_back(sc.intercept + sc.slope * sc.tLo); ty.push_back(sc.intercept + sc.slope * sc.tHi);
                }
                if (nowOn) { tx.push_back(n.focC); ty.push_back(n.focPos); }
                const auto rx = core::focusenv::RangeOf(tx, 2.0), ry = core::focusenv::RangeOf(ty, 200.0);
                auto X = [&](double t) { return px + (float)((t - rx.lo) / (rx.hi - rx.lo)) * pw; };
                auto Y = [&](double p) { return py + ph - (float)((p - ry.lo) / (ry.hi - ry.lo)) * ph; };
                if (rx.Valid() && ry.Valid()) {
                    if (sc.line)
                        m_rt->DrawLine(D2D1::Point2F(X(sc.tLo), Y(sc.intercept + sc.slope * sc.tLo)),
                                       D2D1::Point2F(X(sc.tHi), Y(sc.intercept + sc.slope * sc.tHi)),
                                       fit.confident ? m_accent : m_dim, 1.5f, fit.confident ? nullptr : m_dash);
                    for (const auto& p : sc.pts) {
                        const D2D1_ELLIPSE e = D2D1::Ellipse(D2D1::Point2F(X(p.tempC), Y(p.pos)),
                                                             p.paired ? 4.0f : 3.0f, p.paired ? 4.0f : 3.0f);
                        if (p.latest) m_rt->FillEllipse(e, m_accent);
                        else m_rt->DrawEllipse(e, p.paired ? m_text : m_dim, 1.2f);
                    }
                    if (nowOn) {
                        const float cx = X(n.focC), cy = Y(n.focPos);
                        m_rt->DrawLine(D2D1::Point2F(cx - 7, cy), D2D1::Point2F(cx + 7, cy), m_text, 1.5f);
                        m_rt->DrawLine(D2D1::Point2F(cx, cy - 7), D2D1::Point2F(cx, cy + 7), m_text, 1.5f);
                        Text(L"now", m_small, m_text, cx + 6.0f, cy - sh, 50.0f, sh);
                    }
                    wchar_t b[48];
                    swprintf(b, 48, L"%.0f", ry.hi); Text(b, m_small, m_dim, sx, py, px - sx - 2, sh);
                    swprintf(b, 48, L"%.0f", ry.lo); Text(b, m_small, m_dim, sx, py + ph - sh, px - sx - 2, sh);
                    Text(CF(rx.lo, rx.hi), m_small, m_dim, px, py + ph, pw, sh, DWRITE_TEXT_ALIGNMENT_CENTER);
                }
                // The model's own words, wrapped: what it says, or why it says nothing.
                m_small->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
                Text(sc.caption.empty() ? L"No model yet" : sc.caption, m_small,
                     fit.confident ? m_text : m_dim, sx, py + ph + sh, sw, 2 * sh);
                m_small->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            }
        }

        m_chrome.Draw(m_rt, m_dwrite, m_w);
        m_rt->EndDraw();
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        TemperatureWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = static_cast<TemperatureWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->m_hwnd = hwnd;
        } else {
            self = reinterpret_cast<TemperatureWindow*>(
                GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wp, lp);

        LRESULT chromeResult = 0;
        if (self->m_chrome.Filter(hwnd, msg, wp, lp, chromeResult))
            return chromeResult;

        switch (msg) {
            case WM_PAINT: {
                PAINTSTRUCT ps;
                BeginPaint(hwnd, &ps);
                self->Draw();
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_SIZE:
                self->OnResize(LOWORD(lp), HIWORD(lp));
                return 0;
            case WM_KEYDOWN:
                if (wp == VK_F11) { self->ToggleFullscreen(); return 0; }
                if (wp == VK_ESCAPE) {
                    if (self->m_fullscreen) self->ToggleFullscreen();
                    else                    self->Hide();
                    return 0;
                }
                break;
            case WM_ERASEBKGND:
                return 1;
            case WM_CLOSE:
                self->Hide();
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    HWND                    m_hwnd    = nullptr;
    ID2D1Factory*           m_factory = nullptr;
    IDWriteFactory*         m_dwrite  = nullptr;
    WindowChrome            m_chrome;
    ID2D1HwndRenderTarget*  m_rt      = nullptr;
    IDWriteTextFormat*      m_font    = nullptr;
    IDWriteTextFormat*      m_small   = nullptr;
    ID2D1StrokeStyle*       m_dash    = nullptr;
    ID2D1StrokeStyle*       m_dot     = nullptr;
    ID2D1SolidColorBrush*   m_text = nullptr;
    ID2D1SolidColorBrush*   m_accent = nullptr;
    ID2D1SolidColorBrush*   m_dim = nullptr;
    ID2D1SolidColorBrush*   m_line = nullptr;
    ID2D1SolidColorBrush*   m_warn = nullptr;
    unsigned                m_brushGen = 0;
    int                     m_w = 1100, m_h = 520;
    bool                    m_fullscreen = false;
    WINDOWPLACEMENT         m_savedPlacement = {};
    RECT                    m_windowedRect = {};   // screen rect before going full screen
    int64_t                 m_lastPaintMs = 0;

    std::mutex                       m_mx;          // all below: the readout loop and the autofocus thread
    core::focusenv::History          m_hist;
    core::focusenv::WeatherNote      m_wx;
    std::string                      m_dewRisk;
    core::focusenv::Scatter          m_scatter;
    core::focustemp::Fit             m_fit;
    bool                             m_hasFit = false;
    std::wstring                     m_modelLabel;
};

} // namespace raduk::gui
