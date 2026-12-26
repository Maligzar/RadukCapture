// ============================================================
// PreviewRenderer.cpp
// M10: GPU debayer + frame control bar overlay.
// ROI rubber-band: drag on preview image → select new ROI.
//   HandleMouseDown/Move/Up forwarded from Window WM_ messages.
//   Auto-applies after 2s confirmation delay.
// ============================================================
#include "PreviewRenderer.h"
#include "../core/DisplayStretch.h"   // BuildStretchLut12, 2026-12-12
#include "BundledFonts.h"
#include "Theme.h"
#include "HistogramDraw.h"
#include "SharpnessDraw.h"
#include "Version.h"
#include "core/ADCAssistant.h"
#include "core/RigConfig.h"
#include "core/RgbAlign.h"      // phase 168
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <ctime>     // 207.0: the clock under the lanes
#include <vector>
#include <wincodec.h>   // WIC — PNG encoder
#pragma comment(lib, "windowscodecs.lib")

namespace raduk::gui {

PreviewRenderer::~PreviewRenderer() { Release(); }

// Phase 26 / follow-up: brush creation split out of Init so the
// palette can be changed without tearing down the fonts and the
// frame buffers, which Release() also frees. The colours come from
// Theme, which tints them, so recreating is all that is needed.
bool PreviewRenderer::CreateBrushes() {
    HRESULT hr;
    hr = m_renderTarget->CreateSolidColorBrush(Theme::Color(Theme::TEXT),     &m_textBrush);
    if (FAILED(hr)) return false;
    hr = m_renderTarget->CreateSolidColorBrush(Theme::Color(Theme::ACCENT),   &m_accentBrush);
    if (FAILED(hr)) return false;
    hr = m_renderTarget->CreateSolidColorBrush(Theme::Color(Theme::TEXT_DIM), &m_dimBrush);
    if (FAILED(hr)) return false;
    // Phase 132.1: the reticle keeps its full-strength red at night --
    // it is what the eye lines the planet up against, so it is not
    // put through NVf, which would dim it to a third -- but loses the
    // tenth of green and blue it carried in both modes. Day is unchanged.
    hr = m_renderTarget->CreateSolidColorBrush(
        Theme::NightVisionOn() ? D2D1::ColorF(1.0f, 0.0f, 0.0f, 1.0f)
                               : D2D1::ColorF(1.0f, 0.1f, 0.1f, 1.0f),
        &m_reticleBrush);
    if (FAILED(hr)) return false;
    // These three go through NVf as of the side panels. They were raw
    // literals, so night vision left them green/amber at full strength.
    // That was survivable while they only tinted the quality graph, and
    // not once the temperature chart moved onto the preview: CAM and
    // SEEING then sat on an otherwise all-red screen at the eyepiece,
    // which is the one thing night vision exists to prevent.
    hr = m_renderTarget->CreateSolidColorBrush(
        Theme::NVf(D2D1::ColorF(0.30f, 1.0f, 0.43f, 0.85f)), &m_greenBrush);
    if (FAILED(hr)) return false;
    hr = m_renderTarget->CreateSolidColorBrush(
        Theme::NVf(D2D1::ColorF(1.0f, 0.67f, 0.0f, 0.85f)), &m_amberBrush);
    if (FAILED(hr)) return false;
    hr = m_renderTarget->CreateSolidColorBrush(
        Theme::Color(Theme::RED, 0.85f), &m_redBrush);
    if (FAILED(hr)) return false;
    // Frame bar brushes
    hr = m_renderTarget->CreateSolidColorBrush(
        D2D1::ColorF(0.04f, 0.09f, 0.14f, 0.88f), &m_barBgBrush);  // dark translucent
    if (FAILED(hr)) return false;
    hr = m_renderTarget->CreateSolidColorBrush(
        Theme::Color(Theme::ACCENT, 0.15f), &m_barHiBrush);   // signal highlight; 132.3: now tinted at night
    if (FAILED(hr)) return false;
    // Side panels. Through Theme::NVf so night vision reaches them --
    // the raw ColorF brushes above predate that and stay as they were.
    hr = m_renderTarget->CreateSolidColorBrush(
        Theme::NVf(D2D1::ColorF(1.0f, 0.31f, 0.31f, 0.90f)), &m_histRBrush);
    if (FAILED(hr)) return false;
    hr = m_renderTarget->CreateSolidColorBrush(
        Theme::NVf(D2D1::ColorF(0.31f, 0.86f, 0.31f, 0.90f)), &m_histGBrush);
    if (FAILED(hr)) return false;
    hr = m_renderTarget->CreateSolidColorBrush(
        Theme::NVf(D2D1::ColorF(0.31f, 0.55f, 1.0f, 0.90f)), &m_histBBrush);
    if (FAILED(hr)) return false;
    hr = m_renderTarget->CreateSolidColorBrush(
        D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.55f), &m_panelBgBrush);
    if (FAILED(hr)) return false;
    // 174.10: one brush recoloured for each line of the lower-right panel.
    hr = m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &m_seriesBrush);
    if (FAILED(hr)) return false;
    m_brushPaletteGen = Theme::PaletteGeneration();
    return true;
}

void PreviewRenderer::ReleaseBrushes() {
    if (m_textBrush) { m_textBrush->Release(); m_textBrush = nullptr; }
    if (m_accentBrush) { m_accentBrush->Release(); m_accentBrush = nullptr; }
    if (m_dimBrush) { m_dimBrush->Release(); m_dimBrush = nullptr; }
    if (m_reticleBrush) { m_reticleBrush->Release(); m_reticleBrush = nullptr; }
    if (m_greenBrush) { m_greenBrush->Release(); m_greenBrush = nullptr; }
    if (m_amberBrush) { m_amberBrush->Release(); m_amberBrush = nullptr; }
    if (m_redBrush) { m_redBrush->Release(); m_redBrush = nullptr; }
    if (m_barBgBrush) { m_barBgBrush->Release(); m_barBgBrush = nullptr; }
    if (m_barHiBrush) { m_barHiBrush->Release(); m_barHiBrush = nullptr; }
    if (m_histRBrush) { m_histRBrush->Release(); m_histRBrush = nullptr; }
    if (m_histGBrush) { m_histGBrush->Release(); m_histGBrush = nullptr; }
    if (m_histBBrush) { m_histBBrush->Release(); m_histBBrush = nullptr; }
    if (m_panelBgBrush) { m_panelBgBrush->Release(); m_panelBgBrush = nullptr; }
    if (m_seriesBrush) { m_seriesBrush->Release(); m_seriesBrush = nullptr; }
    if (m_glowBrush) { m_glowBrush->Release(); m_glowBrush = nullptr; }
}

bool PreviewRenderer::Init(ID2D1HwndRenderTarget* renderTarget,
                            IDWriteFactory* dwriteFactory) {
    m_renderTarget  = renderTarget;
    m_dwriteFactory = dwriteFactory;
    if (!m_renderTarget || !m_dwriteFactory) return false;

    if (!CreateBrushes()) return false;

    HRESULT hr;

    hr = m_dwriteFactory->CreateTextFormat(
        raduk::gui::Fonts::FamilyFor(Theme::FONT_DATA), raduk::gui::Fonts::CollectionFor(Theme::FONT_DATA),
        DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 15.0f, L"en-us", &m_hudFont);
    if (FAILED(hr)) return false;
    hr = m_dwriteFactory->CreateTextFormat(
        raduk::gui::Fonts::FamilyFor(Theme::FONT_BANNER), raduk::gui::Fonts::CollectionFor(Theme::FONT_BANNER),
        DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 15.0f, L"en-us", &m_titleFont);
    if (FAILED(hr)) return false;
    // Smaller font for frame bar buttons
    hr = m_dwriteFactory->CreateTextFormat(
        raduk::gui::Fonts::FamilyFor(Theme::FONT_DATA), raduk::gui::Fonts::CollectionFor(Theme::FONT_DATA),
        DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"en-us", &m_barFont);
    if (FAILED(hr)) return false;

    printf("[PreviewRenderer] Initialized\n");

    // Color debayer (CPU RGGB) is the only debayer mode.
    // GPU path removed — caused NO SIGNAL on some driver/ROI configurations.
    m_debayerMode = DebayerMode::Color;
    printf("[PreviewRenderer] Color debayer (CPU RGGB) active\n");

    return true;
}

bool PreviewRenderer::SetFrameSize(int width, int height) {
    // Phase 29: If frame dimensions change, the ghost is stale — clear it
    if (width != m_frameWidth || height != m_frameHeight)
        m_ghostEnabled = false;

    m_frameWidth = width; m_frameHeight = height;

    // CPU-path RGB buffer (always maintained as fallback)
    size_t newSize = static_cast<size_t>(width) * height * 3;
    if (newSize != m_rgbBufferSize) {
        delete[] m_rgbBuffer;
        m_rgbBuffer = new (std::nothrow) uint8_t[newSize];
        if (!m_rgbBuffer) { m_rgbBufferSize = 0; return false; }
        m_rgbBufferSize = newSize;
        memset(m_rgbBuffer, 0, newSize);
    }

    // CPU-path D2D bitmap — only needed when debayer mode is CPU or Off
    //
    // Phase 93: a new bitmap holds nothing, so the upload cache has to
    // forget what it thought was in the old one. Without this a format
    // change would draw an empty bitmap until the frame number happened
    // to differ.
    m_haveUpload      = false;
    m_lastFrameNumber = UINT64_MAX;
    if (m_bitmap) { m_bitmap->Release(); m_bitmap = nullptr; }
    {
        D2D1_SIZE_U bmpSize = D2D1::SizeU(width, height);
        D2D1_BITMAP_PROPERTIES bmpProps = D2D1::BitmapProperties(
            D2D1::PixelFormat(DXGI_FORMAT_R8G8B8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
        HRESULT hr = m_renderTarget->CreateBitmap(bmpSize, bmpProps, &m_bitmap);
        if (FAILED(hr)) {
            printf("[PreviewRenderer] CreateBitmap (CPU) failed: 0x%lx\n", hr);
            return false;
        }
    }

    printf("[PreviewRenderer] Frame %dx%d  debayer: %s\n",
        width, height,
        m_debayerMode == DebayerMode::Color ? "COLOR" : "RAW");

    // Phase 25 / Phase 56 (review G1): the stack buffers were allocated for
    // the OLD frame size — memset with the new size overflowed the heap when
    // the ROI grew. Reallocate them at the new dimensions instead.
    if (m_fxAccum || m_fxFrames[0]) {
        for (int i = 0; i < FX_STACK_MAX; i++) {
            delete[] m_fxFrames[i];
            m_fxFrames[i] = nullptr;
        }
        delete[] m_fxAccum;
        m_fxAccum  = nullptr;
        m_fxHead = m_fxFilled = 0;
        // Phase 74: the stacker caches a reference position and a score
        // history in the OLD geometry; both are meaningless at a new
        // frame size, and a stale reference would shift every frame.
        m_ql.Reset();
        m_fxStackBuf.clear();
        m_live.Configure(m_fxN > 0 ? m_fxN : 10, m_liveExponential, m_liveAlpha);
        m_live.Reset(0, 0);
        m_qlLive = m_qlStack = 0.0f; m_qlReason = "";
    m_detail = raduk::core::DetailResult{};   // phase 185.1
        if (m_fxN > 0) { // stack mode still active — rebuild at new size
            size_t frameBytes = (size_t)width * height * 3;
            m_fxFrames[0] = new (std::nothrow) uint8_t[frameBytes]();   // gate only (183.1b)
            m_fxAccum = new (std::nothrow) uint32_t[(size_t)width * height * 3]();
        }
    }
    return true;
}

// ── Debayer mode control ───────────────────────────────────────

void PreviewRenderer::SetDebayerMode(DebayerMode m) {
    m_debayerMode = m;
    printf("[PreviewRenderer] Debayer mode: %s\n",
        m == DebayerMode::Color ? "COLOR" : "RAW");
}

void PreviewRenderer::CycleDebayer() {
    // Simple toggle: Color ↔ Raw
    SetDebayerMode(m_debayerMode == DebayerMode::Color
                   ? DebayerMode::Raw
                   : DebayerMode::Color);
}

// ── Mouse / drag handling ──────────────────────────────────────

// HandleMouseDown: called from WM_LBUTTONDOWN.
// Handles ROI rubber-band drag and reset popup clicks.
// Frame bar buttons removed — now native Win32 in ToolbarStrip.
bool PreviewRenderer::HandleMouseDown(float x, float y) {
    if (!m_hasLastRect) return false;

    // Start ROI drag if inside frame -- and not in the dock (207.0b: a zoomed
    // image can run under the band, where the clicks are the instruments').
    const auto& dk = m_layout.dock;
    const bool inDock = !dk.Empty() &&
        HitTest(x, y, D2D1::RectF(m_lastPreviewX + dk.x, dk.y, m_lastPreviewX + dk.R(), dk.B()));
    if (!inDock && HitTest(x, y, m_lastDestRect)) {
        m_dragState  = DragState::Dragging;
        m_dragStartX = x;
        m_dragStartY = y;
        m_dragCurX   = x;
        m_dragCurY   = y;
        m_pendingROIW = 0;
        m_pendingROIH = 0;
        m_showResetPopup = false;
        return true;
    }

    // HUD status line (resolution readout) — click to show reset popup
    if (HitTest(x, y, m_hudStatusRect)) {
        m_showResetPopup = !m_showResetPopup;
        m_dragState = DragState::Idle;
        return true;
    }

    // Reset popup button — fire full-sensor reset
    if (m_showResetPopup && HitTest(x, y, m_btnResetMax)) {
        m_showResetPopup = false;
        m_dragState = DragState::Idle;
        if (m_onROIChange)
            m_onROIChange(m_maxSensorW, m_maxSensorH, 0, 0);
        return true;
    }

    // Clicking anywhere else while reset popup is visible — dismiss it
    if (m_showResetPopup) {
        m_showResetPopup = false;
        return true;
    }

    if (m_dragState == DragState::Confirming) {
        m_dragState = DragState::Idle;
    }
    return false;
}

void PreviewRenderer::HandleMouseMove(float x, float y) {
    if (m_dragState != DragState::Dragging) return;
    m_dragCurX = x;
    m_dragCurY = y;
}

void PreviewRenderer::HandleMouseUp(float x, float y) {
    if (m_dragState != DragState::Dragging) return;

    m_dragCurX = x;
    m_dragCurY = y;

    if (!m_hasLastRect) { m_dragState = DragState::Idle; return; }

    // ── Convert screen drag rect → sensor pixel rect ──────────
    // destRect is the rendered frame on screen.
    // Sensor is m_sensorW × m_sensorH at the current ROI.
    float dW = m_lastDestRect.right  - m_lastDestRect.left;
    float dH = m_lastDestRect.bottom - m_lastDestRect.top;
    if (dW < 1.0f || dH < 1.0f) { m_dragState = DragState::Idle; return; }

    // Clamp drag rect to destRect bounds
    float x0 = (m_dragStartX < m_dragCurX) ? m_dragStartX : m_dragCurX;
    float y0 = (m_dragStartY < m_dragCurY) ? m_dragStartY : m_dragCurY;
    float x1 = (m_dragStartX > m_dragCurX) ? m_dragStartX : m_dragCurX;
    float y1 = (m_dragStartY > m_dragCurY) ? m_dragStartY : m_dragCurY;

    x0 = (x0 < m_lastDestRect.left)   ? m_lastDestRect.left   : x0;
    y0 = (y0 < m_lastDestRect.top)    ? m_lastDestRect.top    : y0;
    x1 = (x1 > m_lastDestRect.right)  ? m_lastDestRect.right  : x1;
    y1 = (y1 > m_lastDestRect.bottom) ? m_lastDestRect.bottom : y1;

    // Reject tiny drags (< 20px in either dimension) — these are accidental
    // clicks or spurious mouse events, not intentional ROI selections.
    if ((x1 - x0) < 20.0f || (y1 - y0) < 20.0f) {
        m_dragState = DragState::Idle;
        return;
    }

    // Screen selection width/height as fraction of displayed frame
    float fracW = (x1 - x0) / dW;
    float fracH = (y1 - y0) / dH;

    // Map to sensor pixels
    float rawW = fracW * (float)m_sensorW;
    float rawH = fracH * (float)m_sensorH;

    // Snap to ASI constraints: width multiple of 8, height multiple of 2
    int snapW = ((int)rawW / 8) * 8;
    int snapH = ((int)rawH / 2) * 2;

    // Enforce minimum size
    snapW = (snapW < 64)  ? 64  : snapW;
    snapH = (snapH < 64)  ? 64  : snapH;

    // Enforce maximum (full sensor)
    snapW = (snapW > m_maxSensorW) ? m_maxSensorW : snapW;
    snapH = (snapH > m_maxSensorH) ? m_maxSensorH : snapH;

    // Reject if essentially the same as current ROI (< 5% different)
    float diffW = (float)(m_sensorW - snapW) / m_sensorW;
    float diffH = (float)(m_sensorH - snapH) / m_sensorH;
    if (diffW < 0.05f && diffH < 0.05f) {
        m_dragState = DragState::Idle;
        return;
    }

    m_pendingROIW  = snapW;
    m_pendingROIH  = snapH;

    // ── Compute centred start position ─────────────────────────
    // Find the centre of the drag selection in sensor coordinates.
    // The drag was made within destRect which maps to current ROI.
    // We need to express this in full-sensor coordinates.
    // Since SetROI without SetStartPos centres on the full sensor,
    // the current ROI top-left in sensor space is:
    //   roiOriginX = (MAX_SENSOR_W - m_sensorW) / 2
    //   roiOriginY = (MAX_SENSOR_H - m_sensorH) / 2
    // (This is what the ASI SDK does when no start pos is set.)
    // But after the first SetStartPos, we track it explicitly via
    // m_sensorOriginX/Y — we'll default to centred for now.
    float selCentreX = (x0 + x1) * 0.5f;
    float selCentreY = (y0 + y1) * 0.5f;
    float normX = (selCentreX - m_lastDestRect.left) / dW;  // 0..1 across current ROI
    float normY = (selCentreY - m_lastDestRect.top)  / dH;

    // Centre of selection in full-sensor pixel space
    float sensorCX = normX * (float)m_sensorW;
    float sensorCY = normY * (float)m_sensorH;

    // Desired top-left of new ROI on current ROI (then offset to full sensor below)
    int startX = (int)(sensorCX - snapW * 0.5f);
    int startY = (int)(sensorCY - snapH * 0.5f);

    // Clamp so ROI stays within current sensor ROI dimensions
    if (startX < 0) startX = 0;
    if (startY < 0) startY = 0;
    if (startX + snapW > m_sensorW) startX = m_sensorW - snapW;
    if (startY + snapH > m_sensorH) startY = m_sensorH - snapH;

    // Snap to ASI constraints
    startX = (startX / 8) * 8;
    startY = (startY / 2) * 2;

    m_pendingROIX  = startX;
    m_pendingROIY  = startY;
    m_dragState    = DragState::Confirming;
    m_confirmTime  = std::chrono::steady_clock::now();

    printf("[ROI] Selection: %dx%d → snapped %dx%d at sensor (%d,%d)\n",
           (int)rawW, (int)rawH, snapW, snapH, startX, startY);
}

// ── DrawRubberBand ─────────────────────────────────────────────
// Drawn over the preview image during drag and confirming states.

void PreviewRenderer::DrawRubberBand() {
    if (!m_renderTarget || !m_hasLastRect) return;
    if (m_dragState == DragState::Idle) return;

    // Auto-apply after 2 seconds in Confirming state.
    // Phase 56 (review G2): do NOT invoke the ROI callback from inside the
    // render pass — it reallocates the frame ring while the render loop
    // still holds a FrameSlot* from GetLatestFrame(), so the subsequent
    // ReleaseRead() touched freed memory. Flag it instead; the main loop
    // fires it via FireDeferredROIApply() after releasing the frame.
    if (m_dragState == DragState::Confirming) {
        auto elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - m_confirmTime).count();
        if (elapsed >= 2.0 && m_onROIChange && m_pendingROIW > 0) {
            m_dragState = DragState::Idle;
            m_showResetPopup = false;
            m_roiAutoApplyPending = true;
            return;
        }
    }

    // Compute rubber-band screen rect (clamped to destRect)
    float x0 = (m_dragStartX < m_dragCurX) ? m_dragStartX : m_dragCurX;
    float y0 = (m_dragStartY < m_dragCurY) ? m_dragStartY : m_dragCurY;
    float x1 = (m_dragStartX > m_dragCurX) ? m_dragStartX : m_dragCurX;
    float y1 = (m_dragStartY > m_dragCurY) ? m_dragStartY : m_dragCurY;

    x0 = (x0 < m_lastDestRect.left)   ? m_lastDestRect.left   : x0;
    y0 = (y0 < m_lastDestRect.top)    ? m_lastDestRect.top    : y0;
    x1 = (x1 > m_lastDestRect.right)  ? m_lastDestRect.right  : x1;
    y1 = (y1 > m_lastDestRect.bottom) ? m_lastDestRect.bottom : y1;

    D2D1_RECT_F selRect = D2D1::RectF(x0, y0, x1, y1);
    float selW = x1 - x0, selH = y1 - y0;
    if (selW < 2.0f || selH < 2.0f) return;

    // Dimming overlay outside selection
    ID2D1SolidColorBrush* dimBrush = nullptr;
    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0,0,0,0.45f), &dimBrush);
    if (dimBrush) {
        // Top strip
        m_renderTarget->FillRectangle(
            D2D1::RectF(m_lastDestRect.left, m_lastDestRect.top,
                         m_lastDestRect.right, y0), dimBrush);
        // Bottom strip
        m_renderTarget->FillRectangle(
            D2D1::RectF(m_lastDestRect.left, y1,
                         m_lastDestRect.right, m_lastDestRect.bottom), dimBrush);
        // Left strip
        m_renderTarget->FillRectangle(
            D2D1::RectF(m_lastDestRect.left, y0, x0, y1), dimBrush);
        // Right strip
        m_renderTarget->FillRectangle(
            D2D1::RectF(x1, y0, m_lastDestRect.right, y1), dimBrush);
        dimBrush->Release();
    }

    // Selection border — cyan dashed look (two overlapping rects)
    if (m_accentBrush) {
        m_renderTarget->DrawRectangle(selRect, m_accentBrush, 1.5f);
        // Corner handles
        const float hSz = 6.0f;
        float corners[4][2] = {{x0,y0},{x1,y0},{x0,y1},{x1,y1}};
        for (auto& c : corners) {
            m_renderTarget->FillRectangle(
                D2D1::RectF(c[0]-hSz/2, c[1]-hSz/2, c[0]+hSz/2, c[1]+hSz/2),
                m_accentBrush);
        }
    }

    // Live size readout centred in the selection
    if (m_hudFont) {
        wchar_t buf[64];
        int dispW = 0, dispH = 0;

        if (m_dragState == DragState::Confirming && m_pendingROIW > 0) {
            // Show snapped size with countdown
            double elapsed = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - m_confirmTime).count();
            int countdown = (int)(2.0 - elapsed) + 1;
            swprintf(buf, 64, L"%d × %d  (applying in %ds)",
                     m_pendingROIW, m_pendingROIH, countdown);
        } else {
            // Live size during drag — calculate from current cursor
            float dW = m_lastDestRect.right - m_lastDestRect.left;
            float dH = m_lastDestRect.bottom - m_lastDestRect.top;
            if (dW > 0 && dH > 0) {
                dispW = ((int)((selW / dW) * m_sensorW) / 8) * 8;
                dispH = ((int)((selH / dH) * m_sensorH) / 2) * 2;
                dispW = (dispW < 64) ? 64 : dispW;
                dispH = (dispH < 64) ? 64 : dispH;
                swprintf(buf, 64, L"%d × %d", dispW, dispH);
            } else {
                buf[0] = 0;
            }
        }

        if (buf[0]) {
            // Background pill for readability
            D2D1_RECT_F labelRect = D2D1::RectF(
                x0 + selW/2.0f - 70.0f, y0 + selH/2.0f - 10.0f,
                x0 + selW/2.0f + 70.0f, y0 + selH/2.0f + 10.0f);

            ID2D1SolidColorBrush* bgBrush = nullptr;
            m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0,0,0,0.75f), &bgBrush);
            if (bgBrush) {
                m_renderTarget->FillRectangle(labelRect, bgBrush);
                bgBrush->Release();
            }

            m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            ID2D1SolidColorBrush* textBrush =
                (m_dragState == DragState::Confirming) ? m_amberBrush : m_accentBrush;
            m_renderTarget->DrawText(buf, (UINT32)wcslen(buf),
                                      m_hudFont, labelRect, textBrush);
        }
    }
}

