#pragma once
// ============================================================
// TelemetryDeck.h -- phase 212.0: one telemetry window, in 3D
//
// The owner, 2026-12-20: "The external temp focus and other telemetry
// panels that I display on the monitor need to be combined now into one
// telemetry panel. It should be high quality with 3d graphics since it does
// not compete with anything else for resources. Take the UI panel changes
// as the baseline and then upscale for being able to view when you don't
// have any object viewer on the screen. Be creative."
//
// So the four spare-screen windows (Histogram, Sharpness, Focus and
// temperature, Status) are one: this. Its keys are theirs (Shift+H,
// Shift+T and the rest open it); the Focus and temperature window, with its
// AF run curve and the focus-against-temperature fit, still opens from here
// with A, because nothing else draws those.
//
// HOW IT STAYS OUT OF CAPTURE'S WAY
//
// The 3D is drawn by core/Raster3D.h on a thread of its own, in Windows'
// background mode (lowest CPU priority, and low disk and memory priority,
// so it never queues ahead of the SER writer), at a rate and a size that
// core/DeckBudget.h sets from what each frame measured: up to 20 frames a
// second at rest, 5 while recording, and while recording the scenes stand
// still and are drawn again only when a reading changes. Nothing at all
// while the window is hidden or minimised. The graphics card does nothing
// but copy each finished picture in, so the debayer (gpu/GPUDebayer.h) has
// it to itself. The text is drawn here, on the window's thread, sharp at
// full size whatever the 3D's size. A [DECK] line a minute says what it
// cost, so the claim can be checked on StarMachine during a recording.
//
// The data is the dock's (core/FocusHud.h's Panel, phase 207.0), the status
// window's (StatusWindow::Data) and, once a second, the frame's histogram,
// the sharpness, the seeing and what reached the disk. Every feed is a copy
// under a mutex, a few kilobytes; the draw thread takes a copy of all of it
// once a frame.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "WindowChrome.h"
#include "BundledFonts.h"
#include "Theme.h"
#include "StatusWindow.h"
#include "../core/Raster3D.h"
#include "../core/TelemetryScene.h"
#include "../core/DeckLayout.h"
#include "../core/DeckBudget.h"
#include "../core/FocusHud.h"
#include "../core/FrameAnalyzer.h"
#include "../core/ThreadName.h"

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dwmapi.lib")

namespace raduk::gui {

class TelemetryDeck {
    static constexpr UINT WM_DECK_FRAME = WM_APP + 212;
    static constexpr int kScenes = core::decklayout::kScenes;
public:
    ~TelemetryDeck() { Destroy(); }

    bool Create(HWND parent, int x, int y, int w, int h) {
        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_DBLCLKS;
        wc.lpfnWndProc   = WndProc;
        wc.hInstance     = GetModuleHandle(nullptr);
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(Theme::NV(Theme::Rgb::BG_VOID));
        wc.lpszClassName = L"RadukTelemetry";
        RegisterClassExW(&wc);
        m_hwnd = CreateWindowExW(0, L"RadukTelemetry", L"Telemetry",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX | WS_MAXIMIZEBOX,
                                 x, y, w, h, parent, nullptr, GetModuleHandle(nullptr), this);
        if (!m_hwnd) return false;
        BOOL dark = TRUE;
        DwmSetWindowAttribute(m_hwnd, 20, &dark, sizeof(dark));
        DwmSetWindowAttribute(m_hwnd, 19, &dark, sizeof(dark));
        if (!InitD2D()) { DestroyWindow(m_hwnd); m_hwnd = nullptr; return false; }
        {
            chrome::Flags f;
            f.minimize = true;
            m_chrome.Attach(m_hwnd, f);
        }
        RECT rc; GetClientRect(m_hwnd, &rc);
        m_cw = rc.right; m_ch = rc.bottom;
        m_night = Theme::NightVisionOn();
        m_stop = false;
        m_thread = std::thread([this]() { Loop(); });
        // Created hidden: main.cpp opens it where the saved layout had it,
        // or where the old Focus and temperature window was (212.0).
        return true;
    }

    void Destroy() {
        if (m_thread.joinable()) {
            { std::lock_guard<std::mutex> lk(m_wakeMx); m_stop = true; }
            m_wake.notify_all();
            m_thread.join();
        }
        m_chrome.Release();
        ReleaseD2D();
        if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
    }

