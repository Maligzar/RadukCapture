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
// and on the right, above, one autofocus run (phase 174.6, core/AfRun.h):
// its V-curve with each sample's error bar, the robust fit and its minimum,
// the trend lines, the details and whether the run is trusted, any past run
// picked with the arrows (the keys or the ◀ ▶ on the title line, or a click
// on an AF mark); below, focus against the focuser's temperature with the
// model's line (core/FocusTempModel.h), every night shifted onto the
// latest night's offset, where focus is now, and the run on view ringed. A header gives the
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
#include "../core/AfRun.h"
#include "../core/FocusHud.h"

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

    // Phase 174.6: every autofocus run on this rig and train, oldest first.
    // The newest is on view unless the owner has stepped back to an older
    // one, which stays on view while it is still in the list.
    void SetRuns(std::vector<core::afrun::Run> runs, double slopePerC) {
        {
            std::lock_guard<std::mutex> lk(m_mx);
            const std::string keep = (!m_followNewest && m_sel >= 0 && m_sel < (int)m_runs.size())
                                         ? m_runs[(size_t)m_sel].id : std::string();
            m_runs = std::move(runs);
            m_slope = slopePerC;
            m_sel = (int)m_runs.size() - 1;
            if (!keep.empty())
                for (size_t i = 0; i < m_runs.size(); ++i)
                    if (m_runs[i].id == keep) m_sel = (int)i;
        }
        if (IsVisible()) InvalidateRect(m_hwnd, nullptr, FALSE);
    }

    // Phase 174.7: the window in four lines, for the main view's HUD;
    // 174.8: and its FOCUS line, from the same history under the same lock.
    core::focushud::Readout Hud(int64_t nowUnix) {
        std::lock_guard<std::mutex> lk(m_mx);
        return core::focushud::Build(m_hist, m_hasFit ? &m_fit : nullptr,
                                     m_runs.empty() ? nullptr : &m_runs.back(), nowUnix, m_dewRisk);
    }

    // Phase 189.1: the mirror against the air, from the same history
    // (core/ThermalFeed.h), for the log, the run record and Dash.
    core::thermalfeed::Now Thermal() {
        std::lock_guard<std::mutex> lk(m_mx);
        return core::thermalfeed::Assess(m_hist);
    }

    // The focuser's trend over the last hour, C per hour (NaN until half
    // an hour of readings): written with each sweep, so the model's points
    // say how settled the tube was.
    double FocuserRateCPerHour() {
        std::lock_guard<std::mutex> lk(m_mx);
        return core::focusenv::RateCPerHour(m_hist.Points(), &Sample::focC);
    }

    // A temperature from a source plugged in later (core/FocusEnv.h kAux).
    // 2026-12-23: with the key the panel and the legend show ("RING").
    void SetAuxName(int slot, const std::string& name, const std::wstring& key = std::wstring()) {
        if (slot < 0 || slot >= core::focusenv::kAux) return;
        std::lock_guard<std::mutex> lk(m_mx);
        m_hist.auxName[slot] = name;
        m_hist.auxKey[slot] = key;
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
        // Read from across the room at night (owner, 2026-12-13: "needs bigger
        // fonts"). Both sizes follow the window: the smaller of its width and
        // height decides, so a short wide window still fits its lanes.
        const float base = (std::max)(14.0f, (std::min)(32.0f,
                               (std::min)((float)m_w / 58.0f, (float)m_h / 20.0f)));
        make(m_font,  base);
        make(m_small, (std::max)(12.0f, base * 0.82f));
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

    // Width of a run of text in a format, in pixels.
    float TextW(const std::wstring& s, IDWriteTextFormat* f) const {
        if (!m_dwrite || !f || s.empty()) return 0.0f;
        IDWriteTextLayout* l = nullptr;
        if (FAILED(m_dwrite->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 100000.0f, 1000.0f, &l)) || !l)
            return f->GetFontSize() * 0.62f * (float)s.size();
        DWRITE_TEXT_METRICS tm = {};
        l->GetMetrics(&tm);
        l->Release();
        return tm.widthIncludingTrailingWhitespace;
    }

    // A header line is items joined by three spaces. Lay them out left to
    // right and start a new line where the next item would not fit, so
    // nothing runs off the right edge. Returns the lines used.
    int Flow(const std::wstring& s, IDWriteTextFormat* f, ID2D1SolidColorBrush* b,
             float x, float y, float w, float lineH) {
        std::vector<std::wstring> items;
        size_t at = 0;
        while (at <= s.size()) {
            const size_t k = s.find(L"   ", at);
            std::wstring it = s.substr(at, k == std::wstring::npos ? std::wstring::npos : k - at);
            if (!it.empty()) items.push_back(it);
            if (k == std::wstring::npos) break;
            at = k + 3;
        }
        if (items.empty()) return 0;
        const float gap = TextW(L"   ", f);
        int line = 0;
        float cx = x;
        for (const auto& it : items) {
            const float iw = TextW(it, f);
            if (cx > x && cx + iw > x + w) { ++line; cx = x; }
            Text(it, f, b, cx, y + line * lineH, (std::max)(iw + 2.0f, x + w - cx), lineH);
            cx += iw + gap;
        }
        return line + 1;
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

    // A lane or axis range in the unit chosen in Settings (Celsius underneath).
    static std::wstring CF(double lo, double hi) {
        return core::TempRange(lo, hi);
    }

    // ── the run on view (phase 174.6) ──
    void StepRun(int d) {
        {
            std::lock_guard<std::mutex> lk(m_mx);
            const int n = (int)m_runs.size();
            if (n == 0) return;
            if (m_sel < 0 || m_sel >= n) m_sel = n - 1;
            m_sel = (std::max)(0, (std::min)(n - 1, m_sel + d));
            m_followNewest = m_sel == n - 1;
        }
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }
    // A click on the lanes near an AF mark puts the run nearest that time on view.
    bool PickRunAt(float x, float y) {
        if (m_laneW <= 0 || x < m_laneX - 6 || x > m_laneX + m_laneW + 6 || y < m_laneTop || y > m_laneBot) return false;
        if (m_laneT1 <= m_laneT0) return false;
        const int64_t t = m_laneT0 + (int64_t)((double)(x - m_laneX) / m_laneW * (double)(m_laneT1 - m_laneT0));
        const int64_t slack = (int64_t)(12.0 / m_laneW * (double)(m_laneT1 - m_laneT0));   // 12 px either side
        {
            std::lock_guard<std::mutex> lk(m_mx);
            int best = -1;
            int64_t bd = slack + 1;
            for (size_t i = 0; i < m_runs.size(); ++i) {
                const int64_t d = std::llabs(m_runs[i].unixSec * 1000 - t);
                if (d < bd) { bd = d; best = (int)i; }
            }
            if (best < 0) return false;
            m_sel = best;
            m_followNewest = best == (int)m_runs.size() - 1;
        }
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return true;
    }

    static std::wstring W(const std::string& s) {
        std::wstring o;
        int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
        if (n > 0) { o.resize((size_t)n); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &o[0], n); }
        return o;
    }
    static std::wstring Deg(double c) {
        if (!std::isfinite(c)) return L"—";
        return core::Temp(c, 1);   // one unit, the one chosen in Settings
    }

    // The run: title and picker, its verdict, the V-curve, the details.
    void DrawRun(float x, float y, float w, float h, const core::afrun::Run* r, int at, int count, float k) {
        namespace ar = core::afrun;
        const float ss = m_small->GetFontSize(), sh = ss * 1.4f;
        m_prevHit = m_nextHit = D2D1::RectF(0, 0, 0, 0);
        Text(L"AUTOFOCUS RUN", m_small, m_text, x, y, w, sh);
        if (count > 0) {
            wchar_t b[64];
            swprintf(b, 64, L"%d of %d", at + 1, count);
            const float arrowW = TextW(L"◀", m_small) + ss * 0.8f;
            const float numW = TextW(b, m_small) + ss * 0.6f;
            const float rx = x + w;
            m_nextHit = D2D1::RectF(rx - arrowW, y, rx, y + sh);
            m_prevHit = D2D1::RectF(rx - 2 * arrowW - numW, y, rx - arrowW - numW, y + sh);
            Text(L"▶", m_small, at + 1 < count ? m_accent : m_dim, m_nextHit.left, y, arrowW, sh, DWRITE_TEXT_ALIGNMENT_CENTER);
            Text(b, m_small, m_text, rx - arrowW - numW, y, numW, sh, DWRITE_TEXT_ALIGNMENT_CENTER);
            Text(L"◀", m_small, at > 0 ? m_accent : m_dim, m_prevHit.left, y, arrowW, sh, DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        if (!r) {
            Text(L"No autofocus runs on this rig yet", m_small, m_dim, x, y + sh, w, sh);
            return;
        }
        // The verdict line: when, what, and whether it is trusted.
        {
            const time_t t = (time_t)r->unixSec;
            tm lt = {};
            localtime_s(&lt, &t);
            wchar_t when[40];
            wcsftime(when, 40, L"%d %b %H:%M", &lt);
            std::wstring line = std::wstring(when) + L"   " + W(r->target.empty() ? std::string("no target") : r->target);
            if (!r->filter.empty()) line += L", " + W(r->filter);
            if (r->kind != "sweep") line += L"   " + W(r->kind);
            const bool good = r->fit.Good();
            const bool noCurve = r->fit.verdict == "no curve";
            std::wstring v = good ? L"trusted" : noCurve ? L"no curve" : W(r->fit.verdict == "failed" ? "FAILED" : "POOR");
            if (!good && !noCurve && !r->fit.why.empty()) v += L": " + W(r->fit.why);
            if (!good && !noCurve) v += L" (kept out of the model)";
            m_small->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            Text(line, m_small, m_dim, x, y + sh, w, sh);
            Text(v, m_small, good ? m_accent : noCurve ? m_dim : m_warn, x, y + 2 * sh, w, sh);
        }

        // The details first (they take the lines they need), the plot gets the rest.
        std::vector<std::wstring> det;
        {
            wchar_t b[200];
            const bool hfd = r->metric == "HFD px";
            std::wstring best;
            swprintf(b, 200, L"Best %d", r->result); best = b;
            if (std::isfinite(r->atBest)) { swprintf(b, 200, hfd ? L"   HFD %.2f px" : L"   score %.3f", r->atBest); best += b; }
            if (r->fit.ok) {
                swprintf(b, 200, L"   R² %.2f", r->fit.r2); best += b;
                if (r->fit.left.ok && r->fit.right.ok) { swprintf(b, 200, L" (L %.2f | R %.2f)", r->fit.left.r2, r->fit.right.r2); best += b; }
                swprintf(b, 200, L"   %hs minimum %.0f", r->fit.method.c_str(), r->fit.vertexPos); best += b;
            }
            det.push_back(best);
            std::wstring env = L"Focuser " + Deg(r->focC);
            if (std::isfinite(r->airC)) env += L"   air " + Deg(r->airC);
            if (std::isfinite(r->durationS)) {
                swprintf(b, 200, L"   took %d:%04.1f", (int)(r->durationS / 60.0), std::fmod(r->durationS, 60.0)); env += b;
            }
            swprintf(b, 200, L"   %d of %d samples", r->fit.used, (int)r->curve.size()); env += b;
            if (r->fit.dropped > 0) { swprintf(b, 200, L", %d set aside", r->fit.dropped); env += b; }
            det.push_back(env);
            std::wstring set;
            if (r->stepSize > 0) {
                swprintf(b, 200, L"Steps %d × %d   %d frames   settle %d ms", r->stepSize, r->points, r->framesPerPoint, r->settleMs); set = b;
                if (r->overshoot > 0) { swprintf(b, 200, L"   overshoot %d", r->overshoot); set += b; }
                if (r->backlash >= 0) { swprintf(b, 200, L"   backlash %d", r->backlash); set += b; }
            } else {
                set = L"Settings not recorded (a run from before 174.6)";
            }
            if (r->fineUsed && r->finePeak >= 0) { swprintf(b, 200, L"   fine pass %d pts, peak %d", r->finePoints, r->finePeak); set += b; }
            det.push_back(set);
        }
        const float plotTop = y + 3 * sh + 4.0f;
        float detH = 0;
        // Lay the details out off-screen to know their height: each wraps by item.
        auto lines = [&](const std::wstring& s2) {
            const float gap = TextW(L"   ", m_small);
            int line = 1; float cx = 0;
            size_t a = 0;
            while (a <= s2.size()) {
                const size_t kq = s2.find(L"   ", a);
                const std::wstring it = s2.substr(a, kq == std::wstring::npos ? std::wstring::npos : kq - a);
                if (!it.empty()) {
                    const float iw = TextW(it, m_small);
                    if (cx > 0 && cx + iw > w) { ++line; cx = 0; }
                    cx += iw + gap;
                }
                if (kq == std::wstring::npos) break;
                a = kq + 3;
            }
            return line;
        };
        int keepDet = (int)det.size();
        auto heightOf = [&](int n) { float t = 0; for (int i = 0; i < n; ++i) t += lines(det[(size_t)i]) * sh; return t; };
        while (keepDet > 0 && (y + h) - heightOf(keepDet) - sh - plotTop < 60.0f * k) --keepDet;
        detH = heightOf(keepDet);
        const float yLab = TextW(L"00.0", m_small) + ss * 0.5f;
        const float px = x + yLab, pw = w - yLab;
        const float py = plotTop, ph = (y + h) - detH - sh - plotTop;
        {
            float dy = py + ph + sh;
            for (int i = 0; i < keepDet; ++i)
                dy += Flow(det[(size_t)i], m_small, i == 0 ? m_text : m_dim, x, dy, w, sh) * sh;
        }
        if (ph < 30.0f || pw < 60.0f) return;
        m_rt->DrawRectangle(D2D1::RectF(px, py, px + pw, py + ph), m_line, 1.0f);
        if (r->curve.empty()) {
            // Wrapped inside the box: a narrow column cut it off mid-sentence
            // (the owner's screenshot, 2026-12-14).
            m_small->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
            Text(L"No curve: this kind of run moves without sweeping", m_small, m_dim,
                 px + ss * 0.5f, py + ss * 0.2f, pw - ss, ph - ss * 0.2f);
            m_small->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            return;
        }
        double xlo = INFINITY, xhi = -INFINITY, ylo = INFINITY, yhi = -INFINITY;
        for (const auto& p : r->curve) {
            if (!std::isfinite(p.pos)) continue;
            xlo = (std::min)(xlo, p.pos); xhi = (std::max)(xhi, p.pos);
            if (std::isfinite(p.y)) { ylo = (std::min)(ylo, p.y - p.err); yhi = (std::max)(yhi, p.y + p.err); }
        }
        if (r->fit.ok && std::isfinite(r->fit.vertexY)) ylo = (std::min)(ylo, r->fit.vertexY);
        if (!(xhi > xlo) || !(yhi > ylo)) return;
        const double ypad = (yhi - ylo) * 0.06;
        ylo = (std::max)(0.0, ylo - ypad); yhi += ypad;
        const double xpad = (xhi - xlo) * 0.03;
        xlo -= xpad; xhi += xpad;
        auto X = [&](double v) { return px + (float)((v - xlo) / (xhi - xlo)) * pw; };
        auto Y = [&](double v) { return py + ph - (float)((v - ylo) / (yhi - ylo)) * ph; };
        auto clampY = [&](float v) { return (std::max)(py, (std::min)(py + ph, v)); };

        // The result, where the focuser was left.
        if (r->result > xlo && r->result < xhi)
            m_rt->DrawLine(D2D1::Point2F(X(r->result), py), D2D1::Point2F(X(r->result), py + ph), m_dim, 1.0f * k, m_dash);
        // The trend lines, each from its side's end to where they meet.
        if (r->fit.left.ok && r->fit.right.ok && std::isfinite(r->fit.crossPos)) {
            const auto& L = r->fit.left; const auto& R = r->fit.right;
            const double c = r->fit.crossPos;
            m_rt->DrawLine(D2D1::Point2F(X(xlo), clampY(Y(L.icpt + L.slope * xlo))),
                           D2D1::Point2F(X(c), clampY(Y(L.icpt + L.slope * c))), m_dim, 1.2f * k, m_dot);
            m_rt->DrawLine(D2D1::Point2F(X(c), clampY(Y(R.icpt + R.slope * c))),
                           D2D1::Point2F(X(xhi), clampY(Y(R.icpt + R.slope * xhi))), m_dim, 1.2f * k, m_dot);
        }
        // The fitted curve, and its minimum.
        if (r->fit.ok) {
            D2D1_POINT_2F prev = {};
            for (int i = 0; i <= 80; ++i) {
                const double xv = xlo + (xhi - xlo) * i / 80.0;
                const D2D1_POINT_2F pt = D2D1::Point2F(X(xv), clampY(Y(r->fit.At(xv))));
                if (i) m_rt->DrawLine(prev, pt, r->fit.Good() ? m_accent : m_warn, 1.8f * k);
                prev = pt;
            }
            const float vx = X(r->fit.vertexPos), vy = Y(r->fit.vertexY), a = 6.0f * k;
            m_rt->DrawLine(D2D1::Point2F(vx - a, vy + a), D2D1::Point2F(vx, vy), m_text, 1.6f * k);
            m_rt->DrawLine(D2D1::Point2F(vx + a, vy + a), D2D1::Point2F(vx, vy), m_text, 1.6f * k);
        }
        // The samples: each with its error bar; one set aside is a cross.
        for (const auto& p : r->curve) {
            if (!std::isfinite(p.pos) || !std::isfinite(p.y) || p.y <= 0) continue;
            const float cx = X(p.pos), cy = Y(p.y);
            if (p.err > 0) {
                const float y0 = clampY(Y(p.y - p.err)), y1 = clampY(Y(p.y + p.err)), cap = 3.0f * k;
                ID2D1SolidColorBrush* eb = p.dropped ? m_dim : m_text;
                m_rt->DrawLine(D2D1::Point2F(cx, y0), D2D1::Point2F(cx, y1), eb, 1.0f * k);
                m_rt->DrawLine(D2D1::Point2F(cx - cap, y0), D2D1::Point2F(cx + cap, y0), eb, 1.0f * k);
                m_rt->DrawLine(D2D1::Point2F(cx - cap, y1), D2D1::Point2F(cx + cap, y1), eb, 1.0f * k);
            }
            if (p.dropped) {
                const float a = 4.5f * k;
                m_rt->DrawLine(D2D1::Point2F(cx - a, cy - a), D2D1::Point2F(cx + a, cy + a), m_warn, 1.6f * k);
                m_rt->DrawLine(D2D1::Point2F(cx - a, cy + a), D2D1::Point2F(cx + a, cy - a), m_warn, 1.6f * k);
            } else {
                m_rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 3.8f * k, 3.8f * k), m_text);
            }
        }
        wchar_t b[48];
        swprintf(b, 48, L"%.1f", yhi); Text(b, m_small, m_dim, x, py, yLab - ss * 0.3f, sh, DWRITE_TEXT_ALIGNMENT_TRAILING);
        swprintf(b, 48, L"%.1f", ylo); Text(b, m_small, m_dim, x, py + ph - sh, yLab - ss * 0.3f, sh, DWRITE_TEXT_ALIGNMENT_TRAILING);
        Text(r->metric == "HFD px" ? L"HFD" : L"edge", m_small, m_dim, x, py + ph * 0.5f - sh * 0.5f, yLab, sh);
        swprintf(b, 48, L"%.0f", xlo + xpad); Text(b, m_small, m_dim, px, py + ph, pw * 0.5f, sh);
        swprintf(b, 48, L"%.0f", xhi - xpad); Text(b, m_small, m_dim, px + pw * 0.5f, py + ph, pw * 0.5f, sh, DWRITE_TEXT_ALIGNMENT_TRAILING);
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
        core::afrun::Run run;           // the run on view (174.6)
        bool haveRun = false;
        int runAt = -1, runCount = 0;
        double sinceBaseC = NAN;        // the HUD's fallback baseline too
        {
            std::lock_guard<std::mutex> lk(m_mx);
            if (!m_runs.empty()) sinceBaseC = core::focushud::RunBaseC(&m_runs.back(), (int64_t)std::time(nullptr));
            hist = m_hist;
            wx = m_wx; sc = m_scatter; fit = m_fit; hasFit = m_hasFit;
            dewRisk = m_dewRisk; modelLabel = m_modelLabel;
            runCount = (int)m_runs.size();
            if (runCount > 0) {
                if (m_sel < 0 || m_sel >= runCount || m_followNewest) m_sel = runCount - 1;
                runAt = m_sel; run = m_runs[(size_t)m_sel]; haveRun = true;
            }
        }
        pts.assign(hist.Points().begin(), hist.Points().end());
        marks.assign(hist.Markers().begin(), hist.Markers().end());

        m_rt->BeginDraw();
        m_rt->Clear(Theme::Color(Theme::BG_VOID));

        const float fs = m_font->GetFontSize(), ss = m_small->GetFontSize();
        const float k = fs / 16.0f;                    // marks and strokes grow with the text
        const float pad = (std::max)(12.0f, fs * 0.8f);
        const float top = (float)m_chrome.CaptionHeight() + 6.0f;
        const float fh = fs * 1.4f;
        const float sh = ss * 1.4f;
        const float W = (float)m_w, H = (float)m_h;

        // ── header: wraps by item instead of running off the edge ──
        int headLines = 1;
        if (hist.HasNow()) {
            const bool dew = dewRisk == "warning" || dewRisk == "elevated";
            headLines = Flow(core::focusenv::HeaderAir(hist.Now(), wx), m_font, dew ? m_warn : m_text,
                             pad, top, W - 2 * pad, fh);
            headLines += Flow(core::focusenv::HeaderFocus(hist, hasFit ? &fit : nullptr, sinceBaseC), m_font, m_accent,
                              pad, top + headLines * fh, W - 2 * pad, fh);
        } else {
            Text(L"Waiting for the first reading", m_font, m_dim, pad, top, W - 2 * pad, fh);
        }

        // ── layout ──
        const float bodyTop = top + headLines * fh + fs * 0.6f;
        const float bodyBot = H - pad - sh;            // the time axis below
        const float labW = TextW(L"-15…105°F", m_small) + ss;   // widest lane label
        // The focus-vs-temperature chart takes a fixed share of a wide window,
        // so its plot grows with the window instead of stopping at a cap.
        const bool scatterOn = W >= labW + 640.0f;
        const float scW = scatterOn ? W * 0.40f : 0.0f;   // 174.6: the run above, the model below
        const float lx = pad + labW, lw = W - pad - lx - (scatterOn ? scW + 2 * pad : 0.0f);
        const float bodyH = bodyBot - bodyTop;
        if (bodyH > 60.0f && lw > 80.0f) {
            const float gap = (std::max)(8.0f, ss * 0.5f);
            const float hFoc = (bodyH - 2 * gap) * 0.30f, hTmp = (bodyH - 2 * gap) * 0.44f;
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
            m_laneX = lx; m_laneW = lw; m_laneTop = yFoc; m_laneBot = yAir + hAir; m_laneT0 = t0; m_laneT1 = t1;
            // 174.6: the live sharpness behind it, on its own scale: focus
            // drifting between runs shows as this sagging between AF marks.
            {
                std::vector<double> sv;
                for (const auto& p : pts) sv.push_back(p.sharpPct);
                core::focusenv::Range rs = core::focusenv::RangeOf(sv, 1.0);
                if (rs.Valid()) {
                    rs.lo = (std::max)(0.0, rs.lo);
                    Series(pts, [](const Sample& s) { return s.sharpPct; }, rs, lx, yFoc, lw, hFoc, t0, t1, m_dim, 1.2f * k, m_dot);
                    if (hFoc >= 3 * sh) Text(L"· · sharp", m_small, m_dim, pad, yFoc + sh, labW, sh);
                }
            }
            Series(pts, [](const Sample& s) { return s.focPos; }, rFoc, lx, yFoc, lw, hFoc, t0, t1, m_accent, 2.0f * k);
            Text(L"FOCUS", m_small, m_accent, pad, yFoc, labW, sh);
            if (rFoc.Valid()) {
                wchar_t b[48];
                swprintf(b, 48, L"%.0f", rFoc.hi); Text(b, m_small, m_dim, pad, yFoc, labW - ss, sh, DWRITE_TEXT_ALIGNMENT_TRAILING);
                swprintf(b, 48, L"%.0f", rFoc.lo); Text(b, m_small, m_dim, pad, yFoc + hFoc - sh, labW - ss, sh, DWRITE_TEXT_ALIGNMENT_TRAILING);
            }

            // TEMP
            v.clear();
            for (const auto& p : pts) {
                v.push_back(p.focC); v.push_back(p.airC); v.push_back(p.dewC); v.push_back(p.camC);
                for (int a = 0; a < core::focusenv::kAux; ++a) v.push_back(p.aux[a]);
            }
            const auto rTmp = core::focusenv::RangeOf(v, 2.0);
            Series(pts, [](const Sample& s) { return s.camC; }, rTmp, lx, yTmp, lw, hTmp, t0, t1, m_dim, 1.2f * k);
            Series(pts, [](const Sample& s) { return s.dewC; }, rTmp, lx, yTmp, lw, hTmp, t0, t1, m_dim, 1.6f * k, m_dash);
            for (int a = 0; a < core::focusenv::kAux; ++a)
                if (!hist.auxName[a].empty())
                    Series(pts, [a](const Sample& s) { return s.aux[a]; }, rTmp, lx, yTmp, lw, hTmp, t0, t1, m_text, 1.4f * k, m_dot);
            Series(pts, [](const Sample& s) { return s.airC; }, rTmp, lx, yTmp, lw, hTmp, t0, t1, m_text, 1.6f * k);
            Series(pts, [](const Sample& s) { return s.focC; }, rTmp, lx, yTmp, lw, hTmp, t0, t1, m_accent, 2.2f * k);
            Text(L"TEMP", m_small, m_text, pad, yTmp, labW, sh);
            {
                // Two legend entries a line; a short lane shows what fits
                // between the title and the range, in this order.
                struct Key { const wchar_t* a; ID2D1SolidColorBrush* ba; const wchar_t* b; ID2D1SolidColorBrush* bb; };
                const Key keys[] = { { L"focuser", m_accent, L"air", m_text },
                                     { L"- - dew", m_dim, L"camera", m_dim } };
                float y = yTmp + sh;
                for (const auto& key : keys) {
                    if (y + sh > yTmp + hTmp - sh + 1.0f) break;
                    Text(key.a, m_small, key.ba, pad, y, labW, sh);
                    Text(key.b, m_small, key.bb, pad + TextW(key.a, m_small) + ss * 0.8f, y, labW, sh);
                    y += sh;
                }
                // 2026-12-23: the aux sources (the dew heater's ring and
                // its air sensor), dotted, by name.
                std::wstring aux;
                for (int a = 0; a < core::focusenv::kAux; ++a)
                    if (!hist.auxName[a].empty()) {
                        std::wstring k = hist.auxKey[a].empty() ? L"aux" + std::to_wstring(a + 1) : hist.auxKey[a];
                        for (auto& c : k) c = (wchar_t)towlower(c);
                        aux += (aux.empty() ? L"\u00B7\u00B7 " : L" ") + k;
                    }
                if (!aux.empty() && y + sh <= yTmp + hTmp - sh + 1.0f)
                    Text(aux.c_str(), m_small, m_text, pad, y, labW, sh);
            }
            if (rTmp.Valid()) Text(CF(rTmp.lo, rTmp.hi), m_small, m_dim, pad, yTmp + hTmp - sh, labW, sh);

            // AIR: humidity and cloud, 0-100
            const core::focusenv::Range r100{0.0, 100.0};
            Series(pts, [](const Sample& s) { return s.cloudPct; }, r100, lx, yAir, lw, hAir, t0, t1, m_dim, 1.6f * k, m_dash);
            Series(pts, [](const Sample& s) { return s.humPct; }, r100, lx, yAir, lw, hAir, t0, t1, m_text, 1.6f * k);
            Text(L"RH", m_small, m_text, pad, yAir, labW, sh);
            Text(L"- - cloud", m_small, m_dim, pad + TextW(L"RH", m_small) + ss * 0.8f, yAir, labW, sh);
            if (hAir >= 2 * sh) Text(L"0…100%", m_small, m_dim, pad, yAir + hAir - sh, labW, sh);

            // Markers, through all three lanes.
            for (const auto& m : marks) {
                if (m.unixMs < t0 || m.unixMs > t1) continue;
                const float mx = lx + (float)((double)(m.unixMs - t0) / (double)(t1 - t0)) * lw;
                const bool af = m.kind == core::focusenv::MarkKind::Sweep;
                ID2D1SolidColorBrush* b = af && m.ok ? m_accent : m_dim;
                m_rt->DrawLine(D2D1::Point2F(mx, yFoc), D2D1::Point2F(mx, yAir + hAir), b, 1.2f * k,
                               m.ok ? nullptr : m_dash);
                const bool onView = haveRun && std::llabs(run.unixSec * 1000 - m.unixMs) < 5000;
                if (onView) m_rt->DrawLine(D2D1::Point2F(mx, yFoc), D2D1::Point2F(mx, yAir + hAir), m_text, 2.6f * k);
                Text(af ? (m.ok ? L"AF" : L"AF?") : L"K", m_small, onView ? m_text : b, mx + 3.0f, yFoc, ss * 3.0f, sh);
            }

            // Time axis.
            if (!pts.empty()) {
                const float cw = TextW(L"00:00", m_small) + 4.0f;
                Text(Clock(t0), m_small, m_dim, lx, bodyBot, cw, sh);
                Text(Clock(t1), m_small, m_dim, lx + lw - cw, bodyBot, cw, sh,
                     DWRITE_TEXT_ALIGNMENT_TRAILING);
                const int64_t hour = 3600000LL;
                for (int64_t t = (t0 / hour + 1) * hour; t < t1; t += hour) {
                    const float tx = lx + (float)((double)(t - t0) / (double)(t1 - t0)) * lw;
                    m_rt->DrawLine(D2D1::Point2F(tx, bodyTop), D2D1::Point2F(tx, bodyBot), m_line, 1.0f);
                    if (tx - lx > 1.6f * cw && lx + lw - tx > 1.6f * cw)
                        Text(Clock(t), m_small, m_dim, tx - cw * 0.5f, bodyBot, cw, sh, DWRITE_TEXT_ALIGNMENT_CENTER);
                }
            }
        }

        // ── focus against temperature ──
        // The run on view takes the upper part of the right column; the model
        // what is left, at least nine lines' worth when the window is short.
        const float runH = (std::max)(bodyH * 0.58f, (std::min)(bodyH - 9.0f * sh, 12.0f * sh));
        if (!scatterOn) m_prevHit = m_nextHit = D2D1::RectF(0, 0, 0, 0);
        if (scatterOn && bodyH > 120.0f) {
            DrawRun(W - pad - scW, bodyTop, scW, runH, haveRun ? &run : nullptr, runAt, runCount, k);
            const float sx = W - pad - scW, sy = bodyTop + runH + sh * 0.6f, sw = scW;
            Text(L"FOCUS vs FOCUSER TEMP", m_small, m_text, sx, sy, sw, sh);
            Text(modelLabel.empty() ? L"no target yet" : modelLabel, m_small, m_dim, sx, sy + sh, sw, sh);
            const float px = sx + TextW(L"000000", m_small) + ss * 0.5f, py = sy + 2 * sh + 4.0f;
            const float pw = sx + sw - px, ph = bodyBot - 3 * sh - py;   // axis line, then two caption lines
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
                                       fit.confident ? m_accent : m_dim, 1.8f * k, fit.confident ? nullptr : m_dash);
                    for (const auto& p : sc.pts) {
                        const D2D1_ELLIPSE e = D2D1::Ellipse(D2D1::Point2F(X(p.tempC), Y(p.pos)),
                                                             (p.paired ? 4.5f : 3.5f) * k, (p.paired ? 4.5f : 3.5f) * k);
                        if (p.latest) m_rt->FillEllipse(e, m_accent);
                        else m_rt->DrawEllipse(e, p.paired ? m_text : m_dim, 1.4f * k);
                        if (haveRun && !p.id.empty() && p.id == run.id)
                            m_rt->DrawEllipse(D2D1::Ellipse(e.point, 9.0f * k, 9.0f * k), m_text, 1.8f * k);
                    }
                    if (nowOn) {
                        const float cx = X(n.focC), cy = Y(n.focPos);
                        const float a = 8.0f * k;
                        m_rt->DrawLine(D2D1::Point2F(cx - a, cy), D2D1::Point2F(cx + a, cy), m_text, 1.8f * k);
                        m_rt->DrawLine(D2D1::Point2F(cx, cy - a), D2D1::Point2F(cx, cy + a), m_text, 1.8f * k);
                        Text(L"now", m_small, m_text, cx + a, cy - sh, ss * 3.0f, sh);
                    }
                    wchar_t b[48];
                    swprintf(b, 48, L"%.0f", ry.hi); Text(b, m_small, m_dim, sx, py, px - sx - 2, sh);
                    swprintf(b, 48, L"%.0f", ry.lo); Text(b, m_small, m_dim, sx, py + ph - sh, px - sx - 2, sh);
                    Text(CF(rx.lo, rx.hi), m_small, m_dim, px, py + ph, pw, sh, DWRITE_TEXT_ALIGNMENT_CENTER);
                }
                // The model's own words, wrapped: what it says, or why it says nothing.
                m_small->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
                // Worded at paint time, so a change of unit in Settings shows at once.
                if (hasFit && !sc.caption.empty())
                    sc.caption = core::focusenv::ScatterCaption(fit, !sc.pts.empty());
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
                // 174.6: older and newer autofocus runs.
                if (wp == VK_LEFT || wp == VK_PRIOR)  { self->StepRun(-1); return 0; }
                if (wp == VK_RIGHT || wp == VK_NEXT)  { self->StepRun(+1); return 0; }
                if (wp == VK_HOME) { self->StepRun(-100000); return 0; }
                if (wp == VK_END)  { self->StepRun(+100000); return 0; }
                if (wp == VK_ESCAPE) {
                    if (self->m_fullscreen) self->ToggleFullscreen();
                    else                    self->Hide();
                    return 0;
                }
                break;
            case WM_LBUTTONDOWN: {
                const float x = (float)(short)LOWORD(lp), y = (float)(short)HIWORD(lp);
                auto in = [&](const D2D1_RECT_F& r) { return r.right > r.left && x >= r.left && x <= r.right && y >= r.top && y <= r.bottom; };
                if (in(self->m_prevHit)) { self->StepRun(-1); return 0; }
                if (in(self->m_nextHit)) { self->StepRun(+1); return 0; }
                if (self->PickRunAt(x, y)) return 0;
                break;
            }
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
    std::vector<core::afrun::Run>    m_runs;        // 174.6, oldest first
    int                              m_sel = -1;    // the run on view
    bool                             m_followNewest = true;
    double                           m_slope = NAN; // the model's steps per C, for the run's details

    // Hit areas from the last paint (the UI thread's own).
    D2D1_RECT_F m_prevHit = {}, m_nextHit = {};
    float m_laneX = 0, m_laneW = 0, m_laneTop = 0, m_laneBot = 0;
    int64_t m_laneT0 = 0, m_laneT1 = 0;
};

} // namespace raduk::gui