// ── EndFrame ──────────────────────────────────────────────────

// The busy glow: red fading inward from each edge, at the level main.cpp
// sets from core/BusyGlow.h while autofocus runs. One gradient brush (red
// at the edge, clear 36 DIPs in), re-aimed for each edge. The corners get
// two strips over each other, which reads as the glow pooling there.
void PreviewRenderer::DrawBusyGlow() {
    if (m_busyGlow <= 0.001f || !m_renderTarget) return;
    if (!m_glowBrush) {
        const D2D1_GRADIENT_STOP stops[] = {
            {0.0f, D2D1::ColorF(1.0f, 0.10f, 0.06f, 0.55f)},
            {0.45f, D2D1::ColorF(1.0f, 0.10f, 0.06f, 0.18f)},
            {1.0f, D2D1::ColorF(1.0f, 0.10f, 0.06f, 0.0f)},
        };
        ID2D1GradientStopCollection* coll = nullptr;
        if (FAILED(m_renderTarget->CreateGradientStopCollection(stops, 3, &coll)) || !coll) return;
        m_renderTarget->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(1, 0)),
            coll, &m_glowBrush);
        coll->Release();
        if (!m_glowBrush) return;
    }
    const D2D1_SIZE_F sz = m_renderTarget->GetSize();
    const float w = 36.0f, W = sz.width, H = sz.height;
    m_glowBrush->SetOpacity((std::min)(1.0f, m_busyGlow));
    auto strip = [&](D2D1_POINT_2F from, D2D1_POINT_2F to, D2D1_RECT_F r) {
        m_glowBrush->SetStartPoint(from);
        m_glowBrush->SetEndPoint(to);
        m_renderTarget->FillRectangle(r, m_glowBrush);
    };
    strip({0, 0}, {w, 0}, D2D1::RectF(0, 0, w, H));                 // left
    strip({W, 0}, {W - w, 0}, D2D1::RectF(W - w, 0, W, H));         // right
    strip({0, 0}, {0, w}, D2D1::RectF(0, 0, W, w));                 // top
    strip({0, H}, {0, H - w}, D2D1::RectF(0, H - w, W, H));         // bottom
}

void PreviewRenderer::EndFrame() {
    if (!m_renderTarget) return;
    DrawBusyGlow();
    HRESULT hr = m_renderTarget->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET)
        printf("[PreviewRenderer] Render target lost\n");
}

// ── RenderFrame ───────────────────────────────────────────────

// ── Phase 74: shifted copy for the quick-look stacker ─────────
// Writes src into dst displaced by (dx, dy) buffer pixels, zero-filling
// the margin that shifts in. Row-wise memcpy over the overlapping span,
// so there are no per-pixel branches. dx/dy are always even, which keeps
// the debayer 2x2 block phase intact - an odd shift would only move that
// phase and add nothing, since each block is four identical values.
static void ShiftCopyRGB(uint8_t* dst, const uint8_t* src,
                         int w, int h, int dx, int dy) {
    const size_t rowBytes = (size_t)w * 3;
    memset(dst, 0, rowBytes * (size_t)h);
    // dst(x,y) = src(x-dx, y-dy); clamp to where a source exists.
    const int y0 = dy > 0 ? dy : 0;
    const int y1 = dy > 0 ? h  : h + dy;   // exclusive
    const int x0 = dx > 0 ? dx : 0;
    const int x1 = dx > 0 ? w  : w + dx;
    if (y1 <= y0 || x1 <= x0) return;
    const size_t span = (size_t)(x1 - x0) * 3;
    for (int y = y0; y < y1; y++) {
        const uint8_t* s = src + ((size_t)(y - dy) * w + (size_t)(x0 - dx)) * 3;
        uint8_t*       d = dst + ((size_t)y * w + (size_t)x0) * 3;
        memcpy(d, s, span);
    }
}