    HWND Handle() const { return m_hwnd; }
    bool IsVisible() const { return m_hwnd && IsWindowVisible(m_hwnd); }
    void Show() {
        if (!m_hwnd) return;
        ShowWindow(m_hwnd, SW_SHOW);
        SetForegroundWindow(m_hwnd);
        m_visible = true;
        Wake();
    }
    void ShowNoActivate() { if (m_hwnd) { ShowWindow(m_hwnd, SW_SHOWNOACTIVATE); m_visible = true; Wake(); } }
    void Hide() { if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE); m_visible = false; }
    void Toggle() { if (!m_hwnd) return; IsVisible() ? Hide() : Show(); }
    // One scene filling the window (0-4), or -1 for the whole deck.
    void SetZoom(int scene) {
        m_zoom = (scene >= 0 && scene < kScenes) ? scene : -1;
        m_sizeGen++;
        Wake();
        if (m_hwnd) InvalidateRect(m_hwnd, nullptr, FALSE);
    }
    // Shift+H and the other old keys: open the deck, on the scene they named
    // when it is already open on the whole deck.
    void OpenFor(int scene) {
        if (!IsVisible()) { SetZoom(-1); Show(); return; }
        SetZoom(m_zoom == scene ? -1 : scene);
    }

    void SetDetailHandler(std::function<void()> f) { m_onDetail = std::move(f); }
    void SetLogCallback(std::function<void(const std::string&)> f) { m_log = std::move(f); }
    void SetBudget(const core::deckbudget::Settings& s) {
        std::lock_guard<std::mutex> lk(m_dataMx);
        m_budgetSettings = s;
        m_budgetChanged = true;
    }

    // ── The feeds ───────────────────────────────────────────────────
    // The dock's lanes and lines, from the readout loop (~2 Hz).
    void SetPanel(const core::focushud::Panel& p) {
        std::lock_guard<std::mutex> lk(m_dataMx);
        m_data.panel = p;
        m_ver[core::decklayout::Ribbons]++;
    }
    // The status window's figures, from the same loop.
    void SetStatus(const StatusWindow::Data& s) {
        std::lock_guard<std::mutex> lk(m_dataMx);
        auto& k = m_data.cap;
        const bool changed = k.recording != s.recording || k.frames != s.frames || std::fabs(k.bufferPct - s.bufferPct) > 0.5f
                          || k.framesLost != s.framesLost || std::fabs(k.fps - s.fps) > 0.05f;
        k.streaming = s.streaming; k.recording = s.recording; k.fps = s.fps;
        k.bufferPct = s.bufferPct; k.bufferFrames = s.bufferFrames; k.bufferTotal = s.bufferTotal;
        k.retroShow = s.retro.show; k.retroPct = s.retro.pct;
        k.retroText = Wide(s.retro.bar);
        k.writtenGB = s.diskUsedGB; k.framesLost = s.framesLost; k.frames = s.frames;
        k.elapsedSec = s.elapsedSec; k.remainingSec = s.remainingSec;
        k.roiW = s.roiWidth; k.roiH = s.roiHeight; k.bitDepth = s.bitDepth;
        if (changed) m_ver[core::decklayout::Capture]++;
        m_recording = s.recording;
        // The mount: where it points now, and a point every 5 s for the trail.
        const bool pose = s.sky.valid;
        const float alt = (float)s.sky.altitudeDeg, az = (float)s.sky.azimuthDeg;
        if (pose != m_data.poseValid || std::fabs(alt - m_data.altDeg) > 0.01f || std::fabs(az - m_data.azDeg) > 0.01f)
            m_ver[core::decklayout::Sky]++;
        m_data.poseValid = pose;
        m_data.altDeg = alt; m_data.azDeg = az; m_data.airmass = (float)s.sky.airmass;
        const int64_t now = NowMs();
        if (pose && (m_data.trail.empty() || now - m_data.trail.back().ms >= 5000)) {
            m_data.trail.push_back({ now, alt, az });
            while (!m_data.trail.empty() && now - m_data.trail.front().ms > 30 * 60000) m_data.trail.erase(m_data.trail.begin());
        }
        m_data.seeingNow = s.seeing.show ? Wide(s.seeing.value) : std::wstring();
    }
    // 2026-12-23: the drive the recordings go to (from the status window's
    // drive scan, every few seconds): the CAPTURE scene's disk tank.
    void SetCaptureDrive(char letter, unsigned long long totalBytes, unsigned long long freeBytes) {
        std::lock_guard<std::mutex> lk(m_dataMx);
        auto& k = m_data.cap;
        const double total = totalBytes / 1e9, freeGB = freeBytes / 1e9;
        if (k.diskLetter == letter && std::fabs(k.diskTotalGB - total) < 0.05 && std::fabs(k.diskFreeGB - freeGB) < 0.05) return;
        k.diskLetter = totalBytes ? letter : 0;
        k.diskTotalGB = total;
        k.diskFreeGB = freeGB;
        m_ver[core::decklayout::Capture]++;
    }
    // 2026-12-24: every fixed drive the status window's scan saw, set back
    // behind the CAPTURE tanks; the capture drive stays in front.
    void SetDrives(const std::vector<core::deckscene::Capture::Drive>& drives) {
        std::lock_guard<std::mutex> lk(m_dataMx);
        auto& k = m_data.cap;
        bool same = k.drives.size() == drives.size();
        for (size_t i = 0; same && i < drives.size(); ++i)
            same = k.drives[i].letter == drives[i].letter && std::fabs(k.drives[i].totalGB - drives[i].totalGB) < 0.05
                && std::fabs(k.drives[i].freeGB - drives[i].freeGB) < 0.05;
        if (same) return;
        k.drives = drives;
        m_ver[core::decklayout::Capture]++;
    }
    // Once a second, from the readout loop's one-second block: the newest
    // frame's analysis (null: none), the seeing in arcseconds (NaN: none) and
    // what reached the disk in that second in MB (NaN: not recording).
    void PushSecond(const core::AnalysisResult* a, double seeingArcsec, double writeMBs) {
        std::lock_guard<std::mutex> lk(m_dataMx);
        if (a && a->valid) {
            // 2026-12-23: red, green and blue (the owner asked for the three channels).
            m_data.hist.push_back(core::deckscene::RowFromChannels(a->histogram.data(), a->histR.data(), a->histG.data(),
                                                                   a->histB.data(), a->clipPct, a->clipR, a->clipG, a->clipB));
            core::deckscene::KeepNewest(m_data.hist, 60);
            m_ver[core::decklayout::Waterfall]++;
        }
        m_data.sharp.push_back(a && a->valid ? a->sharpnessPct : NAN);
        m_data.seeing.push_back(std::isfinite(seeingArcsec) ? (float)seeingArcsec : NAN);
        core::deckscene::KeepNewest(m_data.sharp, 600);
        core::deckscene::KeepNewest(m_data.seeing, 600);
        m_data.cap.writeMBs = std::isfinite(writeMBs) ? writeMBs : -1.0;
        m_data.cap.writeHist.push_back(std::isfinite(writeMBs) ? (float)writeMBs : NAN);
        core::deckscene::KeepNewest(m_data.cap.writeHist, 60);
        m_data.seriesEndMs = NowMs();
        m_ver[core::decklayout::Sharpness]++;
        m_ver[core::decklayout::Capture]++;
    }