void PreviewRenderer::RenderFrame(const raduk::core::FrameSlot* frame,
                                   int previewX, int previewWidth, int windowHeight,
                                   int statusBarHeight,
                                   double fps, uint64_t frameCount, int droppedFrames) {
    if (!m_renderTarget) return;

    // v1.1.1: hold the newest frame between camera frames. Each frame is
    // delivered exactly once (SDK semantics), so whenever the camera rate
    // drops below the ~60Hz render loop most render ticks arrive with
    // frame == null — and the preview flashed NO SIGNAL between frames
    // (visible at any exposure > ~16ms; the old always-a-frame emulator
    // masked it). Redraw the held copy instead; NO SIGNAL only appears
    // after HOLD_TIMEOUT_MS with no frames at all (real signal loss).
    raduk::core::FrameSlot holdShim;
    // Phase 74: whether THIS tick carries a genuinely new camera frame.
    // Everything below also runs on held redraws, so anything that
    // accumulates has to ask first.
    bool isNewFrame = false;
    if (frame && frame->data && frame->width > 0 && frame->height > 0) {
        isNewFrame = true;
        size_t bytes = (size_t)frame->width * frame->height
                     * (frame->bitDepth == 16 ? 2 : 1);
        m_holdBuf.assign(frame->data, frame->data + bytes);
        m_holdW     = (int)frame->width;
        m_holdH     = (int)frame->height;
        m_holdDepth = frame->bitDepth;
        m_holdTime  = std::chrono::steady_clock::now();
    } else if (!m_holdBuf.empty()) {
        auto ageMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - m_holdTime).count();
        if (ageMs < HOLD_TIMEOUT_MS) {
            holdShim.data     = m_holdBuf.data();
            holdShim.dataSize = m_holdBuf.size();
            holdShim.width    = (uint32_t)m_holdW;
            holdShim.height   = (uint32_t)m_holdH;
            holdShim.bitDepth = (uint8_t)m_holdDepth;
            frame = &holdShim;
        }
    }

    int previewHeight = windowHeight - statusBarHeight;
    float px = (float)previewX;
    float pw = (float)previewWidth;
    float ph = (float)previewHeight;

    // Phase 26 follow-up: the brushes hold tinted colours taken when
    // they were created, so a palette change has to rebuild them. This
    // is why switching night vision on mid-session used to leave the
    // overlays in day colours until a restart; StatusBar already did
    // this and the preview did not.
    if (m_brushPaletteGen != Theme::PaletteGeneration()) {
        ReleaseBrushes();
        CreateBrushes();
    }
    m_renderTarget->BeginDraw();
    m_renderTarget->Clear(Theme::Color(Theme::BG_VOID));

    // No PushAxisAlignedClip needed — D2D is attached to the preview child HWND
    // which is automatically hardware-clipped to its own bounds.

    // The frame must also be the size the buffers were made for. Field
    // crash, 2026-11-07 (three times, also on the build before): drag a
    // box and SetFrameSize shrinks m_rgbBuffer at once, but a frame of
    // the OLD, larger size can still arrive for a pass or two. The
    // debayer writes frame->width x height pixels, so it ran off the
    // end of the new buffer -- an access violation about a second after
    // the box, whenever that timing came up. A stale frame is skipped:
    // the next one is the new size.
    bool hasFrame = (frame && frame->data && m_rgbBuffer
                     && frame->width > 0 && frame->height > 0
                     && (int)frame->width  == m_frameWidth
                     && (int)frame->height == m_frameHeight
                     && (size_t)frame->width * frame->height * 3 <= m_rgbBufferSize);

    // Phase 207.0: where the image and the instruments go this pass
    // (core/ViewLayout.h). CalculateZoomedRect and DrawSidePanels read it.
    DecideLayout(hasFrame, hasFrame ? (int)frame->width : 0, hasFrame ? (int)frame->height : 0, pw, ph);
    m_carryFps = false;   // 207.0b: set again only if the dock's FRAMES line is drawn
    if (!m_showOverlays) m_readoutReport = L"hidden";   // 207.0c
    float reticleCX = px + m_layout.area.x + m_layout.area.w / 2.0f;
    float reticleCY = m_layout.area.y + m_layout.area.h / 2.0f;
    float reticleW  = m_layout.area.w, reticleH = m_layout.area.h;

    // Phases 27 & 28: calibrate into a scratch buffer, once, before
    // either debayer path reads the frame. frame->data is deliberately
    // NOT modified -- the recording and the sharpness metric read the
    // same pointer and must keep seeing raw sensor data.
    const uint8_t* rawSrc = frame ? frame->data : nullptr;
    m_calApplied = false;
    if (hasFrame && m_calEnabled && m_cal) {
        const size_t bytes = (size_t)frame->width * frame->height
                           * (frame->bitDepth == 16 ? 2 : 1);
        if (m_calBuf.size() != bytes) m_calBuf.resize(bytes);
        if (m_cal->Apply(frame->data, m_calBuf.data(),
                         (int)frame->width, (int)frame->height,
                         frame->bitDepth)) {
            rawSrc       = m_calBuf.data();
            m_calApplied = true;
        }
    }

    if (hasFrame) {
        D2D1_RECT_F destRect = CalculateZoomedRect(
            frame->width, frame->height, previewX, previewWidth, previewHeight);

        // ── Phase 93: produce the pixels only when they changed ──
        //
        // Measured: at the full sensor the render loop makes 31 passes
        // a second while the camera delivers 1.9 frames a second, so 94
        // per cent of passes were re-debayering, re-stretching and
        // re-uploading a frame they had already done. That is about
        // 100 MB of memory traffic per pass at 3840x2160 -- near 3 GB
        // a second of it -- for a picture identical to the one already
        // on screen, and it was starving the capture thread of the
        // bandwidth it needed to take frames off the camera.
        //
        // This is NOT a frame-rate cap. The loop still repaints at its
        // own rate and every overlay stays live; only the work that
        // derives new pixels is skipped, and the already-uploaded
        // bitmap is drawn again instead.
        //
        // Gated on the frame AND on everything that changes what the
        // pixels look like, so toggling debayer, FX, the stretch or
        // RGB align takes effect on the next pass rather than waiting
        // for the camera. Miss one and the symptom is a stale image
        // until the next frame arrives, so the list is explicit rather
        // than clever.
        const uint64_t pixelKey =
              (uint64_t)(m_debayerMode == DebayerMode::Color ? 1u : 0u)
            | ((uint64_t)m_displayFX        <<  1)
            | ((uint64_t)(m_showClip ? 1 : 0) << 8)
            | ((uint64_t)(m_showClip ? (m_clipFlash / 8) & 0xFF : 0) << 9)
            | ((uint64_t)(m_stretchOn ? 1 : 0) << 17)
            | ((uint64_t)(m_black & 0xFF)   << 18)
            | ((uint64_t)(m_white & 0xFF)   << 26)
            | ((uint64_t)(m_rgbAlignEnabled ? 1 : 0) << 34)
            | ((uint64_t)((m_rgbAlignManual + 64) & 0x7F) << 35)
            | ((uint64_t)(m_calEnabled && m_cal ? 1 : 0) << 42)
            | ((uint64_t)(frame->bitDepth & 0x3F) << 43);

        const bool needUpload = !m_haveUpload
                             || frame->frameNumber != m_lastFrameNumber
                             || pixelKey           != m_lastPixelKey;
        m_lastFrameNumber = frame->frameNumber;
        m_lastPixelKey    = pixelKey;

        // ── Draw sensor image ──────────────────────────────────
        if (!needUpload) {
            // Nothing to do: the bitmap already holds this frame,
            // processed these same ways. It is drawn below.
        } else if (m_debayerMode == DebayerMode::Color) {
            DebayerRGGB(rawSrc, m_rgbBuffer,
                        frame->width, frame->height, frame->bitDepth);

            // ── Phase 25: Display FX ──────────────────────────
            const uint8_t* fxSrc = m_rgbBuffer; // default: unmodified
            size_t n = (size_t)frame->width * frame->height;

            if (m_displayFX == DisplayFX::Boost2x ||
                m_displayFX == DisplayFX::Boost4x) {
                int mult = (m_displayFX == DisplayFX::Boost2x) ? 2 : 4;
                // Apply in-place to a temp copy so m_rgbBuffer stays raw for snapshot
                static thread_local std::vector<uint8_t> boostBuf;
                boostBuf.resize(n * 3);
                for (size_t i = 0; i < n * 3; i++) {
                    int v = (int)m_rgbBuffer[i] * mult;
                    boostBuf[i] = (uint8_t)(v > 255 ? 255 : v);
                }
                fxSrc = boostBuf.data();
            } else if ((m_displayFX == DisplayFX::Stack3  ||
                        m_displayFX == DisplayFX::Stack5  ||
                        m_displayFX == DisplayFX::Stack10) &&
                       m_fxAccum && m_fxFrames[0] && m_fxN > 0) {
                // Quality-gated, centroid-aligned stack of the last N
                // ADMITTED frames.
                //
                // Offer() only on a new frame. RenderFrame also runs on
                // held redraws between camera frames, and the old code
                // re-accumulated the held copy on every tick - so at any
                // exposure longer than a render tick "STACK 10f" was a few
                // distinct frames counted many times over.
                if (isNewFrame) {
                    auto v = m_ql.Offer(m_rgbBuffer,
                                        (int)frame->width, (int)frame->height);
                    m_qlLive   = v.score;
                    m_qlReason = v.reason;
                    if (v.admit) {
                        // Phase 183.1b: the stack is kept in 16 bits on the
                        // superpixel grid and registered to a fraction of a
                        // superpixel (core/LiveStack.h), not as 8-bit display
                        // bytes at even shifts. Built from the raw frame the
                        // debayer above used (calibrated when calibration is
                        // on), RGGB as the preview assumes.
                        namespace ls = raduk::core::livestack;
                        const int fw = (int)frame->width, fh = (int)frame->height;
                        if (m_live.Width() != fw / 2 || m_live.Height() != fh / 2) {
                            m_live.Configure(m_fxN, m_liveExponential, m_liveAlpha);
                            m_live.Reset(fw / 2, fh / 2);
                        }
                        m_live16.resize(n);
                        if (frame->bitDepth == 16) {
                            memcpy(m_live16.data(), rawSrc, n * 2);
                        } else {
                            for (size_t i = 0; i < n; i++) m_live16[i] = (uint16_t)(rawSrc[i] << 8);
                        }
                        ls::SuperFromBayer16(m_live16.data(), fw, fh, 0, 0, m_liveFrame);
                        m_live.Add(m_liveFrame, v.fdx * 0.5f, v.fdy * 0.5f);
                        m_fxFilled = m_live.Filled();

                        // The score is of the UNSHARPENED stack, by the same
                        // metric and window as the live frame, so the two stay
                        // comparable; sharpening would inflate it.
                        m_liveMean8.resize(n * 3);
                        ls::ToPreview8(m_live.Mean(), fw / 2, fh / 2, m_liveMean8.data(), fw, fh);
                        m_qlStack = raduk::core::QuickLookStacker::ScoreWindow(
                            m_liveMean8.data(), fw, fh, m_ql.RefX(), m_ql.RefY());

                        // Phase 185.1: the Detail meter on the same unsharpened
                        // stack the score uses (sharpening would inflate it),
                        // around the same reference, every 2 s at most
                        // (a 2-D FFT is a few ms; not every frame). Since
                        // 185.1b it reads the 16-bit mean on its own
                        // superpixel grid, not the 8-bit preview made from it.
                        {
                            const auto dnow = std::chrono::steady_clock::now();
                            if (!m_ql.Learning() &&
                                dnow - m_detLast >= std::chrono::seconds(2)) {
                                m_detLast = dnow;
                                m_detail = raduk::core::MeasureDetailSuper(
                                    m_live.Mean().data(), m_live.Width(), m_live.Height(),
                                    m_ql.RefX() / 2, m_ql.RefY() / 2,
                                    m_detArcsecPx, m_detApertureMm);
                            }
                        }

                        // Sharpening costs about 50 ms a pass at a 1280x960
                        // crop on one core and ten times that at the full
                        // sensor, so above a crop it runs at most four times
                        // a second; the stack itself still takes every frame.
                        const ULONGLONG now = GetTickCount64();
                        const bool big = (size_t)(fw / 2) * (size_t)(fh / 2) > 400000;
                        m_fxStackBuf.resize(n * 3);
                        if (m_sharpen == 0) {
                            m_fxStackBuf = m_liveMean8;
                        } else if (!big || now - m_liveSharpenedAt >= 250 || m_fxFilled <= 1) {
                            ls::Sharpen(m_live.Mean(), m_liveSharp, fw / 2, fh / 2, SharpenGains());
                            ls::ToPreview8(m_liveSharp, fw / 2, fh / 2, m_fxStackBuf.data(), fw, fh);
                            m_liveSharpenedAt = now;
                        }
                    }
                }
                // Hold the last composed stack on skipped frames and held
                // redraws, so the display does not flicker back to raw.
                if (m_fxFilled > 0 && m_fxStackBuf.size() == n * 3)
                    fxSrc = m_fxStackBuf.data();
            }
            // Phase 185.1b: the Detail meter's own small stack while a run
            // records, whatever the FX shows, so every run gets a figure
            // measured the same way (core/DetailRunStack.h). New frames
            // only, from the same raw frame the debayer used.
            if (isNewFrame && m_runDetailWanted) {
                const double nowSec = std::chrono::duration<double>(
                    std::chrono::steady_clock::now().time_since_epoch()).count();
                m_detailRun.Offer(m_rgbBuffer, rawSrc, (int)frame->width, (int)frame->height,
                                  (int)frame->bitDepth, nowSec, m_detArcsecPx, m_detApertureMm);
            }
            // ── Phase 29: Ghost Frame Overlay ─────────────────
            // Blend stored ghost at 50% over fxSrc into a temp buffer.
            // Only active if ghost enabled and dimensions match.
            static thread_local std::vector<uint8_t> ghostBuf;
            if (m_ghostEnabled && m_ghostFrame &&
                m_ghostW == frame->width && m_ghostH == frame->height) {
                ghostBuf.resize(n * 3);
                for (size_t i = 0; i < n * 3; i++) {
                    // 50% live + 50% ghost
                    ghostBuf[i] = (uint8_t)(((int)fxSrc[i] + (int)m_ghostFrame[i]) >> 1);
                }
                fxSrc = ghostBuf.data();
            }
            // ── End Ghost ─────────────────────────────────────

            std::vector<uint8_t> rgba(n * 4);

            // Clip flash: alternate red / original every 8 frames
            bool flashOn = m_showClip && ((m_clipFlash / 8) % 2 == 0);
            ++m_clipFlash;

            // Phase 37: the stretch as a 256-entry table, built once per
            // frame instead of two multiplies and a clamp on every one of
            // several million subpixels.
            const bool stretchOn = StretchActive();
            uint8_t lut[256];
            if (stretchOn) {
                const int lo = m_black, hi = m_white;
                const int span = (hi > lo) ? (hi - lo) : 1;   // SetStretch
                for (int v = 0; v < 256; v++) {               // keeps hi>lo
                    int o = (v - lo) * 255 / span;
                    lut[v] = (uint8_t)(o < 0 ? 0 : (o > 255 ? 255 : o));
                }
            }

            // The sharper feed (2026-12-12): a RAW16 frame shown plainly
            // (no FX, no ghost) is stretched from its top 12 bits rather
            // than the 8 the debayer kept, so a planet stretched 4 to 8
            // times does not band. It reads the same superpixel cell the
            // debayer did, from rawSrc (calibrated when calibration is
            // on), and m_rgbBuffer is left as it is for the readout, the
            // snapshot and the ghost. At every 8-bit value the 12-bit
            // table equals the 8-bit one (core/DisplayStretch.h), so only
            // the tones between change. Stacks and boosts are 8-bit
            // buffers and keep the 8-bit table.
            const bool fine16 = stretchOn && frame->bitDepth == 16 &&
                                fxSrc == m_rgbBuffer;
            uint8_t lut12[4096];
            if (fine16) raduk::core::BuildStretchLut12(m_black, m_white, lut12);
            const uint16_t* raw16 = fine16 ? reinterpret_cast<const uint16_t*>(rawSrc) : nullptr;
            const int fW = (int)frame->width, fH = (int)frame->height;
            int fx = 0, fy = 0;   // this pixel's place, kept without a divide

            for (size_t i = 0; i < n; i++) {
                uint8_t r = fxSrc[i*3+0];
                uint8_t g = fxSrc[i*3+1];
                uint8_t b = fxSrc[i*3+2];
                // Phase 37: display stretch, FIRST. It is a transfer
                // function on the real pixel values, so it has to run
                // before night vision collapses them to luminance and
                // before a single channel is picked out -- otherwise it
                // would be stretching the output of those, not the image.
                if (fine16) {
                    const int cx = fx & ~1, cy = fy & ~1;
                    if (cx + 1 < fW && cy + 1 < fH) {
                        const size_t c = (size_t)cy * fW + cx;
                        r = lut12[raw16[c] >> 4];
                        g = lut12[(((uint32_t)raw16[c + 1] + raw16[c + fW]) / 2) >> 4];
                        b = lut12[raw16[c + fW + 1] >> 4];
                    } else {
                        // An odd last row or column the debayer left: as before.
                        r = lut[r]; g = lut[g]; b = lut[b];
                    }
                    if (++fx == fW) { fx = 0; ++fy; }
                } else if (stretchOn) {
                    r = lut[r]; g = lut[g]; b = lut[b];
                }
                // Phase 26: Night Vision — Rec.709 luminance → red channel only.
                // Phase 132.1: the green fraction is Theme's token, now 0,
                // so the image and the chrome around it agree. A constexpr
                // zero, so this costs no more per pixel than before.
                if (m_nightVision) {
                    uint8_t lum = (uint8_t)(0.2126f*r + 0.7152f*g + 0.0722f*b);
                    r = lum;
                    g = (uint8_t)(lum * Theme::kNightGreenFraction);
                    b = 0;
                }
                // Phase 38: Single-Channel Display Mode
                if (m_channelMode != ChannelMode::All) {
                    uint8_t ch = (m_channelMode == ChannelMode::R) ? r
                               : (m_channelMode == ChannelMode::G) ? g : b;
                    r = ch; g = ch; b = ch;
                }
                if (flashOn && (r == 255 || g == 255 || b == 255)) {
                    rgba[i*4+0] = 220; rgba[i*4+1] = 10; rgba[i*4+2] = 10;
                } else {
                    rgba[i*4+0] = r; rgba[i*4+1] = g; rgba[i*4+2] = b;
                }
                rgba[i*4+3] = 255;
            }

            // ── RGB Align (Phase 23; corrected in Phase 168) ───
            // Display only. core/RgbAlign.h moves blue and red together by
            // exactly the computed dispersion, split at the band's middle,
            // along the zenith's direction in the frame
            // (CameraZenithAngleDeg), and adds nothing automatic when an
            // ADC is fitted. It used to move them apart by 1.5 times the
            // dispersion, along rows only: the owner's double image,
            // 2026-11-21.
            if (m_rgbAlignEnabled && frame->width > 0 && frame->height > 0) {
                const auto& rig = raduk::core::RigConfig::Get();
                double sepPx = 0.0;
                if (m_mountAltDeg > 0.0 && rig.plateScaleArcsecPx > 0.0f) {
                    auto adc = raduk::core::ADCAssistant::Compute(m_mountAltDeg);
                    sepPx = adc.separationArcsec / rig.plateScaleArcsecPx;
                }
                const auto sh = raduk::core::ComputeRgbAlign(
                    sepPx, m_rgbAlignManual, rig.cameraZenithAngleDeg,
                    raduk::core::BlueShareOfDispersion(rig.filterLowNm, rig.filterHighNm),
                    rig.adcFitted);
                int shown = (int)std::lround(sh.totalPx);
                m_rgbAlignShift = shown > 40 ? 40 : shown < -40 ? -40 : shown;
                auto clampS = [](int v) { return v > 40 ? 40 : v < -40 ? -40 : v; };
                const int bx = clampS(sh.bx), by = clampS(sh.by), rx = clampS(sh.rx), ry = clampS(sh.ry);

                if (bx || by || rx || ry) {
                    const int W = frame->width, H = frame->height;
                    std::vector<uint8_t> aligned(rgba);
                    for (int y = 0; y < H; y++) {
                        for (int x = 0; x < W; x++) {
                            const size_t dst = (size_t)(y * W + x) * 4;
                            const int bxs = x + bx, bys = y + by;
                            aligned[dst + 2] = (bxs >= 0 && bxs < W && bys >= 0 && bys < H)
                                ? rgba[(size_t)(bys * W + bxs) * 4 + 2] : 0;
                            const int rxs = x + rx, rys = y + ry;
                            aligned[dst + 0] = (rxs >= 0 && rxs < W && rys >= 0 && rys < H)
                                ? rgba[(size_t)(rys * W + rxs) * 4 + 0] : 0;
                        }
                    }
                    rgba = std::move(aligned);
                }
            } else {
                m_rgbAlignShift = 0;
            }

            // Phase 89: the share view gets the same finished bytes,
            // before they go anywhere else. It skips most frames itself.
            if (m_presentSink)
                m_presentSink(rgba.data(), (int)frame->width, (int)frame->height);
            if (m_bitmap) {
                D2D1_RECT_U srcRect = D2D1::RectU(0, 0, frame->width, frame->height);
                m_bitmap->CopyFromMemory(&srcRect, rgba.data(), frame->width * 4);
                m_haveUpload = true;
            }
        } else { // DebayerMode::Raw — grayscale Bayer
            size_t n = (size_t)frame->width * frame->height;
            std::vector<uint8_t> rgba(n * 4);
            const uint8_t* src = rawSrc;
            bool flashOn = m_showClip && ((m_clipFlash / 8) % 2 == 0);
            // ASI RAW16 is left-aligned in the 16-bit word (full 0-65535
            // range), so reducing to 8 bits needs >> 8. The previous >> 4
            // left 0-4095, which the uint8_t cast wrapped (4096 -> 0), so
            // every pixel brighter than 4095 came out dark. FrameAnalyzer
            // fixed this same bug; the renderer never got the fix.
            for (size_t i = 0; i < n; i++) {
                uint8_t v = (frame->bitDepth == 16)
                    ? (uint8_t)(reinterpret_cast<const uint16_t*>(src)[i] >> 8)
                    : src[i];
                if (flashOn && v == 255) {
                    rgba[i*4+0] = 220; rgba[i*4+1] = 10; rgba[i*4+2] = 10;
                } else {
                    rgba[i*4+0] = rgba[i*4+1] = rgba[i*4+2] = v;
                }
                rgba[i*4+3] = 255;
            }
            // Phase 89: the share view gets the same finished bytes,
            // before they go anywhere else. It skips most frames itself.
            if (m_presentSink)
                m_presentSink(rgba.data(), (int)frame->width, (int)frame->height);
            if (m_bitmap) {
                D2D1_RECT_U srcRect = D2D1::RectU(0, 0, frame->width, frame->height);
                m_bitmap->CopyFromMemory(&srcRect, rgba.data(), frame->width * 4);
                m_haveUpload = true;
            }
        }

        // The draw is unconditional; only the work that PRODUCES the
        // pixels is skipped above. That is the whole of this change:
        // the overlays, the reticle, the zoom and the rubber band all
        // keep repainting at the loop's rate, because the bitmap is
        // already on the GPU and drawing it again is nearly free.
        if (m_bitmap && m_haveUpload)
            m_renderTarget->DrawBitmap(m_bitmap, destRect, 1.0f,
                D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);

        // Phase 207.0: the instrument band or column, a shade off the void
        // with a hairline on its image side, so it reads as part of the
        // window and not as more sky.
        if (m_layout.mode != raduk::core::viewlayout::Mode::Overlay && m_panelBgBrush) {
            const auto& d = m_layout.dock;
            m_renderTarget->FillRectangle(D2D1::RectF(px + d.x, d.y, px + d.R(), d.B()), m_panelBgBrush);
            if (m_dimBrush) {
                if (m_layout.mode == raduk::core::viewlayout::Mode::DockBottom)
                    m_renderTarget->DrawLine(D2D1::Point2F(px + d.x, d.y + 0.5f), D2D1::Point2F(px + d.R(), d.y + 0.5f), m_dimBrush, 0.75f);
                else
                    m_renderTarget->DrawLine(D2D1::Point2F(px + d.x + 0.5f, d.y), D2D1::Point2F(px + d.x + 0.5f, d.B()), m_dimBrush, 0.75f);
            }
        }

        // ── Frame control bar (outside clip — drawn after PopClip below) ──
        // Store destRect for bar drawing and hit testing
        m_lastDestRect = destRect;
        m_hasLastRect  = true;
        // Also store full preview extents so DrawFrameBar spans the whole
        // preview region, not just the image rect width.
        m_lastPreviewX = px;
        m_lastPreviewW = pw;
        m_lastPreviewH = ph;
        // Reticle centre from frame rect
        reticleCX = (destRect.left + destRect.right)  / 2.0f;
        reticleCY = (destRect.top  + destRect.bottom) / 2.0f;
        reticleW  = destRect.right  - destRect.left;
        reticleH  = destRect.bottom - destRect.top;
    } else {
        m_hasLastRect = false;
        m_lastPreviewX = px;
        m_lastPreviewW = pw;
        m_lastPreviewH = ph;
        if (m_titleFont && m_dimBrush) {
            D2D1_RECT_F r = D2D1::RectF(px, ph/2.0f-20, px+pw, ph/2.0f+20);
            m_titleFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            m_renderTarget->DrawText(L"NO SIGNAL", 9, m_titleFont, r, m_dimBrush);
        }
    }

    // Reticle
    if (m_showReticle && m_reticleBrush)
        DrawReticle(reticleCX, reticleCY, reticleW, reticleH);

    // Phase 187.1: COLLIMATE's ring, shadow and offset.
    if (m_collimation.valid && m_hasLastRect)
        DrawCollimationOverlay();

    // ADC overlay — dispersion arrow + severity label.
    //
    // Also gated on there BEING a corrector in the train. The arrow
    // says how far a corrector would have to work; with no corrector
    // fitted it is a readout about a part you do not own, and the
    // owner asked for all of it to stay dark until one is.
    if (m_showOverlays && m_showADC && m_mountAltDeg > 0.0 &&
        raduk::core::RigConfig::Get().adcFitted)
        DrawADCOverlay(pw, ph);

    // Quality bar graph — per-frame sharpness history (Phase 25a)
    if (m_showOverlays && m_showQualityGraph && m_qualCount > 0) {
        if (!m_layout.qual.Empty())   // 207.0: in the dock, under the histogram
            DrawQualityGraphAt(px + m_layout.qual.x, m_layout.qual.y, m_layout.qual.w, m_layout.qual.h);
        else if (m_layout.mode == raduk::core::viewlayout::Mode::Overlay)
            DrawQualityGraph(px, pw, ph);
    }

    // HUD — caption, zoom hint, mode labels, pixel readout and the
    // LIVE status line, all inside this one block.
    //
    // Gated as a unit by U. Everything drawn over the image goes except
    // the reticle, which is the one overlay you are using the image
    // THROUGH rather than reading off it -- hiding it while centring a
    // target would defeat the point of being able to clear the view.
    if (m_showOverlays && m_hudFont && m_titleFont) {
        wchar_t buf[256];
        const wchar_t* debayerTag =
            m_debayerMode == DebayerMode::Color ? L"COLOR" : L"RAW";

        // Phase 120: the banner went to the status strip and the window
        // title, which already carries the version. Each figure once.
        (void)debayerTag;

        // Phase 207.0c: the view's states and readouts, each in its home
        // (docs/View-Layout-Contract.md): the states in the tool row beside
        // the view buttons, the measurements in the band's info lines (or,
        // with no band, down the right under the tool row). None floats at
        // an edge of the image any more.
        DrawViewReadouts(px, pw);

        // Pixel Value Readout (Phase 24), now carrying the absolute
        // coordinate as well when a solve can supply one (Phase 47b).
        if (m_pixelReadout && m_rgbBuffer && m_frameWidth > 0 && m_hasLastRect) {
            DrawPixelReadout(px, pw, ph);
        }

        // Directional rose (Phase 47b). Not tied to the pixel readout:
        // which way a jog pushes the image is worth knowing while
        // framing, and the readout is a hover tooltip that is only
        // there when the cursor is.
        DrawDirectionRose(px, pw, ph);

        // Phase 174.7's focus figures moved into the lower-right panel
        // (174.10, DrawSidePanels).

        if (hasFrame && frame) {
            // The count is the one thing here the strip does not show,
            // and this line is what you click for the reset popup.
            swprintf(buf, 256, L"FRAMES: %llu", frameCount);
        } else {
            swprintf(buf, 64, L"WAITING FOR FRAMES...");
        }
        const size_t framesLen = wcslen(buf);   // the clickable part
        // 207.0b, the owner: "we can move frames up. also can show FPS there
        // as well as write speed when recording". In the dock the line says
        // the rate and, while recording, what reaches the disk each second.
        std::wstring dockTail;
        m_carryFps = false;
        if (!m_layout.frames.Empty() && hasFrame) {
            wchar_t t[96];
            swprintf(t, 96, L"   %.1f FPS", fps);
            dockTail = t;
            m_carryFps = true;
            if (m_writeMBs >= 0.0) {
                swprintf(t, 96, m_writeMBs < 10.0 ? L"   WRITE %.1f MB/s" : L"   WRITE %.0f MB/s", m_writeMBs);
                dockTail += t;
            }
        }
        float statusY = ph - 24.0f;
        float statusX = px + 8.0f, statusR = px + pw - 8.0f;
        if (!m_layout.frames.Empty()) {   // 207.0: at the foot of the dock's left column
            statusX = px + m_layout.frames.x;
            statusY = m_layout.frames.y;
            statusR = px + m_layout.frames.R();
        }
        // Store rect for hit testing — user can click it to get reset popup
        m_hudStatusRect = D2D1::RectF(statusX, statusY, statusX + 292.0f, statusY+18);
        D2D1_RECT_F statusRect = D2D1::RectF(statusX, statusY, statusR, statusY+18);
        m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        // Highlight the clickable portion (resolution text) slightly brighter
        ID2D1SolidColorBrush* statusBrush = hasFrame ? m_accentBrush : m_dimBrush;
        m_renderTarget->DrawText(buf, (UINT32)wcslen(buf), m_hudFont, statusRect,
            statusBrush);
        if (!dockTail.empty()) {
            // After the count, in the strip's own FPS colours: accent above
            // 30, amber below; WRITE in the text colour. Clipped to the box.
            if (m_dwriteFactory) {
                IDWriteTextLayout* lay = nullptr;
                if (SUCCEEDED(m_dwriteFactory->CreateTextLayout(buf, (UINT32)framesLen, m_hudFont, 600.0f, 18.0f, &lay)) && lay) {
                    DWRITE_TEXT_METRICS tm{};
                    lay->GetMetrics(&tm);
                    lay->Release();
                    const float x0 = statusX + tm.widthIncludingTrailingWhitespace;
                    ID2D1SolidColorBrush* fb = fps > 30.0 ? m_accentBrush : m_amberBrush;
                    if (!fb) fb = m_textBrush;
                    m_renderTarget->DrawText(dockTail.c_str(), (UINT32)dockTail.size(), m_hudFont,
                                             D2D1::RectF(x0, statusY, statusR, statusY + 18), fb,
                                             D2D1_DRAW_TEXT_OPTIONS_CLIP);
                }
            }
        }
        // Subtle underline on the resolution hit area to hint it's clickable
        if (hasFrame && m_dimBrush) {
            m_renderTarget->DrawLine(
                D2D1::Point2F(statusX, statusY+17),
                D2D1::Point2F(statusX + (float)framesLen*7.2f, statusY+17),
                m_dimBrush, 0.5f);
        }
    }

    // Rubber-band ROI selection overlay
    DrawRubberBand();

    // Snapshot notification (Phase 22) — "SAVED: filename" for ~3s
    if (m_snapTimer > 0 && m_hudFont && m_greenBrush) {
        --m_snapTimer;
        D2D1_RECT_F nr = D2D1::RectF(px + pw/2.0f - 200, ph/2.0f - 14,
                                      px + pw/2.0f + 200, ph/2.0f + 14);
        m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        m_renderTarget->DrawText(m_snapMsg.c_str(),
                                 (UINT32)m_snapMsg.size(),
                                 m_hudFont, nr, m_greenBrush);
    }

    // Reset popup
    if (m_showResetPopup) DrawResetPopup();

    // Frame bar buttons removed — now Win32 native buttons in ToolbarStrip above preview.
}

// ── DrawResetPopup ─────────────────────────────────────────────
// Small popup anchored above the HUD status line.
// Appears when user clicks the resolution readout.
// Contains a single "RESET TO 3840×2160" button.

void PreviewRenderer::DrawResetPopup() {
    if (!m_renderTarget || !m_barFont || !m_barBgBrush || !m_hudFont) return;

    // Anchor popup just above the HUD status rect
    const float popW   = 180.0f;
    const float popH   = 48.0f;
    const float popX   = m_hudStatusRect.left;
    const float popY   = m_hudStatusRect.top - popH - 4.0f;

    D2D1_RECT_F popRect = D2D1::RectF(popX, popY, popX + popW, popY + popH);

    // Background
    ID2D1SolidColorBrush* bgBrush = nullptr;
    m_renderTarget->CreateSolidColorBrush(
        D2D1::ColorF(0.04f, 0.09f, 0.15f, 0.96f), &bgBrush);
    if (bgBrush) {
        m_renderTarget->FillRectangle(popRect, bgBrush);
        bgBrush->Release();
    }

    // Border
    if (m_accentBrush)
        m_renderTarget->DrawRectangle(popRect, m_accentBrush, 1.0f);

    // Title label
    if (m_barFont && m_dimBrush) {
        D2D1_RECT_F titleR = D2D1::RectF(popX+6, popY+4, popX+popW-6, popY+18);
        m_barFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        m_renderTarget->DrawText(L"ROI PRESETS", 11, m_barFont, titleR, m_dimBrush);
    }

    // Reset button
    const float btnX = popX + 6.0f;
    const float btnY = popY + 20.0f;
    const float btnW = popW - 12.0f;
    const float btnH = 22.0f;
    m_btnResetMax = D2D1::RectF(btnX, btnY, btnX + btnW, btnY + btnH);

    // Button highlight background
    if (m_barHiBrush)
        m_renderTarget->FillRectangle(m_btnResetMax, m_barHiBrush);

    // Button border
    if (m_accentBrush)
        m_renderTarget->DrawRectangle(m_btnResetMax, m_accentBrush, 1.0f);

    // Button label
    if (m_barFont && m_accentBrush) {
        m_barFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        wchar_t lbl[48];
        const int n = swprintf(lbl, 48, L"RESET  %d \u00d7 %d", m_maxSensorW, m_maxSensorH);
        m_renderTarget->DrawText(lbl, (UINT32)(n > 0 ? n : 0),
            m_barFont, m_btnResetMax, m_accentBrush);
    }
}

// ── Side panels ───────────────────────────────────────────────────
// Histogram left, focus and temperature right (one panel since 174.10).
// The history below is how they came to sit where they do.
//
// Centred rather than cornered because every corner is already taken:
// the caption and zoom hint sit top-left and top-right, the quality
// graph and the ADC readout bottom-left and bottom-right. The middle
// of each edge is the only part of the frame nothing else claims, and
// on a planetary target it is empty sky.

void PreviewRenderer::FillPanelBg(float x, float y, float w, float h) {
    if (!m_panelBgBrush) return;
    m_renderTarget->FillRectangle(D2D1::RectF(x, y, x + w, y + h), m_panelBgBrush);
    if (m_dimBrush)
        m_renderTarget->DrawRectangle(D2D1::RectF(x, y, x + w, y + h), m_dimBrush, 0.5f);
}

void PreviewRenderer::DrawSidePanels(const raduk::core::AnalysisResult& analysis,
                                     bool analysisValid,
                                     int previewX, int previewWidth,
                                     int windowHeight, int statusBarHeight) {
    // 207.0: reset before the early returns, so a panel hidden with U never
    // leaves the strip thinking it still shows the readings (or a tip on it).
    m_histRect = m_tempRect = D2D1::RectF(0, 0, 0, 0);   // 181.3b: none until drawn
    m_carryFocus = m_carryTemps = false;                  // 207.0: none until drawn
    if (!m_renderTarget || !m_hudFont) return;
    if (!m_showOverlays) return;

    const float px = (float)previewX;
    const float pw = (float)previewWidth;
    const float ph = (float)(windowHeight - statusBarHeight);

    // Phase 207.0: docked. The instruments have the band or column the
    // image could not use, so none of them is drawn over it. The ADC box,
    // when there is a corrector, keeps its corner, and the telemetry gives
    // way to it.
    if (m_layout.mode != raduk::core::viewlayout::Mode::Overlay) {
        namespace vl = raduk::core::viewlayout;
        const vl::Box& hb = m_layout.hist;
        if (!hb.Empty()) {
            DrawHistogramPanel(analysis, analysisValid, px + hb.x, hb.y, hb.w, hb.h);
            m_histRect = D2D1::RectF(px + hb.x, hb.y, px + hb.R(), hb.B());
        }
        vl::Box tb = m_layout.tele;
        const bool adcUp = m_showADC && m_mountAltDeg > 0.0 && raduk::core::RigConfig::Get().adcFitted;
        if (adcUp) {
            if (m_layout.mode == vl::Mode::DockBottom) tb.w -= 114.0f + 14.0f + vl::kGap;
            else tb.h -= 56.0f + 14.0f + 30.0f + vl::kGap;
        }
        if (!tb.Empty())
            DrawTelemetryPanel(px + tb.R(), tb.B(), tb.w, tb.y, /*grow*/ true);
        return;
    }

    const float PANEL_W = 268.0f;
    const float HIST_H  = 104.0f;
    const float TEMP_H  = 116.0f;
    const float MARGIN  = 12.0f;
    const float BOTTOM_PAD = 108.0f;  // clearance above the sharpness graph / ADC box
    const float TOP_LIMIT  = 100.0f;  // never ride up into the caption

    // Give up rather than overprint the image when there is no room to
    // either side -- at a small window or a heavy zoom the two panels
    // would meet in the middle and cover the target itself.
    if (pw < PANEL_W * 2.0f + MARGIN * 4.0f + 160.0f) return;
    if (ph < TEMP_H + BOTTOM_PAD + TOP_LIMIT) return;

    // Both panels sit low and share a bottom edge, rather than being
    // vertically centred as they were through v1.2.5.
    //
    // Centred put them level with the target. A planet is centred too
    // -- that is what the reticle is for -- so at any real zoom the
    // panels were the two things closest to the thing being judged, one
    // either side of it. Low and bottom-aligned keeps the whole middle
    // band of the image clear, and reads as one row of instruments
    // instead of two floating boxes.
    //
    // BOTTOM_PAD clears what already lives along the bottom: the
    // sharpness graph starts at ph-80 on the left and the ADC box at
    // ph-100 on the right, so ph-108 is below neither.
    const float bottom = ph - BOTTOM_PAD;
    float histY = bottom - HIST_H;

    // At an unusually short window, lowering them would push the panels
    // up into the caption instead. Stop at TOP_LIMIT and let them sit
    // higher rather than overprint it.
    if (histY < TOP_LIMIT) histY = TOP_LIMIT;

    DrawHistogramPanel(analysis, analysisValid,
                       px + MARGIN, histY, PANEL_W, HIST_H);
    m_histRect = D2D1::RectF(px + MARGIN, histY, px + MARGIN + PANEL_W, histY + HIST_H);

    // Phase 174.10: the right-hand panel is the focus figures and every
    // temperature, humidity and cloud line in one readout, and the owner
    // gave it the whole lower-right corner (2026-12-15). So it reaches
    // down to just above the LIVE line when the ADC box is not there
    // (ph-24; the sharpness graph is on the left), and left as far as
    // keeps a clear middle beside the histogram, up to 520 wide. It grows
    // upward with what it has to show, but no higher than the LIVE,
    // DETAIL and SEEING labels at the top right (they end at y=200),
    // unless the window is too short for even its temperature lane.
    const bool adcBox = m_showADC && m_mountAltDeg > 0.0 && raduk::core::RigConfig::Get().adcFitted;
    const float rBottom = adcBox ? bottom : ph - 32.0f;
    const float rW = (std::min)(520.0f, (std::max)(PANEL_W, pw - PANEL_W - MARGIN * 4.0f - 160.0f));
    float rTop = 208.0f;
    if (rBottom - rTop < TEMP_H) rTop = TOP_LIMIT;
    DrawTelemetryPanel(px + pw - MARGIN, rBottom, rW, rTop);
}

void PreviewRenderer::DrawHistogramPanel(const raduk::core::AnalysisResult& a,
                                         bool valid,
                                         float x, float y, float w, float h) {
    FillPanelBg(x, y, w, h);

    // The drawing itself lives in HistogramDraw.h, shared with the
    // stand-alone histogram window. It used to be inline here, and the
    // parts worth not duplicating are the parts that took the longest to
    // get right: the log scale, the skipped sub-pixel bins, the clip
    // colouring. ROWH 24 reproduces exactly what this overlay drew
    // before the extraction.
    // The overlay's original numbers, passed explicitly so the
      // extraction cannot change how it looks.
    const float ROWH = 24.0f, LABW = 12.0f, PCTW = 44.0f;

    histogram::Brushes br;
    br.r     = m_histRBrush;
    br.g     = m_histGBrush;
    br.b     = m_histBBrush;
    br.bed   = m_panelBgBrush;
    br.mean  = m_textBrush;
    br.dim   = m_dimBrush;
    br.amber = m_amberBrush;
    br.red   = m_redBrush;
    br.green = m_greenBrush;

    // Phase 172 finding 3: the focus verdict, so SEEING says when focus is off.
    const int fs = m_focusFigure.show ? m_focusFigure.state : 0;
    histogram::Draw(m_renderTarget, m_hudFont, br, a, valid,
                    x, y, w, h, ROWH, LABW, PCTW,
                    (fs >= 0 && fs <= 4) ? (raduk::core::FocusState)fs : raduk::core::FocusState::NoReference);
}