    bool IsFullscreen() const { return m_fullscreen; }
    RECT WindowedRect() const { return m_fullscreen ? m_windowedRect : CurrentRect(); }
    RECT CurrentRect() const { RECT r = {}; if (m_hwnd) GetWindowRect(m_hwnd, &r); return r; }
    void ToggleFullscreen() {
        if (!m_hwnd) return;
        if (!m_fullscreen) {
            m_savedPlacement.length = sizeof(WINDOWPLACEMENT);
            GetWindowPlacement(m_hwnd, &m_savedPlacement);
            GetWindowRect(m_hwnd, &m_windowedRect);
            MONITORINFO mi = { sizeof(mi) };
            if (!GetMonitorInfo(MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST), &mi)) return;
            SetWindowLongW(m_hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
            SetWindowPos(m_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            m_fullscreen = true;
        } else {
            SetWindowLongW(m_hwnd, GWL_STYLE, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_SIZEBOX | WS_MAXIMIZEBOX | WS_VISIBLE);
            SetWindowPlacement(m_hwnd, &m_savedPlacement);
            SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            m_fullscreen = false;
        }
        SetFocus(m_hwnd);
        InvalidateRect(m_hwnd, nullptr, FALSE);
    }

private:
    // ── One scene's finished picture, handed from the draw thread ─────
    struct Frame {
        std::vector<uint32_t> px;
        int w = 0, h = 0;
        core::decklayout::Box view;            // where it goes, window DIPs
        std::vector<core::deckscene::Label> labels;
        float bigPx = 28.0f;
        uint64_t gen = 0;                      // bumped on each new picture
    };

    static int64_t NowMs() {
        return (int64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::system_clock::now().time_since_epoch()).count();
    }
    static std::wstring Wide(const char* s) {
        std::wstring w;
        for (const char* p = s; p && *p; ++p) w += (wchar_t)(unsigned char)*p;
        return w;
    }
    void Wake() { m_wake.notify_all(); }

    // ── The draw thread ─────────────────────────────────────────────
    void Loop() {
        core::NameThisThread(L"telemetry deck");
        // Background mode: the lowest CPU priority, and disk and memory
        // priority under the SER writer's, so a deck frame never queues
        // ahead of a frame going to disk.
        SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
        core::deckbudget::Budget budget;
        core::r3d::Canvas canvas[kScenes];
        uint64_t drawnVer[kScenes] = {};
        int64_t drawnAt[kScenes] = {};
        uint64_t drawnSizeGen = ~0ull;
        float drawnScale = 0.0f;
        core::deckscene::View drawnView[kScenes];
        const auto t0 = std::chrono::steady_clock::now();
        int64_t lastLog = 0;
        int framesThisMin = 0;
        double msThisMin = 0.0;
        for (;;) {
            core::deckbudget::Plan plan;
            {
                std::lock_guard<std::mutex> lk(m_dataMx);
                if (m_budgetChanged) { budget.SetSettings(m_budgetSettings); m_budgetChanged = false; }
            }
            // Asked of the window itself (both calls are safe from any thread):
            // hidden, minimised or never shown, it draws nothing.
            const bool shown = m_hwnd && IsWindowVisible(m_hwnd) && !IsIconic(m_hwnd);
            plan = budget.Now(shown, m_recording.load());
            {
                std::unique_lock<std::mutex> lk(m_wakeMx);
                m_wake.wait_for(lk, std::chrono::milliseconds(plan.draw ? plan.IntervalMs() : 500),
                                [this]() { return m_stop.load(); });
                if (m_stop) break;
            }
            if (!plan.draw) continue;
            const int W = m_cw.load(), H = m_ch.load() - m_captionH.load();
            if (W < 200 || H < 150) continue;
            const auto L = core::decklayout::Decide((float)W, (float)H, m_zoom.load());
            core::deckscene::Data d;
            uint64_t ver[kScenes];
            {
                std::lock_guard<std::mutex> lk(m_dataMx);
                d = m_data;
                for (int s = 0; s < kScenes; ++s) ver[s] = m_ver[s];
            }
            const int64_t now = NowMs();
            d.nowMs = now;
            d.offsetMin = LocalOffsetMin(now);
            const bool hold = m_hold.load();
            const double tSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            const uint64_t sizeGen = m_sizeGen.load();
            const bool sizeChanged = sizeGen != drawnSizeGen || plan.scale != drawnScale;
            const bool night = m_night.load();   // the window's thread reads the theme
            for (int s = 0; s < kScenes; ++s) {
                if (L.scene[s].Empty()) continue;
                core::deckscene::View view;
                {
                    std::lock_guard<std::mutex> lk(m_viewMx);
                    view = m_view[s];
                }
                view.sway = plan.sway && !hold;
                const bool viewChanged = view.yaw != drawnView[s].yaw || view.pitch != drawnView[s].pitch;
                const bool dataChanged = ver[s] != drawnVer[s];
                const bool due = view.sway || sizeChanged || viewChanged || night != m_drawnNight ||
                                 (dataChanged && now - drawnAt[s] >= plan.sceneMinMs) || now - drawnAt[s] > 10000;
                if (!due) continue;
                const auto v = core::decklayout::ViewOf(L, L.scene[s]);
                const int cw = (std::max)(16, (int)(v.w * plan.scale)), chh = (std::max)(16, (int)(v.h * plan.scale));
                canvas[s].Resize(cw, chh);
                core::deckscene::Style st;
                st.px = (float)cw / v.w;
                st.textH = L.textPx * st.px;
                st.smallH = L.titlePx * st.px;
                st.bigH = core::decklayout::BigPxFor(L, v.w) * st.px;
                const auto f0 = std::chrono::steady_clock::now();
                core::deckscene::Out o = core::deckscene::Draw(s, canvas[s], d, tSec, view, st);
                if (night) canvas[s].NightVision(Theme::kNightGreenFraction);
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - f0).count();
                budget.Frame(ms, now);
                ++framesThisMin; msThisMin += ms;
                {
                    std::lock_guard<std::mutex> lk(m_frameMx);
                    Frame& fr = m_frames[s];
                    fr.px = canvas[s].Pixels();
                    fr.w = cw; fr.h = chh;
                    fr.view = { v.x, v.y + (float)m_captionH.load(), v.w, v.h };
                    fr.labels = std::move(o.labels);
                    fr.bigPx = core::decklayout::BigPxFor(L, v.w);
                    fr.gen++;
                }
                drawnVer[s] = ver[s];
                drawnAt[s] = now;
                drawnView[s] = view;
            }
            {
                // The header and the ribbons' title row: drawn by the window.
                std::lock_guard<std::mutex> lk(m_frameMx);
                m_header = core::deckscene::Header(d, ClockText(now));
                m_lines = d.panel.lines;
                m_layout = L;
                m_layoutValid = true;
            }
            m_drawnNight = night;
            drawnSizeGen = sizeGen;
            drawnScale = plan.scale;
            if (m_hwnd) PostMessageW(m_hwnd, WM_DECK_FRAME, 0, 0);
            if (now - lastLog >= 60000) {
                if (lastLog > 0) {
                    char b[200];
                    std::snprintf(b, sizeof(b), "[DECK] %dx%d scale %.2f, %d fps cap%s, %d scene frames, %.1f ms each, "
                                  "%.1f%% of a core%s",
                                  W, H, plan.scale, plan.fps, plan.sway ? "" : " (still: redraw on change)", framesThisMin,
                                  framesThisMin ? msThisMin / framesThisMin : 0.0, msThisMin / 600.0,
                                  m_recording.load() ? ", recording" : "");
                    // Logged by the window's thread (the log is not the draw thread's to write).
                    std::lock_guard<std::mutex> lk(m_frameMx);
                    m_pendingLog = b;
                }
                lastLog = now;
                framesThisMin = 0;
                msThisMin = 0.0;
            }
        }
    }