// ── Phase 174.10: the focus figures and the temperature chart, one readout ──
//
// The owner, 2026-12-15, with screenshots of the top-left focus figures and
// the small CAM/FOC chart: "combine these two UI elements into one readout in
// the lower right. Use the design from the lower right with the different
// colors for the different lines. Use the graphing. Bring in all of the
// telemetry that was added in." And the whole lower-right corner, the empty
// sky beside and below the old chart, is the panel's to use.
//
// core/FocusHud.h builds it (BuildPanel, PanelLines) from the Focus and
// temperature window's own history; this lays it out and draws it. Widths
// are measured here when the data changes, not every frame.
void PreviewRenderer::SetFocusHud(raduk::core::focushud::Readout r) {
    m_focusHud = std::move(r);
    PanelWidths pw;
    auto widthOf = [&](const std::wstring& t) -> float {
        if (t.empty()) return 0.0f;
        if (!m_dwriteFactory || !m_hudFont) return 4000.0f;
        IDWriteTextLayout* lay = nullptr;
        if (FAILED(m_dwriteFactory->CreateTextLayout(t.c_str(), (UINT32)t.size(), m_hudFont,
                                                     4000.0f, 18.0f, &lay)) || !lay)
            return 4000.0f;
        DWRITE_TEXT_METRICS tm{};
        lay->GetMetrics(&tm);
        lay->Release();
        return tm.widthIncludingTrailingWhitespace;
    };
    const auto& p = m_focusHud.panel;
    for (const auto& l : p.lines) pw.lines.push_back({ widthOf(l.text), widthOf(l.shortText) });
    const raduk::core::focushud::Lane* lanes[3] = { &p.focus, &p.temp, &p.air };
    for (int i = 0; i < 3; ++i) {
        for (const auto& s : lanes[i]->series)
            pw.keys[i].push_back({ widthOf(s.key + L" " + s.now), widthOf(s.key) });
        pw.range[i] = widthOf(lanes[i]->range);
    }
    // 207.0: the clock under the lanes replaced "last 25 min"; one label's
    // width, in its smaller font, spaces the ticks.
    if (m_dwriteFactory && m_barFont) {
        IDWriteTextLayout* lay = nullptr;
        if (SUCCEEDED(m_dwriteFactory->CreateTextLayout(L"00:00", 5, m_barFont, 400.0f, 18.0f, &lay)) && lay) {
            DWRITE_TEXT_METRICS tm{};
            lay->GetMetrics(&tm);
            lay->Release();
            pw.clock = tm.widthIncludingTrailingWhitespace;
        }
    }
    m_panelW = std::move(pw);
}

namespace {
// A line between two points, drawn in dashes or dots by walking it, so the
// pattern carries on across the many short segments a trace is made of
// (a stroke style restarts on every segment, which on a two-pixel segment
// draws as solid).
struct Dasher {
    float on = 0, off = 0, phase = 0;   // on == 0: solid
    void Line(ID2D1RenderTarget* rt, D2D1_POINT_2F a, D2D1_POINT_2F b,
              ID2D1Brush* br, float width) {
        if (on <= 0.0f) { rt->DrawLine(a, b, br, width); return; }
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len <= 0.0f) return;
        const float period = on + off;
        float t = 0.0f;
        while (t < len) {
            const float inPeriod = std::fmod(phase + t, period);
            const bool drawing = inPeriod < on;
            const float step = (std::min)(len - t, drawing ? on - inPeriod : period - inPeriod);
            if (drawing) {
                const float f0 = t / len, f1 = (t + step) / len;
                rt->DrawLine(D2D1::Point2F(a.x + dx * f0, a.y + dy * f0),
                             D2D1::Point2F(a.x + dx * f1, a.y + dy * f1), br, width);
            }
            t += (std::max)(step, 0.01f);
        }
        phase = std::fmod(phase + len, period);
    }
};
}  // namespace

void PreviewRenderer::DrawTelemetryPanel(float right, float bottom, float w, float topLimit, bool grow) {
    namespace fh = raduk::core::focushud;
    if (!m_renderTarget || !m_hudFont) return;
    const fh::Panel& p = m_focusHud.panel;
    const float PAD = 8.0f, ROW = 18.0f, KEYROW = 20.0f, GAP = 6.0f;
    // 207.0b: the words' rows a little taller in a dock, and a full gap
    // before the first plot: the owner saw the Mirror line's foot cut by
    // the plot's frame.
    const float TROW = grow ? 20.0f : ROW;
    const float FIRSTGAP = grow ? GAP + 2.0f : GAP * 0.5f;
    const float x = right - w;
    const float lw = w - 2.0f * PAD;

    // Nothing collected yet: say so, in the old chart's place and size.
    if (!p.Any()) {
        const float h = ROW + 2.0f * PAD, bw = (std::min)(w, 268.0f);
        const float by = grow ? topLimit : bottom - h;   // 207.0: a dock reads from the top
        FillPanelBg(grow ? x : right - bw, by, bw, h);
        if (m_dimBrush) {
            m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            const float bx = grow ? x : right - bw;
            m_renderTarget->DrawText(L"TEMP  collecting...", 19, m_hudFont,
                                     D2D1::RectF(bx + PAD, by + PAD, bx + bw - PAD, by + h - PAD),
                                     m_dimBrush);
        }
        m_tempRect = D2D1::RectF(grow ? x : right - bw, by, (grow ? x : right - bw) + bw, by + h);
        return;
    }

    // Phase 207.0: a wide panel (a dock below the image) puts each lane's
    // key in a column at its right, two readings to a row, instead of a row
    // under it: the 20 a lane saved goes to the plots, and the plots keep
    // their full width for the time axis. Narrow, the keys stay under.
    const bool sideKeys = lw >= 640.0f;
    const float KEYCOL = sideKeys ? 264.0f : 0.0f;          // the key column, with its gap (207.0b: FOCUS 153948 fits)
    const float plotW = lw - KEYCOL;
    const float laneKeyRow = sideKeys ? 0.0f : KEYROW;
    // The clock under the lanes (207.0), in the frame bar's smaller font.
    const bool haveAxis = p.t1Ms > p.t0Ms && m_barFont;
    const float AXIS = haveAxis ? 16.0f : 0.0f;

    // What there is, in the order it is dropped when the corner is short:
    // the AIR lane first, then the text lines from the bottom up, then the
    // FOCUS lane. The TEMP lane, the old chart, goes last.
    struct LaneSlot { const fh::Lane* lane; int idx; float plotH; float minH; bool on; };
    LaneSlot lanes[3] = {
        { &p.focus, 0, 56.0f, sideKeys ? 36.0f : 56.0f, p.focus.Valid() },
        { &p.temp,  1, 64.0f, sideKeys ? 50.0f : 30.0f, p.temp.Valid()  },
        { &p.air,   2, 40.0f, sideKeys ? 34.0f : 40.0f, p.air.Valid()   },
    };
    size_t nLines = (m_panelW.lines.size() == p.lines.size()) ? p.lines.size() : 0;
    // 207.0: the text lines flow along a row when they fit side by side, as
    // they do across a dock; otherwise one to a row as before.
    const float FLOWGAP = 28.0f;
    auto lineRows = [&](size_t n) -> int {
        if (n == 0) return 0;
        int rows = 1; float used = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            const float tw = m_panelW.lines[i].first <= lw ? m_panelW.lines[i].first
                                                           : (std::min)(lw, m_panelW.lines[i].second);
            if (used > 0.0f && used + FLOWGAP + tw > lw) { ++rows; used = tw; }
            else used += (used > 0.0f ? FLOWGAP : 0.0f) + tw;
        }
        return rows;
    };
    auto height = [&]() -> float {
        float h = 2.0f * PAD + (float)lineRows(nLines) * TROW;
        bool any = false;
        for (const auto& l : lanes)
            if (l.on) { h += (any ? GAP : (nLines ? FIRSTGAP : 0.0f)) + l.plotH + laneKeyRow; any = true; }
        if (any) h += AXIS;
        return h;
    };
    const float avail = bottom - topLimit;
    if (sideKeys) {
        // Shrink the plots toward their least before dropping anything.
        for (auto& l : lanes) if (l.on && height() > avail) l.plotH = (std::max)(l.minH, l.plotH - (height() - avail));
    }
    if (lanes[2].on && height() > avail) lanes[2].on = false;
    while (nLines > 0 && height() > avail) --nLines;
    if (lanes[0].on && height() > avail) lanes[0].on = false;
    if (lanes[1].on && height() > avail) lanes[1].plotH = (std::max)(30.0f, lanes[1].plotH - (height() - avail));
    if (height() > avail) return;
    // 207.0: in a dock the plots take the spare height, shared by each
    // lane's own size, up to three times it.
    if (grow) {
        float base = 0.0f;
        for (const auto& l : lanes) if (l.on) base += l.plotH;
        const float spare = avail - height();
        if (base > 0.0f && spare > 0.0f) {
            const float k = (std::min)(3.0f, 1.0f + spare / base);
            for (auto& l : lanes) if (l.on) l.plotH *= k;
        }
    }

    const float h = grow ? avail : height();
    const float y0 = grow ? topLimit : bottom - h;
    FillPanelBg(x, y0, w, h);
    m_tempRect = D2D1::RectF(x, y0, right, y0 + h);

    ID2D1SolidColorBrush* dim = m_dimBrush ? m_dimBrush : m_textBrush;
    float y = y0 + PAD;
    const float lx = x + PAD;

    // The text lines, each in its tone; the short form when the long one
    // does not fit. 207.0: along one row while they fit.
    m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    {
        float cx = lx;
        for (size_t i = 0; i < nLines; ++i) {
            const fh::Line& l = p.lines[i];
            ID2D1SolidColorBrush* br = m_textBrush;
            switch (l.tone) {
                case fh::Tone::Accent: br = m_accentBrush; break;
                case fh::Tone::Warn:   br = m_amberBrush;  break;
                case fh::Tone::Dim:    br = m_dimBrush;    break;
                default: break;
            }
            if (!br) br = m_textBrush;
            const bool full = m_panelW.lines[i].first <= lw;
            const std::wstring& t = full ? l.text : l.shortText;
            const float tw = (std::min)(lw, full ? m_panelW.lines[i].first : m_panelW.lines[i].second);
            if (cx > lx && cx + tw > lx + lw) { cx = lx; y += TROW; }
            m_renderTarget->DrawText(t.c_str(), (UINT32)t.size(), m_hudFont,
                                     D2D1::RectF(cx, y, lx + lw, y + TROW), br, D2D1_DRAW_TEXT_OPTIONS_CLIP);
            cx += tw + FLOWGAP;
        }
        if (nLines) y += TROW;
    }

    // The clock's ticks, once for every lane (207.0). Local time, from the
    // offset at the axis's newest end.
    std::vector<fh::Tick> ticks;
    if (haveAxis) {
        const std::time_t tt = (std::time_t)(p.t1Ms / 1000);
        std::tm lt{};
        localtime_s(&lt, &tt);
        const int offMin = (int)((_mkgmtime(&lt) - tt) / 60);   // east of UTC
        const float labelW = (m_panelW.clock > 0.0f ? m_panelW.clock : 40.0f) + 26.0f;
        ticks = fh::TimeTicks(p.t0Ms, p.t1Ms, offMin, (std::max)(1, (int)(plotW / labelW)));
    }

    // The lanes: a framed plot over a key row, the old chart's design.
    bool first = true;
    float plotsTop = 0.0f, plotsBottom = 0.0f;
    for (const auto& slot : lanes) {
        if (!slot.on) continue;
        y += first ? (nLines ? FIRSTGAP : 0.0f) : GAP;
        if (first) plotsTop = y;
        first = false;
        const fh::Lane& lane = *slot.lane;
        const float py = y, ph = slot.plotH;
        m_renderTarget->DrawRectangle(D2D1::RectF(lx, py, lx + plotW, py + ph), dim, 0.5f);
        auto X = [&](float f) { return lx + f * plotW; };
        auto Y = [&](float f) { return py + ph - 2.0f - f * (ph - 4.0f); };

        // 207.0: a faint line at each clock tick, through every lane.
        if (m_seriesBrush) {
            m_seriesBrush->SetColor(Theme::NVf(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.07f)));
            for (const auto& t : ticks)
                m_renderTarget->DrawLine(D2D1::Point2F(X(t.x), py + 1.0f), D2D1::Point2F(X(t.x), py + ph - 1.0f),
                                         m_seriesBrush, 1.0f);
        }

        // The marks first, so the lines read over them: AF in the signal
        // colour, a run not trusted in amber, a keeper move dim.
        for (const auto& m : p.marks) {
            ID2D1SolidColorBrush* mb = m.tone == fh::MarkTone::AfGood ? m_accentBrush
                                     : m.tone == fh::MarkTone::AfPoor ? m_amberBrush : m_dimBrush;
            if (!mb) mb = dim;
            m_renderTarget->DrawLine(D2D1::Point2F(X(m.x), py + 1.0f), D2D1::Point2F(X(m.x), py + ph - 1.0f), mb, 1.0f);
        }

        // Back to front, so the first key's line is on top.
        for (size_t si = lane.series.size(); si-- > 0;) {
            const fh::Series& s = lane.series[si];
            if (!m_seriesBrush) break;
            const D2D1_COLOR_F c = Theme::NVf(D2D1::ColorF(((s.rgb >> 16) & 0xFF) / 255.0f,
                                                           ((s.rgb >> 8) & 0xFF) / 255.0f,
                                                           (s.rgb & 0xFF) / 255.0f, 0.95f));
            m_seriesBrush->SetColor(c);
            Dasher d;
            if (s.stroke == fh::Stroke::Dash) { d.on = 6.0f; d.off = 4.0f; }
            if (s.stroke == fh::Stroke::Dot)  { d.on = 2.0f; d.off = 3.0f; }
            bool have = false;
            D2D1_POINT_2F prev = {};
            for (size_t i = 0; i < s.y.size() && i < p.x.size(); ++i) {
                if (!std::isfinite(s.y[i])) { have = false; continue; }
                const D2D1_POINT_2F pt = D2D1::Point2F(X(p.x[i]), Y(s.y[i]));
                if (have) d.Line(m_renderTarget, prev, pt, m_seriesBrush, s.width);
                prev = pt; have = true;
            }
            // 207.0: where each line is now, a dot at its end.
            if (have) m_renderTarget->FillEllipse(D2D1::Ellipse(prev, 2.6f, 2.6f), m_seriesBrush);
        }

        // The key: the range dim, and each line's key and reading in that
        // line's own colour. Under the plot: the range at the left, the
        // keys at the right, without the readings if they do not fit,
        // without the range after that. Beside it (207.0): the range on the
        // first row of the column, the keys two to a row under it.
        const auto& kw = m_panelW.keys[slot.idx];
        bool shownNow = false;
        if (kw.size() == lane.series.size() && sideKeys) {
            const float kx0 = lx + plotW + 12.0f, colW = (KEYCOL - 12.0f) / 2.0f;
            const float KR = 16.0f;
            const int rows = 1 + (int)((lane.series.size() + 1) / 2);
            const float ky0 = py + (std::max)(0.0f, (ph - rows * KR) * 0.5f);
            // 207.0b: the lane's name heads its range here, beside the plot,
            // not in the plot's corner where a new night's lines start (the
            // owner's screenshot: "TEMP" over the traces). The FOCUS lane's
            // first key already says FOCUS.
            const std::wstring head = (lane.name != L"FOCUS" && !lane.name.empty())
                                    ? lane.name + L"  " + lane.range : lane.range;
            if (!head.empty())
                m_renderTarget->DrawText(head.c_str(), (UINT32)head.size(), m_hudFont,
                                         D2D1::RectF(kx0, ky0, kx0 + KEYCOL, ky0 + ROW), dim, D2D1_DRAW_TEXT_OPTIONS_CLIP);
            shownNow = true;
            for (size_t i = 0; i < lane.series.size(); ++i) {
                const fh::Series& s = lane.series[i];
                const bool withNow = kw[i].first <= colW - 6.0f;
                if (!withNow) shownNow = false;
                const std::wstring t = withNow ? s.key + L" " + s.now : s.key;
                const float kx = kx0 + (float)(i % 2) * colW, ky = ky0 + KR * (float)(1 + i / 2);
                if (ky + KR > py + ph + 2.0f) { shownNow = false; continue; }
                if (m_seriesBrush) {
                    m_seriesBrush->SetColor(Theme::NVf(D2D1::ColorF(((s.rgb >> 16) & 0xFF) / 255.0f,
                                                                    ((s.rgb >> 8) & 0xFF) / 255.0f,
                                                                    (s.rgb & 0xFF) / 255.0f, 1.0f)));
                    m_renderTarget->DrawText(t.c_str(), (UINT32)t.size(), m_hudFont,
                                             D2D1::RectF(kx, ky, kx + colW, ky + ROW), m_seriesBrush,
                                             D2D1_DRAW_TEXT_OPTIONS_CLIP);
                }
            }
        } else if (kw.size() == lane.series.size()) {
            const float ky = py + ph + 1.0f;
            const float SEP = 14.0f;
            auto total = [&](bool withNow) {
                float t = 0.0f;
                for (size_t i = 0; i < kw.size(); ++i) t += (withNow ? kw[i].first : kw[i].second) + (i ? SEP : 0.0f);
                return t;
            };
            const float rangeW = m_panelW.range[slot.idx];
            bool withNow = true, withRange = rangeW > 0.0f;
            if (total(true) + (withRange ? rangeW + SEP : 0.0f) > lw) withNow = false;
            if (total(withNow) + (withRange ? rangeW + SEP : 0.0f) > lw) withRange = false;
            shownNow = withNow;
            if (withRange) {
                m_renderTarget->DrawText(lane.range.c_str(), (UINT32)lane.range.size(), m_hudFont,
                                         D2D1::RectF(lx, ky, lx + rangeW + 4.0f, ky + ROW), dim);
            }
            float kx = lx + lw - total(withNow);
            for (size_t i = 0; i < lane.series.size(); ++i) {
                const fh::Series& s = lane.series[i];
                const std::wstring t = withNow ? s.key + L" " + s.now : s.key;
                const float tw = withNow ? kw[i].first : kw[i].second;
                if (m_seriesBrush) {
                    m_seriesBrush->SetColor(Theme::NVf(D2D1::ColorF(((s.rgb >> 16) & 0xFF) / 255.0f,
                                                                    ((s.rgb >> 8) & 0xFF) / 255.0f,
                                                                    (s.rgb & 0xFF) / 255.0f, 1.0f)));
                    m_renderTarget->DrawText(t.c_str(), (UINT32)t.size(), m_hudFont,
                                             D2D1::RectF(kx, ky, kx + tw + 4.0f, ky + ROW), m_seriesBrush,
                                             D2D1_DRAW_TEXT_OPTIONS_CLIP);
                }
                kx += tw + SEP;
            }
        }
        // 207.0: the status strip leaves out what this panel showed with its
        // reading: the focuser's position (FOCUS lane), and the camera and
        // focuser temperatures (TEMP lane).
        if (shownNow) {
            for (const auto& s : lane.series) {
                if (slot.idx == 0 && s.key == L"FOCUS") m_carryFocus = true;
            }
            if (slot.idx == 1) {
                bool foc = false, cam = false;
                for (const auto& s : lane.series) { foc |= s.key == L"FOC"; cam |= s.key == L"CAM"; }
                // Both, or the one the strip would show: CAM always, FOC with a focuser.
                m_carryTemps = cam && (foc || !p.focus.Valid());
            }
        }
        plotsBottom = py + ph;
        y = py + ph + laneKeyRow;
    }

    // 207.0: the clock under the lanes. Each tick's time centred under its
    // line, none so near the right end that it meets "now".
    if (haveAxis && plotsBottom > plotsTop) {
        const float ay = sideKeys ? plotsBottom + 1.0f : y + 1.0f;
        m_barFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        const float half = (m_panelW.clock > 0.0f ? m_panelW.clock : 40.0f) * 0.5f + 2.0f;
        for (const auto& t : ticks) {
            const float tx = lx + t.x * plotW;
            if (tx + half > lx + plotW - 34.0f || tx - half < lx) continue;
            m_renderTarget->DrawLine(D2D1::Point2F(tx, ay - 1.0f), D2D1::Point2F(tx, ay + 3.0f), dim, 1.0f);
            m_renderTarget->DrawText(t.label.c_str(), (UINT32)t.label.size(), m_barFont,
                                     D2D1::RectF(tx - half, ay + 1.0f, tx + half, ay + AXIS), dim);
        }
        m_barFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        ID2D1SolidColorBrush* nowBr = m_accentBrush ? m_accentBrush : dim;
        m_renderTarget->DrawText(L"now", 3, m_barFont,
                                 D2D1::RectF(lx + plotW - 60.0f, ay + 1.0f, lx + plotW, ay + AXIS), nowBr);
        m_barFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    }
}

// ── Phase 207.0c: the view's states and readouts, each in its home ──────
//
// The owner, 2026-12-19: "be intent driven with the redesign. We have lots of
// other features that overlap into the UI. Clip. Ghost. the Reticle." The
// contract is docs/View-Layout-Contract.md. Here:
//
//   - a view state with a button of its own (RETICLE, GHOST, CLIP's on/off,
//     COLOR) is said by the button's lit state, so no text repeats it;
//   - every other view state (zoom, the clipped share, night vision, one
//     channel, RGB ALIGN, a stretch, a display FX) is a chip in the tool row,
//     right of the view buttons, right-aligned to the image area;
//   - the measurements (SEEING, DETAIL, LIVE/STACK) are the band's info lines
//     under FRAMES, or, with no band, a column at the right under the tool row.
//
// Widths are measured (and cached), never guessed, so the report can say
// whether everything fit; a chip that does not fit at its full form takes
// its short form, and only then is one left out, which the report names.
float PreviewRenderer::TextW(IDWriteTextFormat* f, const std::wstring& t) {
    if (t.empty() || !f) return 0.0f;
    std::wstring key = (f == m_barFont ? L"b|" : L"h|") + t;
    auto it = m_widthCache.find(key);
    if (it != m_widthCache.end()) return it->second;
    float w = (float)t.size() * (f == m_barFont ? 7.3f : 9.1f);
    if (m_dwriteFactory) {
        IDWriteTextLayout* lay = nullptr;
        if (SUCCEEDED(m_dwriteFactory->CreateTextLayout(t.c_str(), (UINT32)t.size(), f, 4000.0f, 20.0f, &lay)) && lay) {
            DWRITE_TEXT_METRICS tm{};
            lay->GetMetrics(&tm);
            lay->Release();
            w = tm.widthIncludingTrailingWhitespace;
        }
    }
    if (m_widthCache.size() > 512) m_widthCache.clear();
    m_widthCache.emplace(std::move(key), w);
    return w;
}

void PreviewRenderer::DrawViewReadouts(float px, float pw) {
    namespace vl = raduk::core::viewlayout;
    struct Item { std::wstring text, shortText; ID2D1SolidColorBrush* br; };
    std::vector<Item> chips, measures;
    wchar_t b[128];

    // The states, in the order they give way (the first is kept longest).
    swprintf(b, 128, L"ZOOM %s", ZoomLabel());
    chips.push_back({ b, ZoomLabel(), m_zoom == ZoomMode::Fit ? m_dimBrush : m_accentBrush });
    if (m_showClip && m_clipPct > 0.05f && m_redBrush) {
        swprintf(b, 128, L"CLIP %.1f%%", m_clipPct);
        const bool flash = (m_clipFlash / 8) % 2 == 0;
        chips.push_back({ b, b, flash ? m_redBrush : m_amberBrush });
    }
    if (m_nightVision && m_redBrush) chips.push_back({ L"NIGHT VISION", L"NIGHT", m_redBrush });
    if (m_channelMode != ChannelMode::All && m_accentBrush) chips.push_back({ ChannelLabel(), ChannelLabel(), m_accentBrush });
    if (m_rgbAlignEnabled && m_amberBrush) {
        swprintf(b, 128, L"RGB ALIGN %+d px", m_rgbAlignShift);
        std::wstring full = b;
        swprintf(b, 128, L"RGB %+d", m_rgbAlignShift);
        chips.push_back({ full, b, m_amberBrush });
    }
    // Phase 140.3: any stretch changes what the eye sees and nothing that is
    // recorded, and the view must say so.
    if (StretchActive() && m_amberBrush)
        chips.push_back({ m_stretchAuto ? L"DISPLAY STRETCHED (AUTO)" : L"DISPLAY STRETCHED",
                          m_stretchAuto ? L"STRETCH AUTO" : L"STRETCH", m_amberBrush });
    if (m_displayFX != DisplayFX::Normal && m_amberBrush) chips.push_back({ DisplayFXLabel(), DisplayFXLabel(), m_amberBrush });

    // The measurements.
    // Phase 204.2: an aircraft in or near the field, first so it is kept
    // longest; in the band, off the image, so it never covers the planet.
    if (!m_aircraftText.empty() && m_amberBrush && m_dimBrush)
        measures.push_back({ m_aircraftText, m_aircraftText, m_aircraftCrossing ? m_amberBrush : m_dimBrush });
    if (!m_seeingText.empty() && m_amberBrush)   // phase 188.1
        measures.push_back({ m_seeingText, m_seeingText, m_amberBrush });
    // Phase 225: the Red Spot's next transit; plain unless its fix is stale.
    if (!m_grsText.empty() && m_amberBrush && m_dimBrush)
        measures.push_back({ m_grsText, m_grsText, m_grsStale ? m_amberBrush : m_dimBrush });
    // Phase 74: the stacker's readout, gated on it having been fed (only the
    // Color debayer branch feeds it).
    if (m_fxN > 0 && m_amberBrush && m_debayerMode == DebayerMode::Color) {
        if (m_ql.Learning()) swprintf(b, 128, L"LIVE %.2f  learning...", m_qlLive);
        else swprintf(b, 128, L"LIVE %.2f  STACK %.2f  (%d)  %ls", m_qlLive, m_qlStack, m_fxFilled, SharpenLabel());
        measures.push_back({ b, b, m_amberBrush });
        // Phase 185.1: the finest period the stack holds, against the aperture.
        if (m_detail.valid && m_detail.finestPeriodArcsec > 0.0) {
            if (m_detail.opticalLimitArcsec > 0.0)
                swprintf(b, 128, L"DETAIL %.2f\"  limit %.2f\"", m_detail.finestPeriodArcsec, m_detail.opticalLimitArcsec);
            else
                swprintf(b, 128, L"DETAIL %.2f\"", m_detail.finestPeriodArcsec);
            measures.push_back({ b, b, m_amberBrush });
        }
    }

    // ── The chips, in the tool row ──
    const vl::Box& tr = m_layout.toolRow;
    IDWriteTextFormat* cf = m_hudFont;
    const float CG = 18.0f;   // between two chips
    const float avail = tr.w;
    auto total = [&](bool shortForms, size_t n) {
        float t = 0.0f;
        for (size_t i = 0; i < n; ++i) t += TextW(cf, shortForms ? chips[i].shortText : chips[i].text) + (i ? CG : 0.0f);
        return t;
    };
    size_t nChips = chips.size();
    bool shortForms = total(false, nChips) > avail;
    while (nChips > 0 && total(shortForms, nChips) > avail) --nChips;
    std::wstring chipReport;
    {
        float x = px + tr.R();
        cf->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        cf->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        for (size_t i = 0; i < nChips; ++i) {
            const std::wstring& t = shortForms ? chips[i].shortText : chips[i].text;
            const float w = TextW(cf, t);
            x -= w;
            if (chips[i].br)
                m_renderTarget->DrawText(t.c_str(), (UINT32)t.size(), cf,
                                         D2D1::RectF(x, tr.y + 7.0f, x + w + 2.0f, tr.y + 27.0f), chips[i].br);
            x -= CG;
        }
        cf->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    }
    swprintf(b, 128, L"%zu chips%s", chips.size(), shortForms ? L" (short)" : L"");
    chipReport = b;
    if (nChips < chips.size()) { swprintf(b, 128, L", %zu left out", chips.size() - nChips); chipReport += b; }

    // ── The measurements, in the band's info lines or down the right ──
    std::wstring measReport;
    size_t placed = 0;
    if (!m_layout.info.Empty()) {
        IDWriteTextFormat* mf = m_barFont ? m_barFont : m_hudFont;
        const vl::Box& ib = m_layout.info;
        const float RH = 16.0f, MG = 16.0f;
        const int rows = (std::max)(1, (int)(ib.h / RH));
        int row = 0; float x = px + ib.x;
        mf->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        mf->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        for (const auto& m : measures) {
            const float w = TextW(mf, m.text);
            if (x > px + ib.x && x + w > px + ib.R()) { ++row; x = px + ib.x; }
            if (row >= rows || w > ib.w) break;
            const float y = ib.y + row * RH;
            m_renderTarget->DrawText(m.text.c_str(), (UINT32)m.text.size(), mf,
                                     D2D1::RectF(x, y, x + w + 2.0f, y + RH), m.br);
            x += w + MG;
            ++placed;
        }
        mf->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    } else if (m_layout.mode == vl::Mode::Overlay) {
        // No band (a preview too small for one): down the right, under the
        // tool row, one a line, as the labels were.
        float y = m_layout.toolRow.B() + 4.0f;
        m_hudFont->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        for (const auto& m : measures) {
            m_renderTarget->DrawText(m.text.c_str(), (UINT32)m.text.size(), m_hudFont,
                                     D2D1::RectF(px, y, px + pw - 8.0f, y + 18.0f), m.br);
            y += 16.0f;
            ++placed;
        }
        m_hudFont->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
        m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    }
    swprintf(b, 128, L"%zu readouts", measures.size());
    measReport = b;
    if (placed < measures.size()) { swprintf(b, 128, L", %zu left out", measures.size() - placed); measReport += b; }
    const bool fits = nChips == chips.size() && placed == measures.size();
    m_readoutReport = chipReport + L", " + measReport + (fits ? L", fits" : L", DOES NOT FIT");
}

// ── Phase 47b: how old is the solution, and which way is which ──

raduk::sky::SolveAge PreviewRenderer::PlateAge() const {
    if (!m_plate.valid || m_plateAtMs == 0) return raduk::sky::SolveAge{};
    const unsigned long long now = GetTickCount64();
    // A tick counter that has gone backwards is a clock that cannot be
    // trusted to age anything, so the solution is treated as expired
    // rather than as brand new.
    if (now < m_plateAtMs) return raduk::sky::SolveAge{};
    return raduk::sky::AgeSolve((double)(now - m_plateAtMs) / 1000.0,
                                m_fieldRotRate);
}

raduk::sky::DirectionRose PreviewRenderer::BuildRose() const {
    raduk::sky::DirectionRose r;
    // The sky half needs a solve that is still worth believing. The jog
    // half does not: it was measured on this rig and nothing about the
    // passage of time makes a pulse push the image a different way.
    if (PlateAge().usable) raduk::sky::FillSkyRose(r, m_plate);
    if (m_hasJog) raduk::sky::FillJogRose(r, m_jogEx, m_jogEy, m_jogNx, m_jogNy);
    return r;
}

// A compass in the top-left, below the title and above anything the
// panels can reach: they stop at y=100 even on a short window, so this
// band is the one place on the image that is never contended.
//
// Two pairs of arrows, drawn in different colours because they answer
// different questions. North and east are where the sky is. The jog
// arrows are where a pulse pushes the IMAGE, which is the question
// somebody nudging the mount is actually asking, and is the pair that
// was measured rather than derived.
//
// When both are present they should disagree by half a turn, since
// driving the scope east slides the field west. If they do not, the
// solve's parity or the row-order assumption in PixelWCS.h is wrong,
// and the readout says so instead of quietly picking one.
void PreviewRenderer::DrawDirectionRose(float px, float pw, float ph) {
    if (!m_renderTarget || !m_hudFont) return;
    if (!m_roseOn) return;

    const raduk::sky::DirectionRose rose = BuildRose();
    const bool anySky = rose.skyNorth.valid || rose.skyEast.valid;
    const bool anyJog = rose.jogEast.valid  || rose.jogNorth.valid;
    if (!anySky && !anyJog) return;

    const float R    = 26.0f;            // arrow length
    const float BOX  = R * 2.0f + 22.0f;
    // 207.0c: an image-space mark, so in the image area's top-left corner,
    // under the tool row (the view buttons sat on it at 32).
    const float left = px + m_layout.area.x + 8.0f;
    const float top  = m_layout.toolRow.B() + 4.0f;
    // The title reserves the right 200px of this strip; the rose needs
    // its box clear of that. The warning beside it needs more, and is
    // gated on its own below rather than suppressing the whole rose.
    if (pw < BOX + 220.0f) return;
    if (ph < top + BOX + 20.0f) return;

    const float cx = left + BOX * 0.5f;
    const float cy = top  + BOX * 0.5f;

    auto arrow = [&](const raduk::sky::RoseArrow& a, const wchar_t* label,
                     ID2D1SolidColorBrush* br, float len) {
        if (!a.valid || !br) return;
        const D2D1_POINT_2F o = D2D1::Point2F(cx, cy);
        const D2D1_POINT_2F t = D2D1::Point2F(cx + a.dx * len, cy + a.dy * len);
        m_renderTarget->DrawLine(o, t, br, 1.4f);
        // Head: two short strokes back along the shaft, rotated by
        // about 25 degrees either side.
        const float hx = -a.dx * 7.0f, hy = -a.dy * 7.0f;
        const float c25 = 0.906f, s25 = 0.423f;
        m_renderTarget->DrawLine(t,
            D2D1::Point2F(t.x + hx * c25 - hy * s25, t.y + hx * s25 + hy * c25),
            br, 1.4f);
        m_renderTarget->DrawLine(t,
            D2D1::Point2F(t.x + hx * c25 + hy * s25, t.y - hx * s25 + hy * c25),
            br, 1.4f);
        // Label just past the head, centred on it.
        const float lx = cx + a.dx * (len + 10.0f);
        const float ly = cy + a.dy * (len + 10.0f);
        m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        m_renderTarget->DrawText(label, (UINT32)wcslen(label), m_hudFont,
            D2D1::RectF(lx - 16.0f, ly - 7.0f, lx + 16.0f, ly + 9.0f), br);
    };

    ID2D1SolidColorBrush* skyBr = m_amberBrush ? m_amberBrush : m_dimBrush;
    ID2D1SolidColorBrush* jogBr = m_greenBrush ? m_greenBrush : m_dimBrush;

    // The jog pair is drawn shorter so the two pairs stay readable
    // when they lie along the same axis, which is the usual case.
    arrow(rose.skyNorth, L"N", skyBr, R);
    arrow(rose.skyEast,  L"E", skyBr, R);
    arrow(rose.jogEast,  L"jE", jogBr, R * 0.62f);
    arrow(rose.jogNorth, L"jN", jogBr, R * 0.62f);

    // Say when the two halves contradict each other. 25 degrees is
    // well past any real calibration error and well short of the 90
    // and 180 that a parity or sign fault produces.
    //
    // Beside the rose rather than under it. Under it would be y=106 on
    // the band boundary, and the histogram panel bottoms out at y=100
    // on a short window, so the one warning in this feature would be
    // the one thing it overprints.
    const double disagree = raduk::sky::AgreementAngleDeg(rose);
    const bool roomForWarning = (pw >= BOX + 150.0f + 220.0f);
    if (disagree >= 25.0 && m_redBrush && roomForWarning) {
        wchar_t w[48];
        swprintf(w, 48, L"ROSE %.0f\u00b0 OFF", disagree);
        m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        m_renderTarget->DrawText(w, (UINT32)wcslen(w), m_hudFont,
            D2D1::RectF(left + BOX + 4.0f, cy - 8.0f,
                        left + BOX + 150.0f, cy + 9.0f),
            m_redBrush);
    }
    m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
}