    static int LocalOffsetMin(int64_t nowMs) {
        const std::time_t tt = (std::time_t)(nowMs / 1000);
        std::tm lt{};
        localtime_s(&lt, &tt);
        return (int)((_mkgmtime(&lt) - tt) / 60);
    }
    static std::wstring ClockText(int64_t nowMs) {
        const std::time_t tt = (std::time_t)(nowMs / 1000);
        std::tm lt{};
        localtime_s(&lt, &tt);
        wchar_t b[16];
        std::swprintf(b, 16, L"%02d:%02d", lt.tm_hour, lt.tm_min);
        return b;
    }

    // ── Direct2D, on the window's thread ─────────────────────────────
    bool InitD2D() {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &m_factory))) return false;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(&m_dwrite)))) return false;
        return CreateTarget();
    }
    bool CreateTarget() {
        RECT rc; GetClientRect(m_hwnd, &rc);
        const UINT w = (UINT)(std::max)(1L, rc.right), h = (UINT)(std::max)(1L, rc.bottom);
        if (FAILED(m_factory->CreateHwndRenderTarget(D2D1::RenderTargetProperties(),
                                                     D2D1::HwndRenderTargetProperties(m_hwnd, D2D1::SizeU(w, h)), &m_rt)))
            return false;
        m_rt->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &m_brush);
        return true;
    }
    void ReleaseTarget() {
        for (auto& b : m_bitmaps) if (b) { b->Release(); b = nullptr; }
        for (auto& g : m_bitmapGen) g = 0;
        if (m_brush) { m_brush->Release(); m_brush = nullptr; }
        if (m_rt) { m_rt->Release(); m_rt = nullptr; }
    }
    void ReleaseFonts() {
        for (auto& kv : m_fonts) if (kv.second) kv.second->Release();
        m_fonts.clear();
    }
    void ReleaseD2D() {
        ReleaseTarget();
        ReleaseFonts();
        if (m_dwrite) { m_dwrite->Release(); m_dwrite = nullptr; }
        if (m_factory) { m_factory->Release(); m_factory = nullptr; }
    }
    // A text format by face, weight and size, made once.
    IDWriteTextFormat* Font(const wchar_t* face, bool bold, float px) {
        const int key = (int)std::lround(px * 4.0f) * 4 + (bold ? 1 : 0) + (wcscmp(face, L"Space Mono") == 0 ? 2 : 0);
        auto it = m_fonts.find(key);
        if (it != m_fonts.end()) return it->second;
        IDWriteTextFormat* f = nullptr;
        if (m_dwrite)
            m_dwrite->CreateTextFormat(Fonts::FamilyFor(face), Fonts::CollectionFor(face),
                                       bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                       DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px, L"en-us", &f);
        if (f) f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (m_fonts.size() > 64) ReleaseFonts();
        m_fonts[key] = f;
        return f;
    }
    void Colour(uint32_t rgb, float a = 1.0f) {
        if (m_brush) m_brush->SetColor(Theme::NVf(D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f,
                                                               (rgb & 0xFF) / 255.0f, a)));
    }
    float TextWidth(IDWriteTextFormat* f, const std::wstring& t) {
        if (!f || !m_dwrite || t.empty()) return 0.0f;
        IDWriteTextLayout* lay = nullptr;
        float w = 0.0f;
        if (SUCCEEDED(m_dwrite->CreateTextLayout(t.c_str(), (UINT32)t.size(), f, 8000.0f, 200.0f, &lay)) && lay) {
            DWRITE_TEXT_METRICS tm{};
            lay->GetMetrics(&tm);
            w = tm.widthIncludingTrailingWhitespace;
            lay->Release();
        }
        return w;
    }
    // Text with a dark edge under it, so it reads over the 3D.
    void Text(IDWriteTextFormat* f, const std::wstring& t, float x, float y, uint32_t rgb, float a,
              DWRITE_TEXT_ALIGNMENT al = DWRITE_TEXT_ALIGNMENT_LEADING) {
        if (!f || t.empty() || !m_brush) return;
        f->SetTextAlignment(al);
        const float span = 4000.0f;
        const float l = al == DWRITE_TEXT_ALIGNMENT_LEADING ? x : al == DWRITE_TEXT_ALIGNMENT_CENTER ? x - span : x - span * 2;
        const float r = al == DWRITE_TEXT_ALIGNMENT_LEADING ? x + span * 2 : al == DWRITE_TEXT_ALIGNMENT_CENTER ? x + span : x;
        const float h = f->GetFontSize() * 1.6f;
        m_brush->SetColor(D2D1::ColorF(0.03f, 0.035f, 0.045f, 0.80f * a));
        m_rt->DrawText(t.c_str(), (UINT32)t.size(), f, D2D1::RectF(l + 1.2f, y + 1.2f, r + 1.2f, y + h + 1.2f), m_brush);
        Colour(rgb, a);
        m_rt->DrawText(t.c_str(), (UINT32)t.size(), f, D2D1::RectF(l, y, r, y + h), m_brush);
    }

    void Paint() {
        if (!m_rt) return;
        if (m_night.load() != Theme::NightVisionOn()) { m_night = Theme::NightVisionOn(); Wake(); }
        m_captionH = m_chrome.CaptionHeight();
        m_rt->BeginDraw();
        m_rt->Clear(Theme::Color(Theme::BG_VOID));
        std::lock_guard<std::mutex> lk(m_frameMx);
        const float cap = (float)m_captionH.load();
        if (m_layoutValid) {
            namespace dl = core::decklayout;
            const dl::Layout& L = m_layout;
            IDWriteTextFormat* title = Font(L"Barlow Condensed", true, L.titlePx * 1.25f);
            IDWriteTextFormat* hint = Font(L"Barlow Condensed", false, L.titlePx * 1.15f);
            IDWriteTextFormat* body = Font(L"Space Mono", false, L.textPx);
            IDWriteTextFormat* smallF = Font(L"Space Mono", false, L.titlePx);
            IDWriteTextFormat* bigHead = Font(L"Space Mono", true, L.bigPx);
            // The header.
            const dl::Box hb{ L.header.x, L.header.y + cap, L.header.w, L.header.h };
            Panel(hb);
            float x = hb.x + L.pad * 1.6f;
            for (const auto& it : m_header) {
                IDWriteTextFormat* f = it.big ? bigHead : title;
                if (!f) continue;
                const float th = f->GetFontSize() * 1.25f;
                const float ty = hb.y + (hb.h - th) * 0.5f;
                if (it.dot) {
                    const float rr = L.bigPx * 0.22f;
                    Colour(it.rgb);
                    m_rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + rr, hb.y + hb.h * 0.5f), rr, rr), m_brush);
                    x += 2.0f * rr + L.pad;
                }
                Text(f, it.text, x, ty, it.rgb, 1.0f);
                x += TextWidth(f, it.text) + L.pad * 3.0f;
            }
            if (hint) {
                const std::wstring h = core::deckscene::HeaderHint();
                if (x + TextWidth(hint, h) < hb.R() - L.pad)
                    Text(hint, h, hb.R() - L.pad * 1.6f, hb.y + (hb.h - hint->GetFontSize() * 1.25f) * 0.5f,
                         core::deckscene::look::Dim, 1.0f, DWRITE_TEXT_ALIGNMENT_TRAILING);
            }
            // The scenes.
            for (int s = 0; s < kScenes; ++s) {
                if (L.scene[s].Empty()) continue;
                const dl::Box sb{ L.scene[s].x, L.scene[s].y + cap, L.scene[s].w, L.scene[s].h };
                Panel(sb);
                Frame& fr = m_frames[s];
                if (fr.w > 0 && fr.h > 0 && !fr.px.empty()) {
                    if (!m_bitmaps[s] || m_bitmapW[s] != fr.w || m_bitmapH[s] != fr.h) {
                        if (m_bitmaps[s]) { m_bitmaps[s]->Release(); m_bitmaps[s] = nullptr; }
                        D2D1_BITMAP_PROPERTIES bp = D2D1::BitmapProperties(
                            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
                        m_rt->CreateBitmap(D2D1::SizeU((UINT32)fr.w, (UINT32)fr.h), bp, &m_bitmaps[s]);
                        m_bitmapW[s] = fr.w; m_bitmapH[s] = fr.h; m_bitmapGen[s] = 0;
                    }
                    if (m_bitmaps[s] && m_bitmapGen[s] != fr.gen) {
                        m_bitmaps[s]->CopyFromMemory(nullptr, fr.px.data(), (UINT32)fr.w * 4);
                        m_bitmapGen[s] = fr.gen;
                    }
                    if (m_bitmaps[s])
                        m_rt->DrawBitmap(m_bitmaps[s], D2D1::RectF(fr.view.x + 1, fr.view.y, fr.view.R() - 1, fr.view.B() - 1),
                                         1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                    // Its text, sharp, at the window's size.
                    const float kx = fr.view.w / (float)fr.w, ky = fr.view.h / (float)fr.h;
                    IDWriteTextFormat* big = Font(L"Space Mono", true, fr.bigPx);
                    for (const auto& lb : fr.labels) {
                        IDWriteTextFormat* f = lb.size == core::deckscene::Size::Small ? smallF
                                             : lb.size == core::deckscene::Size::Big ? big : body;
                        const DWRITE_TEXT_ALIGNMENT al = lb.align == core::deckscene::Align::Center ? DWRITE_TEXT_ALIGNMENT_CENTER
                                                       : lb.align == core::deckscene::Align::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                                                                  : DWRITE_TEXT_ALIGNMENT_LEADING;
                        Text(f, lb.text, fr.view.x + lb.x * kx, fr.view.y + lb.y * ky, lb.rgb, lb.alpha, al);
                    }
                }
                // The title row: its number (the key that shows it alone), its
                // name, and for the ribbons the dock's lines along the row.
                wchar_t num[8];
                std::swprintf(num, 8, L"%d  ", s + 1);
                const std::wstring t = std::wstring(num) + dl::SceneTitle(s);
                Text(title, t, sb.x + L.pad * 1.4f, sb.y + L.pad * 0.7f, core::deckscene::look::Dim, 1.0f);
                if (s == dl::Ribbons && smallF) {
                    float lx = sb.x + L.pad * 1.4f + TextWidth(title, t) + L.pad * 3.0f;
                    for (const auto& ln : m_lines) {
                        const float w = TextWidth(smallF, ln.text);
                        const std::wstring& txt = lx + w <= sb.R() - L.pad ? ln.text : ln.shortText;
                        const float w2 = TextWidth(smallF, txt);
                        if (lx + w2 > sb.R() - L.pad) break;
                        Text(smallF, txt, lx, sb.y + L.pad * 0.7f + L.titlePx * 0.18f, core::deckscene::ToneRgb(ln.tone), 1.0f);
                        lx += w2 + L.pad * 3.0f;
                    }
                }
            }
        } else if (IDWriteTextFormat* f = Font(L"Space Mono", false, 16.0f)) {
            Text(f, L"Telemetry: starting...", 24.0f, cap + 24.0f, core::deckscene::look::Dim, 1.0f);
        }
        m_chrome.Draw(m_rt, m_dwrite, m_cw.load());
        if (m_rt->EndDraw() == (HRESULT)D2DERR_RECREATE_TARGET) {
            ReleaseTarget();
            CreateTarget();
        }
    }

    // A scene's panel: the deck's raised surface with a hairline.
    void Panel(const core::decklayout::Box& b) {
        const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(b.x, b.y, b.R(), b.B()), 8.0f, 8.0f);
        m_brush->SetColor(Theme::Color(Theme::DEEP));
        m_rt->FillRoundedRectangle(rr, m_brush);
        m_brush->SetColor(Theme::Color(Theme::BORDER));
        m_rt->DrawRoundedRectangle(rr, m_brush, 1.0f);
    }

    int SceneAt(int x, int y) {
        std::lock_guard<std::mutex> lk(m_frameMx);
        if (!m_layoutValid) return -1;
        const float cap = (float)m_captionH.load();
        for (int s = 0; s < kScenes; ++s) {
            const auto& b = m_layout.scene[s];
            if (!b.Empty() && x >= b.x && x < b.R() && y >= b.y + cap && y < b.B() + cap) return s;
        }
        return -1;
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        TelemetryDeck* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            self = static_cast<TelemetryDeck*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->m_hwnd = hwnd;
        } else {
            self = reinterpret_cast<TelemetryDeck*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
        LRESULT chromeResult = 0;
        if (self->m_chrome.Filter(hwnd, msg, wp, lp, chromeResult)) return chromeResult;

        switch (msg) {
            case WM_PAINT: {
                PAINTSTRUCT ps;
                BeginPaint(hwnd, &ps);
                self->Paint();
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_DECK_FRAME: {
                std::string line;
                {
                    std::lock_guard<std::mutex> lk(self->m_frameMx);
                    line.swap(self->m_pendingLog);
                }
                if (!line.empty() && self->m_log) self->m_log(line);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_SIZE: {
                self->m_minimized = wp == SIZE_MINIMIZED;
                const int w = LOWORD(lp), h = HIWORD(lp);
                if (w > 0 && h > 0) {
                    self->m_cw = w; self->m_ch = h;
                    self->m_sizeGen++;
                    if (self->m_rt) self->m_rt->Resize(D2D1::SizeU((UINT32)w, (UINT32)h));
                }
                self->Wake();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_SHOWWINDOW:
                self->m_visible = wp != FALSE;
                self->Wake();
                break;
            case WM_KEYDOWN:
                if (wp == VK_F11) { self->ToggleFullscreen(); return 0; }
                if (wp >= '1' && wp <= '5') { self->SetZoom(self->m_zoom == (int)(wp - '1') ? -1 : (int)(wp - '1')); return 0; }
                if (wp == '0') { self->SetZoom(-1); return 0; }
                if (wp == VK_SPACE) { self->m_hold = !self->m_hold.load(); self->Wake(); return 0; }
                if (wp == 'A') { if (self->m_onDetail) self->m_onDetail(); return 0; }
                if (wp == VK_ESCAPE) {
                    if (self->m_zoom >= 0) self->SetZoom(-1);
                    else if (self->m_fullscreen) self->ToggleFullscreen();
                    else self->Hide();
                    return 0;
                }
                break;
            case WM_LBUTTONDOWN: {
                const int s = self->SceneAt(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (s >= 0) {
                    self->m_dragScene = s;
                    self->m_dragX = GET_X_LPARAM(lp); self->m_dragY = GET_Y_LPARAM(lp);
                    SetCapture(hwnd);
                }
                return 0;
            }
            case WM_MOUSEMOVE:
                if (self->m_dragScene >= 0 && (wp & MK_LBUTTON)) {
                    const int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
                    {
                        std::lock_guard<std::mutex> lk(self->m_viewMx);
                        auto& v = self->m_view[self->m_dragScene];
                        v.yaw -= (float)(x - self->m_dragX) * 0.35f;
                        v.pitch = (std::max)(-40.0f, (std::min)(50.0f, v.pitch + (float)(y - self->m_dragY) * 0.25f));
                    }
                    self->m_dragX = x; self->m_dragY = y;
                    self->Wake();
                }
                return 0;
            case WM_LBUTTONUP:
                if (self->m_dragScene >= 0) { self->m_dragScene = -1; ReleaseCapture(); }
                return 0;
            case WM_LBUTTONDBLCLK: {
                // Back to how the scene stood.
                const int s = self->SceneAt(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
                if (s >= 0) {
                    std::lock_guard<std::mutex> lk(self->m_viewMx);
                    self->m_view[s] = core::deckscene::View{};
                }
                self->Wake();
                return 0;
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_CLOSE:
                self->Hide();   // hide, never destroy
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    HWND                   m_hwnd = nullptr;
    WindowChrome           m_chrome;
    ID2D1Factory*          m_factory = nullptr;
    IDWriteFactory*        m_dwrite = nullptr;
    ID2D1HwndRenderTarget* m_rt = nullptr;
    ID2D1SolidColorBrush*  m_brush = nullptr;
    std::map<int, IDWriteTextFormat*> m_fonts;
    ID2D1Bitmap*           m_bitmaps[kScenes] = {};
    int                    m_bitmapW[kScenes] = {}, m_bitmapH[kScenes] = {};
    uint64_t               m_bitmapGen[kScenes] = {};

    bool            m_fullscreen = false;
    WINDOWPLACEMENT m_savedPlacement = {};
    RECT            m_windowedRect = {};

    // The window's state, read by the draw thread.
    std::atomic<int>      m_cw{ 1280 }, m_ch{ 720 }, m_captionH{ 32 };
    std::atomic<uint64_t> m_sizeGen{ 1 };
    std::atomic<bool>     m_visible{ false }, m_minimized{ false }, m_recording{ false }, m_hold{ false }, m_night{ false };
    std::atomic<int>      m_zoom{ -1 };
    bool                  m_drawnNight = false;   // the draw thread's own

    // What it is fed.
    std::mutex                     m_dataMx;
    core::deckscene::Data          m_data;
    uint64_t                       m_ver[kScenes] = {};
    core::deckbudget::Settings     m_budgetSettings;
    bool                           m_budgetChanged = false;

    // How each scene was turned by hand.
    std::mutex              m_viewMx;
    core::deckscene::View   m_view[kScenes];
    int m_dragScene = -1, m_dragX = 0, m_dragY = 0;

    // What the draw thread hands the window.
    std::mutex                                 m_frameMx;
    Frame                                      m_frames[kScenes];
    std::vector<core::deckscene::HeaderItem>   m_header;
    std::vector<core::focushud::Line>          m_lines;
    core::decklayout::Layout                   m_layout;
    bool                                       m_layoutValid = false;
    std::string                                m_pendingLog;

    std::thread             m_thread;
    std::mutex              m_wakeMx;
    std::condition_variable m_wake;
    std::atomic<bool>       m_stop{ false };

    std::function<void()>                   m_onDetail;
    std::function<void(const std::string&)> m_log;
};

}  // namespace raduk::gui