void PreviewRenderer::DrawPixelReadout(float px, float pw, float ph) {
    if (!m_renderTarget || !m_hudFont) return;

    float sx = m_pixelHoverX;
    float sy = m_pixelHoverY;

    // Map screen pos → frame pixel (accounting for zoom/letterbox).
    // ScreenToFramePixel owns that mapping; the click-to-recentre path
    // asks it the same question.
    int fx = 0, fy = 0;
    if (!ScreenToFramePixel(sx, sy, fx, fy)) return;

    size_t idx = (size_t)fy * m_frameWidth + fx;
    uint8_t r = m_rgbBuffer[idx*3+0];
    uint8_t g = m_rgbBuffer[idx*3+1];
    uint8_t b = m_rgbBuffer[idx*3+2];

    // ── Small crosshair at hover position ────────────────────
    const float CH = 8.0f;
    ID2D1SolidColorBrush* xBrush = m_pixelLocked ? m_greenBrush : m_dimBrush;
    if (xBrush) {
        m_renderTarget->DrawLine(D2D1::Point2F(sx - CH, sy), D2D1::Point2F(sx + CH, sy),
                                 xBrush, 1.0f);
        m_renderTarget->DrawLine(D2D1::Point2F(sx, sy - CH), D2D1::Point2F(sx, sy + CH),
                                 xBrush, 1.0f);
    }

    // ── Tooltip box ───────────────────────────────────────────
    wchar_t line1[48], line2[32];
    swprintf(line1, 48, L"R:%3d  G:%3d  B:%3d", r, g, b);
    swprintf(line2, 32, L"[%d, %d]", fx, fy);

    // Phase 47b: the absolute question, when a solve can answer it.
    //
    // The pixel CENTRE is asked for, not its corner. ScreenToFramePixel
    // truncates to an integer index, which is the right answer for
    // reading a sample out of the buffer and half a pixel off for
    // asking where that sample is on the sky.
    wchar_t line3[64] = L"";
    wchar_t line4[48] = L"";
    const raduk::sky::SolveAge age = PlateAge();
    if (age.usable) {
        const raduk::sky::SkyPoint sp =
            raduk::sky::PixelToSky(m_plate, (double)fx + 0.5, (double)fy + 0.5);
        const std::string coord = raduk::sky::FormatPixelSky(sp);
        if (!coord.empty()) {
            MultiByteToWideChar(CP_UTF8, 0, coord.c_str(), -1, line3, 64);
            const std::string a = raduk::sky::FormatAge(age.ageSec);
            // The age is always shown, not only when stale. A reader
            // who can see "3s" never has to wonder whether the number
            // above it is from this frame or from before the last slew.
            std::string tag = "solve " + a;
            if (age.stale) tag += "  STALE";
            MultiByteToWideChar(CP_UTF8, 0, tag.c_str(), -1, line4, 48);
        }
    }
    const bool hasSky = (line3[0] != L'\0');

    const float TW = hasSky ? 218.0f : 130.0f;
    const float TH = hasSky ?  66.0f :  36.0f;
    const float TPAD = 4.0f;
    // Position tooltip: prefer right of cursor, flip left near edge
    float tx = sx + 10.0f;
    float ty = sy - TH - 4.0f;
    if (tx + TW > px + pw - 8) tx = sx - TW - 10.0f;
    // The coordinate line made this box 218px wide, which is wide
    // enough that flipping it left of the cursor can push it off the
    // left edge on a narrow preview. Flipping was already the fix for
    // the right edge; this is the other one.
    if (tx < px + 4.0f) tx = px + 4.0f;
    if (ty < 4.0f) ty = sy + 10.0f;
    if (ty + TH > ph - 4.0f) ty = ph - 4.0f - TH;
    if (ty < 4.0f) ty = 4.0f;

    // Background
    {
        ID2D1SolidColorBrush* bgBr = nullptr;
        m_renderTarget->CreateSolidColorBrush(
            D2D1::ColorF(0.02f, 0.06f, 0.12f, 0.88f), &bgBr);
        if (bgBr) {
            m_renderTarget->FillRectangle(
                D2D1::RectF(tx, ty, tx+TW, ty+TH), bgBr);
            bgBr->Release();
        }
    }
    // Border
    if (xBrush)
        m_renderTarget->DrawRectangle(
            D2D1::RectF(tx, ty, tx+TW, ty+TH), xBrush, 0.5f);

    // Text
    m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    ID2D1SolidColorBrush* txtBrush = m_pixelLocked ? m_greenBrush : m_amberBrush;
    if (!txtBrush) txtBrush = m_dimBrush;
    ID2D1SolidColorBrush* dimBrush = m_dimBrush ? m_dimBrush : txtBrush;
    if (txtBrush) {
        const float LH = 16.0f;
        float ly = ty + 2.0f;
        m_renderTarget->DrawText(line1, (UINT32)wcslen(line1), m_hudFont,
            D2D1::RectF(tx+TPAD, ly, tx+TW-TPAD, ly+LH), txtBrush);
        ly += LH;
        m_renderTarget->DrawText(line2, (UINT32)wcslen(line2), m_hudFont,
            D2D1::RectF(tx+TPAD, ly, tx+TW-TPAD, ly+LH), dimBrush);
        if (hasSky) {
            ly += LH;
            m_renderTarget->DrawText(line3, (UINT32)wcslen(line3), m_hudFont,
                D2D1::RectF(tx+TPAD, ly, tx+TW-TPAD, ly+LH), txtBrush);
            ly += LH;
            // Red when stale: the coordinate above is still drawn,
            // because a reader who knows it is old can still use it,
            // and hiding it would leave no way to tell a stale solve
            // from no solve at all.
            ID2D1SolidColorBrush* ageBr =
                (age.stale && m_redBrush) ? m_redBrush : dimBrush;
            m_renderTarget->DrawText(line4, (UINT32)wcslen(line4), m_hudFont,
                D2D1::RectF(tx+TPAD, ly, tx+TW-TPAD, ly+LH), ageBr);
        }
    }

    // Lock indicator
    if (m_pixelLocked && m_greenBrush) {
        D2D1_RECT_F lr = D2D1::RectF(px+pw-80, 90, px+pw-8, 104);
        m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
        m_renderTarget->DrawText(L"PIXEL LOCK", 10, m_hudFont, lr, m_greenBrush);
    }
}

// ── DrawQualityGraph ──────────────────────────────────────────
// Renders a rolling per-frame sharpness bar graph in the bottom-
// left of the preview, above the HUD status line.
//
// Layout: fixed-width strip, bars fill left-to-right oldest→newest.
// Bar height proportional to sharpnessPct (0-100).
// Color: green (sharp) → amber (ok) → red (soft) by value.
// "SHARP" label + peak value shown to the right of the bars.

void PreviewRenderer::DrawQualityGraph(float px, float pw, float ph) {
    if (!m_renderTarget) return;

    const float GRAPH_W   = 220.0f;  // total graph width
    const float GRAPH_H   = 48.0f;   // bar chart height
    const float MARGIN    = 10.0f;   // left margin from preview edge
    const float LABEL_W   = 84.0f;   // label area: "100% of AF" fits (2026-11-15)
    const float BAR_W     = 1.5f;
    const float GAP       = 0.5f;

    // Bottom-left, above the HUD status line.
    const float gx = px + MARGIN;
    const float gy = ph - 24.0f - GRAPH_H - 8.0f;

    // Semi-transparent backing.
    {
        ID2D1SolidColorBrush* bgBrush = nullptr;
        m_renderTarget->CreateSolidColorBrush(
            D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.45f), &bgBrush);
        if (bgBrush) {
            m_renderTarget->FillRectangle(
                D2D1::RectF(gx - 4, gy - 4,
                            gx + GRAPH_W + LABEL_W + 8, gy + GRAPH_H + 4),
                bgBrush);
            bgBrush->Release();
        }
    }

    // The ring buffer is flattened oldest-first for the shared painter,
    // which takes a plain span so the two callers can keep different
    // amounts of history.
    float flat[QUAL_HISTORY];
    const int n = m_qualCount;
    for (int i = 0; i < n; i++)
        flat[i] = m_qualHistory[(m_qualHead - n + i + QUAL_HISTORY) % QUAL_HISTORY];

    sharpness::Brushes br;
    br.green = m_greenBrush;
    br.amber = m_amberBrush;
    br.red   = m_redBrush;
    br.dim   = m_dimBrush;

    // No gridlines: across a 48px strip they would be noise.
    sharpness::Draw(m_renderTarget, m_hudFont, br, flat, n,
                    gx, gy, GRAPH_W + LABEL_W, GRAPH_H,
                    LABEL_W, BAR_W, GAP, /*gridlines*/ false,
                    m_starFigure, m_focusFigure);
}

// Phase 207.0: the same graph in a dock's box, on a panel like the
// histogram's rather than the translucent backing it needs over the image.
void PreviewRenderer::DrawQualityGraphAt(float gx, float gy, float w, float h) {
    if (!m_renderTarget || w <= 0.0f || h <= 0.0f) return;
    FillPanelBg(gx, gy, w, h);
    const float LABEL_W = 84.0f, BAR_W = 1.5f, GAP = 0.5f, PAD = 4.0f;
    float flat[QUAL_HISTORY];
    const int n = m_qualCount;
    for (int i = 0; i < n; i++)
        flat[i] = m_qualHistory[(m_qualHead - n + i + QUAL_HISTORY) % QUAL_HISTORY];
    sharpness::Brushes br;
    br.green = m_greenBrush;
    br.amber = m_amberBrush;
    br.red   = m_redBrush;
    br.dim   = m_dimBrush;
    // 207.0b: the labels in the frame bar's 12 px font when the box is
    // short of four 15 px rows (the star figure's HFD is the fourth), so
    // they stay inside it; the owner saw RUN AF run out of the box.
    IDWriteTextFormat* lf = (m_barFont && h - 2.0f * PAD < 4.0f * 15.0f * 1.3f) ? m_barFont : m_hudFont;
    sharpness::Draw(m_renderTarget, lf, br, flat, n,
                    gx + PAD, gy + PAD, w - 2.0f * PAD, h - 2.0f * PAD,
                    LABEL_W, BAR_W, GAP, /*gridlines*/ false,
                    m_starFigure, m_focusFigure);
}

void PreviewRenderer::SetDisplayFX(DisplayFX fx) {
    if (fx == m_displayFX) return;

    // Free existing stack buffers if switching away from stack mode
    auto isStack = [](DisplayFX f) {
        return f == DisplayFX::Stack3 || f == DisplayFX::Stack5 || f == DisplayFX::Stack10;
    };

    if (isStack(m_displayFX) && !isStack(fx)) {
        // Leaving stack mode — free all
        for (int i = 0; i < FX_STACK_MAX; i++) {
            delete[] m_fxFrames[i];
            m_fxFrames[i] = nullptr;
        }
        delete[] m_fxAccum;
        m_fxAccum  = nullptr;
        m_fxHead   = 0;
        m_fxFilled = 0;
        m_fxN      = 0;
    }

    m_displayFX = fx;

    // Phase 74: the stacker caches a reference position and a score
    // history; both belong to the mode being left. Cold start refills
    // in under a second, so resetting costs nothing.
    m_ql.Reset();
    m_fxStackBuf.clear();
    m_live.Configure(isStack(fx) ? ((fx == DisplayFX::Stack3) ? 3 : (fx == DisplayFX::Stack5) ? 5 : 10) : 10,
                     m_liveExponential, m_liveAlpha);
    m_live.Reset(0, 0);
    m_qlLive = m_qlStack = 0.0f; m_qlReason = "";
    m_detail = raduk::core::DetailResult{};   // phase 185.1

    if (isStack(fx) && m_frameWidth > 0 && m_frameHeight > 0) {
        m_fxN = (fx == DisplayFX::Stack3) ? 3 :
                (fx == DisplayFX::Stack5) ? 5 : 10;
        size_t frameBytes = (size_t)m_frameWidth * m_frameHeight * 3;
        size_t accumBytes = (size_t)m_frameWidth * m_frameHeight * 3 * sizeof(uint32_t);
        // Allocate history slots and clear accumulator
        // Phase 183.1b: the ring lives in m_live now. Slot 0 and the
        // accumulator stay allocated because the stack branch is gated on
        // them; the other slots are no longer used.
        if (!m_fxFrames[0]) {
            m_fxFrames[0] = new uint8_t[frameBytes]();
        }
        if (!m_fxAccum) {
            m_fxAccum = new uint32_t[m_frameWidth * m_frameHeight * 3]();
        } else {
            // Switching depth (3 -> 5 -> 10) REUSES the accumulator but
            // resets m_fxFilled below, so the old sums would be divided
            // by a small count and the display saturated white until the
            // ring refilled. Zero it with the ring.
            memset(m_fxAccum, 0,
                   (size_t)m_frameWidth * m_frameHeight * 3 * sizeof(uint32_t));
        }
        m_fxHead   = 0;
        m_fxFilled = 0;
    }

    printf("[FX] Mode: %ls\n", DisplayFXLabel());
}

// ── SaveSnapshotPNG ───────────────────────────────────────────
// Encodes the current m_rgbBuffer to PNG via WIC.
// m_rgbBuffer is RGB 24bpp; WIC needs a pixel format — we use
// GUID_WICPixelFormat24bppRGB which maps directly.

bool PreviewRenderer::SaveSnapshotPNG(const std::wstring& path) {
    if (!m_rgbBuffer || m_frameWidth <= 0 || m_frameHeight <= 0) {
        printf("[Snapshot] No frame data available\n");
        return false;
    }

    IWICImagingFactory* factory = nullptr;
    IWICStream*         stream  = nullptr;
    IWICBitmapEncoder*  encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    bool ok = false;

    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory));
    if (FAILED(hr)) { printf("[Snapshot] WIC factory failed: 0x%lx\n", hr); goto cleanup; }

    hr = factory->CreateStream(&stream);
    if (FAILED(hr)) goto cleanup;

    hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
    if (FAILED(hr)) { printf("[Snapshot] Cannot open file for write\n"); goto cleanup; }

    hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (FAILED(hr)) goto cleanup;

    hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    if (FAILED(hr)) goto cleanup;

    hr = encoder->CreateNewFrame(&frame, nullptr);
    if (FAILED(hr)) goto cleanup;

    hr = frame->Initialize(nullptr);
    if (FAILED(hr)) goto cleanup;

    hr = frame->SetSize((UINT)m_frameWidth, (UINT)m_frameHeight);
    if (FAILED(hr)) goto cleanup;

    {
        WICPixelFormatGUID fmt = GUID_WICPixelFormat24bppRGB;
        hr = frame->SetPixelFormat(&fmt);
        if (FAILED(hr)) goto cleanup;

        UINT stride = (UINT)m_frameWidth * 3;
        UINT bufSize = stride * (UINT)m_frameHeight;
        // Phase 129, found by a scenario screenshot: the PNG encoder does
        // not take 24bpp RGB, so SetPixelFormat hands back 24bpp BGR -- and
        // this wrote the RGB buffer anyway, so every snapshot had red and
        // blue swapped (Jupiter came out blue). The format it chose is
        // honoured now.
        std::vector<uint8_t> bgr;
        const uint8_t* src = m_rgbBuffer;
        if (IsEqualGUID(fmt, GUID_WICPixelFormat24bppBGR)) {
            bgr.assign(m_rgbBuffer, m_rgbBuffer + bufSize);
            for (size_t i = 0; i + 2 < bgr.size(); i += 3) std::swap(bgr[i], bgr[i + 2]);
            src = bgr.data();
        }
        hr = frame->WritePixels((UINT)m_frameHeight, stride, bufSize,
                                const_cast<BYTE*>(src));
        if (FAILED(hr)) { printf("[Snapshot] WritePixels failed: 0x%lx\n", hr); goto cleanup; }
    }

    hr = frame->Commit();
    if (FAILED(hr)) goto cleanup;

    hr = encoder->Commit();
    if (FAILED(hr)) goto cleanup;

    ok = true;
    printf("[Snapshot] Saved: %ls  (%dx%d)\n", path.c_str(), m_frameWidth, m_frameHeight);

cleanup:
    if (frame)   frame->Release();
    if (encoder) encoder->Release();
    if (stream)  stream->Release();
    if (factory) factory->Release();
    return ok;
}

// ── Phase 183.1b: SAVE the live stack ─────────────────────────
// Two files: a PNG of the stack as it is shown (sharpened, 8-bit, the
// preview's size) and a 16-bit FITS of the stack UNSHARPENED at the
// superpixel size, the one to process further. False with the reason.
bool PreviewRenderer::SaveLiveStack(const std::wstring& pngPath, const std::string& fitsPath,
                                    std::string& why) {
    namespace ls = raduk::core::livestack;
    const int fw = m_frameWidth, fh = m_frameHeight;
    if (m_live.Filled() <= 0 || m_fxStackBuf.size() != (size_t)fw * fh * 3) {
        why = "no live stack: press B until it reads STACK";
        return false;
    }
    std::vector<uint16_t> img16;
    ls::To16(m_live.Mean(), img16);
    const auto bytes = ls::RgbFits16(img16, m_live.Width(), m_live.Height(), m_live.Filled(),
                                     m_live.Exponential());
    FILE* f = fopen(fitsPath.c_str(), "wb");
    if (!f) { why = "cannot write " + fitsPath; return false; }
    const bool wrote = fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (fclose(f) != 0 || !wrote) { why = "writing " + fitsPath + " failed"; return false; }

    // The PNG through the snapshot's own encoder: it writes m_rgbBuffer,
    // so swap the stack in for the call and back out.
    uint8_t* saved = m_rgbBuffer;
    m_rgbBuffer = m_fxStackBuf.data();
    const bool png = SaveSnapshotPNG(pngPath);
    m_rgbBuffer = saved;
    if (!png) { why = "the PNG could not be written"; return false; }
    return true;
}

// ── DrawReticle ───────────────────────────────────────────────

void PreviewRenderer::DrawReticle(float cx, float cy, float rw, float rh) {
    if (!m_reticleBrush || rw < 10 || rh < 10) return;

    // Phase 45: offset and rotation. The offset is a FRACTION of the
    // frame so it survives a window resize; rotation goes through the
    // render target transform, which turns the shape about its own
    // centre rather than about the frame centre.
    cx += m_reticleDX * rw;
    cy += m_reticleDY * rh;
    D2D1_MATRIX_3X2_F saved = D2D1::Matrix3x2F::Identity();
    const bool rotated = (m_reticleRot != 0.0f) && ReticleRotatable();
    if (rotated) {
        m_renderTarget->GetTransform(&saved);
        m_renderTarget->SetTransform(
            D2D1::Matrix3x2F::Rotation(m_reticleRot, D2D1::Point2F(cx, cy))
            * saved);
    }
    // Put the transform back on every exit path, including the early
    // returns inside the shape cases.
    struct Restore {
        ID2D1RenderTarget* rt; D2D1_MATRIX_3X2_F m; bool on;
        ~Restore() { if (on) rt->SetTransform(m); }
    } restore{ m_renderTarget, saved, rotated };
    const float smaller = (rw < rh) ? rw : rh;
    const float gap  = smaller * 0.018f;
    const float base = smaller * 0.5f * m_reticleScale;
    const float left = cx-rw/2.0f, right = cx+rw/2.0f;
    const float top  = cy-rh/2.0f, bot   = cy+rh/2.0f;

    // Every shape keeps the centre dot. It is the only part that marks
    // the exact pixel, and it is what the planet gets nudged onto.
    auto centreDot = [&] {
        m_renderTarget->FillEllipse(
            D2D1::Ellipse(D2D1::Point2F(cx, cy), 2.5f, 2.5f), m_reticleBrush);
    };

    switch (m_reticleShape) {
    case ReticleShape::Circle:
        m_renderTarget->DrawEllipse(
            D2D1::Ellipse(D2D1::Point2F(cx, cy), base, base), m_reticleBrush, 1.5f);
        centreDot();
        break;

    case ReticleShape::Rings:
        // Three concentric rings for collimation: a defocused star
        // shows as a donut, and whether that donut sits centred in
        // these is the thing being judged.
        for (int i = 1; i <= 3; i++) {
            const float r = base * (float)i / 3.0f;
            m_renderTarget->DrawEllipse(
                D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), m_reticleBrush, 1.2f);
        }
        centreDot();
        break;

    case ReticleShape::Box: {
        // Corner brackets rather than a full rectangle, so the frame
        // edge does not hide the detail just inside it.
        const float h = base, t = base * 0.28f;
        const D2D1_POINT_2F c[4] = {
            { cx-h, cy-h }, { cx+h, cy-h }, { cx+h, cy+h }, { cx-h, cy+h }
        };
        const float sx[4] = {  1.0f, -1.0f, -1.0f,  1.0f };
        const float sy[4] = {  1.0f,  1.0f, -1.0f, -1.0f };
        for (int i = 0; i < 4; i++) {
            m_renderTarget->DrawLine(c[i],
                D2D1::Point2F(c[i].x + sx[i]*t, c[i].y), m_reticleBrush, 1.5f);
            m_renderTarget->DrawLine(c[i],
                D2D1::Point2F(c[i].x, c[i].y + sy[i]*t), m_reticleBrush, 1.5f);
        }
        centreDot();
        break;
    }

    case ReticleShape::Crosshair:
    default: {
        // The original: full-frame cross with a gap at the centre so
        // the target itself is never covered, plus a small ring.
        const float r = smaller * 0.10f;
        m_renderTarget->DrawLine(D2D1::Point2F(left, cy),   D2D1::Point2F(cx-gap, cy), m_reticleBrush, 1.5f);
        m_renderTarget->DrawLine(D2D1::Point2F(cx+gap, cy), D2D1::Point2F(right, cy),  m_reticleBrush, 1.5f);
        m_renderTarget->DrawLine(D2D1::Point2F(cx, top),    D2D1::Point2F(cx, cy-gap), m_reticleBrush, 1.5f);
        m_renderTarget->DrawLine(D2D1::Point2F(cx, cy+gap), D2D1::Point2F(cx, bot),    m_reticleBrush, 1.5f);
        m_renderTarget->DrawEllipse(
            D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), m_reticleBrush, 1.5f);
        centreDot();
        break;
    }
    }
}

// ── DrawADCOverlay ─────────────────────────────────────────────
// Draws a dispersion indicator in the bottom-right of the preview.
// Shows: severity color, arrow pointing in dispersion direction
// (always toward zenith = upward in alt-az), and arcsec value.
// Only visible when m_mountAltDeg > 0 and separation is meaningful.

// Phase 187.1: the COLLIMATE tool on the image. The ring's outline and
// centre, the shadow's centre, and the offset between them drawn five times
// longer than it is, with a circle at the goal (0.05 of the radius, also
// five times) around the ring's centre: the arrow's tip inside that circle
// is collimated. Green inside the goal, amber to 0.15, red beyond.
void PreviewRenderer::DrawCollimationOverlay() {
    if (!m_renderTarget || m_frameWidth <= 0 || m_frameHeight <= 0) return;
    const float dW = m_lastDestRect.right - m_lastDestRect.left;
    const float dH = m_lastDestRect.bottom - m_lastDestRect.top;
    if (dW <= 0.0f || dH <= 0.0f) return;
    const float kx = dW / (float)m_frameWidth, ky = dH / (float)m_frameHeight;
    auto X = [&](float fx) { return m_lastDestRect.left + fx * kx; };
    auto Y = [&](float fy) { return m_lastDestRect.top + fy * ky; };
    const CollimationFigure& c = m_collimation;
    ID2D1SolidColorBrush* tone = c.fraction < c.goal ? m_greenBrush
                               : c.fraction < 0.15f ? m_amberBrush : m_redBrush;
    if (!tone) tone = m_accentBrush;
    if (!tone || !m_dimBrush) return;
    const float cx = X(c.ringX), cy = Y(c.ringY);
    const float rx = c.radius * kx, ry = c.radius * ky;
    m_renderTarget->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rx, ry), m_dimBrush, 1.0f);
    m_renderTarget->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rx * c.goal * 5.0f, ry * c.goal * 5.0f),
                                m_dimBrush, 1.0f);
    const float t = 5.0f;   // tick
    m_renderTarget->DrawLine(D2D1::Point2F(cx - t, cy), D2D1::Point2F(cx + t, cy), m_dimBrush, 1.0f);
    m_renderTarget->DrawLine(D2D1::Point2F(cx, cy - t), D2D1::Point2F(cx, cy + t), m_dimBrush, 1.0f);
    const float hx = X(c.holeX), hy = Y(c.holeY);
    m_renderTarget->FillEllipse(D2D1::Ellipse(D2D1::Point2F(hx, hy), 3.0f, 3.0f), tone);
    const float ax = cx + (hx - cx) * 5.0f, ay = cy + (hy - cy) * 5.0f;
    m_renderTarget->DrawLine(D2D1::Point2F(cx, cy), D2D1::Point2F(ax, ay), tone, 2.0f);
    if (m_hudFont && m_textBrush) {
        wchar_t lbl[48];
        swprintf(lbl, 48, L"offset %.3f R", c.fraction);
        const D2D1_RECT_F r = D2D1::RectF(cx + rx + 8.0f, cy - 10.0f, cx + rx + 200.0f, cy + 10.0f);
        m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        m_renderTarget->DrawText(lbl, (UINT32)wcslen(lbl), m_hudFont, r, tone);
    }
}

void PreviewRenderer::DrawADCOverlay(float previewW, float previewH) {
    if (!m_renderTarget || !m_hudFont) return;

    using namespace raduk::core;
    ADCResult adc = ADCAssistant::Compute(m_mountAltDeg);

    // Don't clutter the view if dispersion is negligible
    if (adc.separationArcsec < 0.15f) return;

    // Choose color by severity
    ID2D1SolidColorBrush* brush = nullptr;
    if (adc.adcRequired)         brush = m_redBrush;
    else if (adc.adcRecommended) brush = m_amberBrush;
    else                         brush = m_dimBrush;
    if (!brush) return;

    // ── Panel position: bottom-right corner ───────────────────
    const float PAD   = 14.0f;
    const float BOXW  = 114.0f;
    const float BOXH  = 56.0f;
    // previewH is the preview child window height — status bar is separate,
    // so just clear the bottom edge with PAD
    float bx = previewW - BOXW - PAD;
    float by = previewH - BOXH - PAD - 30.0f; // above the HUD status line

    // Clamp to visible area
    if (bx < 4.0f) bx = 4.0f;
    if (by < 4.0f) by = 4.0f;

    // Semi-transparent background box
    ID2D1SolidColorBrush* bgBrush = nullptr;
    m_renderTarget->CreateSolidColorBrush(
        D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.55f), &bgBrush);
    if (bgBrush) {
        m_renderTarget->FillRectangle(
            D2D1::RectF(bx, by, bx+BOXW, by+BOXH), bgBrush);
        bgBrush->Release();
    }

    // ── "ADC" label top line ──────────────────────────────────
    {
        wchar_t buf[32];
        swprintf(buf, 32, L"ADC  %.2f\"", adc.separationArcsec);
        D2D1_RECT_F tr = D2D1::RectF(bx+4, by+3, bx+BOXW-4, by+19);
        m_hudFont->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        m_renderTarget->DrawText(buf, (UINT32)wcslen(buf), m_hudFont, tr, brush);
    }

    // ── Severity label ────────────────────────────────────────
    {
        wchar_t buf[24];
        swprintf(buf, 24, L"%hs", adc.SeverityLabel());
        D2D1_RECT_F sr = D2D1::RectF(bx+4, by+18, bx+BOXW-4, by+33);
        m_renderTarget->DrawText(buf, (UINT32)wcslen(buf), m_hudFont, sr, brush);
    }

    // ── Dispersion arrow ──────────────────────────────────────
    // Arrow points UP (toward zenith) — blue is displaced upward
    // relative to red. Length scaled to severity (4–20px).
    float arrowLen = 6.0f + adc.separationArcsec * 2.5f;
    if (arrowLen > 22.0f) arrowLen = 22.0f;

    float ax = bx + BOXW - 18.0f;  // arrow x center
    float ay = by + BOXH/2.0f + 4; // arrow y center

    // Shaft (upward)
    m_renderTarget->DrawLine(
        D2D1::Point2F(ax, ay + arrowLen/2),
        D2D1::Point2F(ax, ay - arrowLen/2),
        brush, 1.5f);
    // Arrowhead
    m_renderTarget->DrawLine(
        D2D1::Point2F(ax, ay - arrowLen/2),
        D2D1::Point2F(ax - 4, ay - arrowLen/2 + 5),
        brush, 1.5f);
    m_renderTarget->DrawLine(
        D2D1::Point2F(ax, ay - arrowLen/2),
        D2D1::Point2F(ax + 4, ay - arrowLen/2 + 5),
        brush, 1.5f);

    // "B" label — kept inside the box top area, not above the box
    {
        float lblY = by + 3.0f;  // top of box + small margin
        D2D1_RECT_F br = D2D1::RectF(ax-8, lblY, ax+8, lblY+12);
        m_renderTarget->DrawText(L"B", 1, m_hudFont, br, m_accentBrush);
    }
}

// ── CalculateZoomedRect ───────────────────────────────────────

// Phase 207.0: the margins (8 and 8, were 36 and 30) and the centre come
// from this pass's layout: FIT is the layout's image box, and a zoom is
// centred in the area the layout gives the image.
void PreviewRenderer::DecideLayout(bool hasFrame, int frameW, int frameH, float pw, float ph) {
    namespace vl = raduk::core::viewlayout;
    vl::Input in;
    in.pw = pw; in.ph = ph;
    in.fit = m_zoom == ZoomMode::Fit;
    in.overlays = m_showOverlays;
    in.prefer = m_layout.mode;   // 207.0b: hold the dock through an ROI change
    m_layoutPW = pw; m_layoutPH = ph;
    if (hasFrame && frameW > 0 && frameH > 0) {
        in.frameW = (float)frameW; in.frameH = (float)frameH;   // 207.0b
        in.holdW = (float)m_viewHoldW; in.holdH = (float)m_viewHoldH;
        const vl::Box a = vl::FitArea(pw, ph);
        if (m_viewHoldW > 0 && m_viewHoldH > 0) {
            // 2026-11-24: FIT as it was for the frame before the widen.
            const float sc = (std::min)(a.w / (float)m_viewHoldW, a.h / (float)m_viewHoldH);
            in.fitW = (float)frameW * sc; in.fitH = (float)frameH * sc;
        } else {
            vl::FitSize((float)frameW, (float)frameH, a.w, a.h, in.fitW, in.fitH);
        }
    }
    m_layout = vl::Decide(in);
}

D2D1_RECT_F PreviewRenderer::CalculateZoomedRect(int frameW, int frameH,
                                                   int previewX, int previewW, int previewH) {
    (void)previewW; (void)previewH;
    const auto& A = m_layout.area;
    float availW=A.w, availH=A.h;
    float cx=(float)previewX+A.x+availW/2.0f, cy=A.y+availH/2.0f;
    float destW, destH;
    if (m_zoom == ZoomMode::Fit && !m_layout.image.Empty()) {
        const auto& I = m_layout.image;
        return D2D1::RectF((float)previewX + I.x, I.y, (float)previewX + I.R(), I.B());
    }
    switch (m_zoom) {
        case ZoomMode::One:  destW=(float)frameW;      destH=(float)frameH;      break;
        case ZoomMode::Two:  destW=(float)frameW*2.0f; destH=(float)frameH*2.0f; break;
        case ZoomMode::Four: destW=(float)frameW*4.0f; destH=(float)frameH*4.0f; break;
        default: {
            if (m_viewHoldW > 0 && m_viewHoldH > 0) {
                // 2026-11-24: FIT as it was for the frame before the widen.
                const float sc = (std::min)(availW / (float)m_viewHoldW, availH / (float)m_viewHoldH);
                destW = (float)frameW * sc; destH = (float)frameH * sc;
                break;
            }
            float fa=(float)frameW/(float)frameH, ra=availW/availH;
            if (fa>ra) { destW=availW; destH=availW/fa; }
            else       { destH=availH; destW=availH*fa; }
            break;
        }
    }
    return D2D1::RectF(cx-destW/2.0f, cy-destH/2.0f, cx+destW/2.0f, cy+destH/2.0f);
}

// ── Release ───────────────────────────────────────────────────

void PreviewRenderer::Release() {
    if (m_bitmap)      { m_bitmap->Release();      m_bitmap      = nullptr; }
    ReleaseBrushes();
    if (m_hudFont)     { m_hudFont->Release();     m_hudFont     = nullptr; }
    if (m_titleFont)   { m_titleFont->Release();   m_titleFont   = nullptr; }
    if (m_barFont)     { m_barFont->Release();     m_barFont     = nullptr; }
    delete[] m_rgbBuffer;
    m_rgbBuffer = nullptr; m_rgbBufferSize = 0;
    // Phase 25: free FX stack buffers
    for (int i = 0; i < FX_STACK_MAX; i++) {
        delete[] m_fxFrames[i];
        m_fxFrames[i] = nullptr;
    }
    delete[] m_fxAccum;
    m_fxAccum = nullptr;
    // Phase 29: free ghost frame buffer
    delete[] m_ghostFrame;
    m_ghostFrame = nullptr; m_ghostFrameSize = 0;
    m_hasLastRect = false;
}

// ── DebayerRGGB (CPU fallback) ────────────────────────────────

void PreviewRenderer::DebayerRGGB(const uint8_t* raw, uint8_t* rgb,
                                   int width, int height, int bitDepth) {
    if (bitDepth == 16) {
        const uint16_t* r16 = reinterpret_cast<const uint16_t*>(raw);
        for (int y=0; y<height-1; y+=2) for (int x=0; x<width-1; x+=2) {
            // >> 8, not >> 4 - see the RAW16 note in RenderFrame. A >> 4
            // here wrapped every value above 4095 to near-black, which
            // also corrupts anything reading m_rgbBuffer downstream.
            uint8_t r8=(uint8_t)(r16[y*width+x]>>8);
            uint8_t g8=(uint8_t)(((r16[y*width+x+1]+r16[(y+1)*width+x])/2)>>8);
            uint8_t b8=(uint8_t)(r16[(y+1)*width+x+1]>>8);
            int i00=(y*width+x)*3,i01=(y*width+x+1)*3,i10=((y+1)*width+x)*3,i11=((y+1)*width+x+1)*3;
            rgb[i00]=rgb[i01]=rgb[i10]=rgb[i11]=r8;
            rgb[i00+1]=rgb[i01+1]=rgb[i10+1]=rgb[i11+1]=g8;
            rgb[i00+2]=rgb[i01+2]=rgb[i10+2]=rgb[i11+2]=b8;
        }
    } else {
        for (int y=0; y<height-1; y+=2) for (int x=0; x<width-1; x+=2) {
            uint8_t r=raw[y*width+x];
            uint8_t g=(uint8_t)((raw[y*width+x+1]+raw[(y+1)*width+x])/2);
            uint8_t b=raw[(y+1)*width+x+1];
            int i00=(y*width+x)*3,i01=(y*width+x+1)*3,i10=((y+1)*width+x)*3,i11=((y+1)*width+x+1)*3;
            rgb[i00]=rgb[i01]=rgb[i10]=rgb[i11]=r;
            rgb[i00+1]=rgb[i01+1]=rgb[i10+1]=rgb[i11+1]=g;
            rgb[i00+2]=rgb[i01+2]=rgb[i10+2]=rgb[i11+2]=b;
        }
    }
}

} // namespace raduk::gui
