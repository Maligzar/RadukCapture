#pragma once
// ============================================================
// PreviewRenderer.h
// Preview renderer — frame display + frame bar overlay.
// Frame control bar: thin strip on bottom edge of sensor frame.
//   - Debayer toggle: COLOR (RGGB) / RAW (grayscale Bayer)
//   - More controls to be added here later
// HandleClick(): forwards mouse clicks from Window to test
//   against frame bar buttons (returns true if consumed).
// ============================================================
#include <d2d1.h>
#include <dwrite.h>
#include <cstdint>
#include <array>
#include <chrono>
#include <string>
#include <vector>
#include <deque>
#include <unordered_map>
#include <functional>
#include "../sky/PixelWCS.h"
#include "SharpnessDraw.h"
#include "../core/FrameSlot.h"
#include "core/CalibrationFrames.h"
#include "../core/FrameAnalyzer.h"
#include "../core/QuickLookStacker.h"
#include "../core/DetailMeter.h"   // phase 185.1
#include "../core/DetailRunStack.h"   // phase 185.1b
#include "../core/LiveStack.h"
#include "Tooltips.h"   // phase 181.3b
// Phase 174.7. The core headers call std::min and std::max bare, and this
// header is included after <windows.h>, whose min and max macros would
// rewrite them; set the macros aside for this one include.
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "../core/FocusHud.h"
#include "../core/ViewLayout.h"   // phase 207.0
#pragma pop_macro("max")
#pragma pop_macro("min")

namespace raduk::gui {

enum class ZoomMode    { Fit, One, Two, Four };
enum class DebayerMode { Color, Raw };  // Color=RGGB debayer, Raw=grayscale Bayer

// Phase 25 — Display FX mode
enum class DisplayFX {
    Normal,    // no modification
    Boost2x,   // multiply channels ×2, clamp 255
    Boost4x,   // multiply channels ×4, clamp 255
    // Phase 74: quality-gated, centroid-aligned stacks of the last N
    // ADMITTED frames. Previously these were an unaligned mean over
    // every recent frame, which smeared the planet by the 10-25 px of
    // seeing jitter and made the result softer than a single frame.
    Stack3,    // best-of-recent, 3 admitted frames, aligned
    Stack5,    // best-of-recent, 5 admitted frames, aligned
    Stack10,   // best-of-recent, 10 admitted frames, aligned
};

class PreviewRenderer {
public:
    PreviewRenderer() = default;
    ~PreviewRenderer();

    bool Init(ID2D1HwndRenderTarget* renderTarget, IDWriteFactory* dwriteFactory);
    bool SetFrameSize(int width, int height);
    void Release();

    // Call order each tick:
    //   RenderFrame(...)           — BeginDraw, preview + reticle + HUD + frame bar
    //   DrawSidePanels(...)        — histogram + temperature panels
    //   statusBar.Draw(...)        — status bar strip
    //   EndFrame()                 — EndDraw, present
    void RenderFrame(const raduk::core::FrameSlot* frame,
                     int previewX, int previewWidth, int windowHeight,
                     int statusBarHeight,
                     double fps, uint64_t frameCount, int droppedFrames);

    // Permanent side panels: histogram to the left of the image, the
    // temperature chart to the right. Both used to be collapsible
    // sections in the control panel, where they competed for vertical
    // room with everything else and started collapsed -- so the two
    // readouts you want to glance at continuously were the two you had
    // to open first. The dark sky either side of a planet is the one
    // part of this window with space going spare, so they live there
    // now and are always on.
    //
    // Drawn even when the analysis is stale: the temperature trace is
    // meaningful with no frame at all, and a panel that vanishes
    // whenever the planet drifts out of the centroid is worse than one
    // showing its last reading.
    // Phase 181.3b: the side panel under a point (DIPs), for the preview's
    // hover tips; nullptr over the image itself.
    // Phase 207.0: whether the telemetry panel showed the focuser's position
    // and the camera and focuser temperatures with their readings this pass.
    // The status strip leaves out what the panel already says.
    void PanelCarries(bool& focus, bool& temps) const { focus = m_carryFocus; temps = m_carryTemps; }
    // 207.0b: the dock's FRAMES line also shows the frame rate, so the strip
    // leaves its FPS out while that line is drawn.
    bool DockCarriesFps() const { return m_carryFps; }
    // 207.0b, the owner: "can show FPS there as well as write speed when
    // recording". The bytes written in the last second, while recording;
    // a negative rate when not recording.
    void SetWriteRate(double mbPerSec) { m_writeMBs = mbPerSec; }
    const char* LayoutModeName() const { return raduk::core::viewlayout::ModeName(m_layout.mode); }
    // 207.0b: every box of this pass's layout inside the preview it was laid out in.
    // 207.0c: "3 chips, 2 readouts, fits" -- whether every state and
    // measurement found room in its home this pass.
    const std::wstring& ReadoutReport() const { return m_readoutReport; }
    bool LayoutInside() const { return raduk::core::viewlayout::AllInside(m_layout, m_layoutPW, m_layoutPH); }

    const char* TipKeyAt(float x, float y) const {
        auto in = [&](const D2D1_RECT_F& r) { return r.right > r.left && x >= r.left && x < r.right && y >= r.top && y < r.bottom; };
        if (in(m_histRect)) return Tooltips::TipKey("preview.histogram");
        if (in(m_tempRect)) return Tooltips::TipKey("preview.temps");
        return nullptr;
    }

    void DrawSidePanels(const raduk::core::AnalysisResult& analysis,
                        bool analysisValid,
                        int previewX, int previewWidth, int windowHeight,
                        int statusBarHeight);


    void EndFrame();

    // Forward mouse events from Window for ROI rubber-band selection
    // Returns true from HandleMouseDown if a drag was started on the image.
    bool HandleMouseDown(float x, float y);
    void HandleMouseMove(float x, float y);
    void HandleMouseUp(float x, float y);

    // Callback fired when user completes a ROI selection or clicks reset.
    void SetROIChangeCallback(std::function<void(int,int,int,int)> cb) { m_onROIChange = cb; }

    // Phase 56 (review G2): the rubber-band 2s auto-apply only FLAGS the
    // ROI change during rendering. The main loop must call this after
    // ReleaseRead() — the callback reallocates the frame ring, which is
    // unsafe while a FrameSlot* from GetLatestFrame() is still held.
    void FireDeferredROIApply() {
        if (!m_roiAutoApplyPending) return;
        m_roiAutoApplyPending = false;
        if (m_onROIChange && m_pendingROIW > 0)
            m_onROIChange(m_pendingROIW, m_pendingROIH, m_pendingROIX, m_pendingROIY);
    }

    // 2026-12-12: the box waiting for FireDeferredROIApply, in frame
    // pixels, so the main loop can centre it on the target inside while
    // it still holds the frame the box was drawn on.
    bool PendingBox(int& x, int& y, int& w, int& h) const {
        if (!m_roiAutoApplyPending || m_pendingROIW <= 0) return false;
        x = m_pendingROIX; y = m_pendingROIY;
        w = m_pendingROIW; h = m_pendingROIH;
        return true;
    }

    // State setters — kept so main.cpp compile doesn't break;
    // actual button visuals are now in ToolbarStrip::UpdateStates().
    void SetGoToPanelVisible(bool v) { m_goToPanelVisible = v; }
    void SetSkyMapVisible(bool v)    { m_skyMapVisible    = v; }
    void SetAcquisitionStage(int s)  { m_acqStage  = s; }
    void SetLockReady(bool r)        { m_lockReady = r; }
    void SetROIReady(bool r)         { m_roiReady  = r; }

    // Current sensor ROI — set externally when ROI changes
    void SetSensorROI(int w, int h) { m_sensorW = w; m_sensorH = h; }
    int  SensorW() const { return m_sensorW; }
    int  SensorH() const { return m_sensorH; }

    // Phase 149.0: the full sensor is the connected camera's, set by main
    // from CameraInfo (the defaults hold only until it is).
    void SetSensorMax(int w, int h) { if (w > 0 && h > 0) { m_maxSensorW = w; m_maxSensorH = h; } }
    int  SensorMaxW() const { return m_maxSensorW; }
    int  SensorMaxH() const { return m_maxSensorH; }

    // ── Debayer control ────────────────────────────────────────
    DebayerMode GetDebayerMode() const  { return m_debayerMode; }

    // ── Phases 27 & 28: dark and flat correction ──────────────
    // The renderer borrows the masters; it does not own them. Applied
    // to the PREVIEW only: frame->data is left untouched, so the
    // recording and the sharpness metric still see raw sensor data.
    // ── Phase 37: display stretch ─────────────────────────────
    // A transfer function on the DISPLAY only: out = (v-black)*255/
    // (white-black). Nothing recorded changes. This is how you see a
    // faint target without touching gain or exposure, which would.
    void SetStretch(int black, int white) {
        // Kept at least 4 apart. A zero or inverted window would divide
        // by zero or solarise the image, and someone dragging two
        // sliders will hit both.
        if (black < 0)   black = 0;
        if (white > 255) white = 255;
        if (white < black + 4) white = black + 4;
        if (white > 255) { white = 255; black = 251; }
        m_black = black; m_white = white;
    }
    void SetStretchEnabled(bool on) { m_stretchOn = on; }
    // Phase 140.3: whether the stretch was chosen from the target, for
    // the on-image tag.
    void SetStretchAuto(bool on)    { m_stretchAuto = on; }
    bool StretchAuto() const        { return m_stretchAuto; }
    bool StretchEnabled() const     { return m_stretchOn; }
    int  StretchBlack()   const     { return m_black; }
    int  StretchWhite()   const     { return m_white; }
    // True only when it is on AND actually changing anything, so a
    // 0-255 window does not claim to be stretching.
    bool StretchActive() const {
        return m_stretchOn && (m_black > 0 || m_white < 255);
    }

    void SetCalibration(const raduk::core::CalibrationFrames* c) { m_cal = c; }
    void SetCalibrationEnabled(bool on) { m_calEnabled = on; }
    bool CalibrationEnabled() const     { return m_calEnabled; }
    // True only if a master was actually applied to the last frame
    // drawn -- enabled but mismatched reports false, because the
    // picture on screen is uncorrected and saying otherwise would be
    // the lie this flag exists to prevent.
    bool CalibrationActive() const      { return m_calApplied; }
    void        SetDebayerMode(DebayerMode m);
    void        CycleDebayer();          // toggles Color ↔ Raw

    // ── View controls ──────────────────────────────────────────
    // Phase 45: shapes, not just on/off. Crosshair is the original;
    // Rings exists for collimation, where three concentric circles
    // show whether the out-of-focus donut is centred; Box frames a
    // crop before committing to one.
    enum class ReticleShape { Crosshair = 0, Circle, Rings, Box };

    // One control rather than two. R used to toggle visibility and
    // there was nowhere to choose a shape; it now steps
    // Off -> Crosshair -> Circle -> Rings -> Box -> Off, so the first
    // press still just turns the reticle on, as it always did.
    void ToggleReticle() {
        if (!m_showReticle) { m_showReticle = true;
                              m_reticleShape = ReticleShape::Crosshair; return; }
        switch (m_reticleShape) {
            case ReticleShape::Crosshair: m_reticleShape = ReticleShape::Circle; break;
            case ReticleShape::Circle:    m_reticleShape = ReticleShape::Rings;  break;
            case ReticleShape::Rings:     m_reticleShape = ReticleShape::Box;    break;
            case ReticleShape::Box:       m_showReticle  = false;                break;
        }
    }
    bool ReticleVisible() const { return m_showReticle; }
    ReticleShape GetReticleShape() const { return m_reticleShape; }
    const wchar_t* ReticleLabel() const {
        if (!m_showReticle) return L"RETICLE";
        switch (m_reticleShape) {
            case ReticleShape::Circle: return L"RETICLE CIRCLE";
            case ReticleShape::Rings:  return L"RETICLE RINGS";
            case ReticleShape::Box:    return L"RETICLE BOX";
            default:                   return L"RETICLE CROSS";
        }
    }
    // Shape size as a fraction of the shorter preview edge. The
    // crosshair spans the frame and ignores this.
    // ── Phase 45: move, size and rotate ──────────────────────
    // Offsets are FRACTIONS of the preview, not pixels, so the reticle
    // stays where it was put when the window is resized or the zoom
    // changes. Pixels would drift every time the layout moved.
    void NudgeReticle(float dxFrac, float dyFrac) {
        m_reticleDX += dxFrac;
        m_reticleDY += dyFrac;
        // Half a frame in any direction. Further and it is off screen,
        // where it cannot be seen or dragged back.
        auto clamp = [](float v) { return v < -0.5f ? -0.5f
                                        : (v > 0.5f ? 0.5f : v); };
        m_reticleDX = clamp(m_reticleDX);
        m_reticleDY = clamp(m_reticleDY);
    }
    void SetReticleOffset(float dxFrac, float dyFrac) {
        m_reticleDX = 0.0f; m_reticleDY = 0.0f;
        NudgeReticle(dxFrac, dyFrac);
    }
    float ReticleDX() const { return m_reticleDX; }
    float ReticleDY() const { return m_reticleDY; }

    // Rotation only means anything for the shapes that are not radially
    // symmetric. A rotated circle, or three concentric rings, is the
    // same picture -- so the angle is kept but reported as inapplicable,
    // rather than silently accepted and visibly doing nothing.
    bool ReticleRotatable() const {
        return m_reticleShape == ReticleShape::Box
            || m_reticleShape == ReticleShape::Crosshair;
    }
    void RotateReticle(float degrees) {
        m_reticleRot += degrees;
        while (m_reticleRot >= 360.0f) m_reticleRot -= 360.0f;
        while (m_reticleRot <    0.0f) m_reticleRot += 360.0f;
    }
    float ReticleRotation() const { return m_reticleRot; }

    // Back to frame centre, original size, no rotation.
    void ResetReticleTransform() {
        m_reticleDX = m_reticleDY = 0.0f;
        m_reticleRot = 0.0f;
        m_reticleScale = 0.35f;
    }

    void SetReticleScale(float f) {
        if (f < 0.05f) f = 0.05f;
        if (f > 0.95f) f = 0.95f;
        m_reticleScale = f;
    }
    float ReticleScale() const { return m_reticleScale; }

    void CycleZoom() {
        switch (m_zoom) {
            case ZoomMode::Fit:  m_zoom = ZoomMode::One;  break;
            case ZoomMode::One:  m_zoom = ZoomMode::Two;  break;
            case ZoomMode::Two:  m_zoom = ZoomMode::Four; break;
            case ZoomMode::Four: m_zoom = ZoomMode::Fit;  break;
        }
    }
    void ZoomStep(int direction) {
        if (direction > 0) {
            if      (m_zoom == ZoomMode::Fit)  m_zoom = ZoomMode::One;
            else if (m_zoom == ZoomMode::One)  m_zoom = ZoomMode::Two;
            else if (m_zoom == ZoomMode::Two)  m_zoom = ZoomMode::Four;
        } else {
            if      (m_zoom == ZoomMode::Four) m_zoom = ZoomMode::Two;
            else if (m_zoom == ZoomMode::Two)  m_zoom = ZoomMode::One;
            else if (m_zoom == ZoomMode::One)  m_zoom = ZoomMode::Fit;
        }
    }
    ZoomMode CurrentZoom() const { return m_zoom; }
    // 2026-11-24, the owner: "I clicked CENTROID and the planet became out
    // of focus without the focuser moving at all." Acquisition widens the
    // camera's frame to the whole sensor to find and calibrate (phase
    // 157.0c); at FIT the preview then drew six times the area in the same
    // window, so the planet shrank to a third and its detail averaged away.
    // While the frame is widened, FIT keeps the scale it had for the frame
    // before (w x h): the wide frame is centred where that one was, so the
    // view is the same picture. 0, 0 lets go.
    void HoldViewScale(int w, int h) { m_viewHoldW = w > 0 ? w : 0; m_viewHoldH = h > 0 ? h : 0; }
    bool ViewScaleHeld() const { return m_viewHoldW > 0 && m_viewHoldH > 0; }
    const wchar_t* ZoomLabel() const {
        switch (m_zoom) {
            case ZoomMode::Fit:  return L"FIT";
            case ZoomMode::One:  return L"1:1";
            case ZoomMode::Two:  return L"2x";
            case ZoomMode::Four: return L"4x";
        }
        return L"FIT";
    }

    // ── ADC overlay ────────────────────────────────────────────
    // Feed current mount altitude so the ADC dispersion arrow updates live.
    void SetMountAltitude(double altDeg) { m_mountAltDeg = altDeg; }
    // -1 until the mount has reported one. The ADC overlay and the
    // ADC alignment window both key off this.
    double MountAltitude() const { return m_mountAltDeg; }
    void SetShowADC(bool show)           { m_showADC = show; }
    bool ADCVisible() const              { return m_showADC; }
    void ToggleADC()                     { m_showADC = !m_showADC; }

    // ── Clipping warning overlay ───────────────────────────────
    // Flash overexposed pixels red in the bitmap. Feed clipPct from
    // FrameAnalyzer each frame. Toggle via CLIP toolbar button or key.
    void SetShowClip(bool show) { m_showClip = show; }
    bool ClipVisible()    const { return m_showClip; }
    void ToggleClip()           { m_showClip = !m_showClip; }
    void SetClipPct(float pct)  { m_clipPct = pct; }

    // ── Quality bar graph — Phase 25a ─────────────────────────
    // Rolling per-frame sharpness history drawn as a vertical bar
    // chart in the bottom-left of the preview. Toggle via Q key.
    // Everything drawn over the viewfinder, except the reticle.
    //
    // Covers the histogram/temperature side panels, the sharpness
    // graph, the ADC arrow, the caption, the zoom hint, the mode
    // labels, the pixel readout and the LIVE status line. Off leaves
    // the image and the reticle and nothing else.
    //
    // The reticle is deliberately exempt: it is the one overlay you
    // look THROUGH the image with rather than read off it, and clearing
    // the view to judge a target is exactly when you still want it.
    //
    // It started narrower -- just the readouts that had been duplicated
    // onto their own screens -- which is why the saved setting is still
    // called OverlayTelemetry in rig.ini. Renaming the key would lose
    // everyone's saved state to buy a tidier word.
    void SetShowOverlays(bool on) { m_showOverlays = on; }
    bool OverlaysVisible()  const { return m_showOverlays; }
    void ToggleOverlays()         { m_showOverlays = !m_showOverlays; }

    void SetShowQualityGraph(bool show) { m_showQualityGraph = show; }
    bool QualityGraphVisible()    const { return m_showQualityGraph; }
    void ToggleQualityGraph()           { m_showQualityGraph = !m_showQualityGraph; }
    // Push a new sharpness sample (0-100). Call each frame.
    void PushQualitySample(float sharpnessPct) {
        m_qualHistory[m_qualHead] = sharpnessPct;
        m_qualHead = (m_qualHead + 1) % QUAL_HISTORY;
        if (m_qualCount < QUAL_HISTORY) ++m_qualCount;
    }
    bool HasFrame() const { return m_rgbBuffer && m_frameWidth > 0 && m_frameHeight > 0; }

    // Raw debayer output, RGB24, tightly packed. Raw in the sense that
    // matters to the ADC alignment tool: before display FX, before the
    // stretch, and before the RGB Align shift -- measuring dispersion
    // on the aligned image would be measuring our own correction.
    const uint8_t* RawRGB() const { return m_rgbBuffer; }
    int FrameWidth()  const { return m_frameWidth; }
    int FrameHeight() const { return m_frameHeight; }

    // Phase 89: a second consumer of the FINISHED image.
    //
    // Called with the RGBA that is about to be uploaded to the preview's
    // own bitmap -- after calibration, debayer, display FX, the stretch,
    // the stack and the RGB align shift. The share view wants exactly
    // the pixels the owner is looking at, not a second derivation from
    // the sensor frame: pointing at your own screen and saying "that
    // bright spot" has to mean the same spot on both screens.
    //
    // The pointer is valid ONLY for the duration of the call. Nothing is
    // copied for the sink's benefit, which is what keeps this free: an
    // unset sink is an empty std::function and costs a branch per frame.
    using PresentSink = std::function<void(const uint8_t* rgba, int w, int h)>;
    void SetPresentSink(PresentSink s) { m_presentSink = std::move(s); }
    // Save the current debayered RGB frame as PNG using WIC.
    bool SaveSnapshotPNG(const std::wstring& path);

    // Show "SAVED: filename" notification in HUD for ~3 seconds.
    void SetSnapshotNotification(const std::wstring& msg) {
        m_snapMsg   = msg;
        m_snapTimer = 180;
    }

    // ── RGB Align — Phase 23 ──────────────────────────────────
    // Shift blue channel UP by computed pixel offset to compensate
    // atmospheric dispersion. Auto value from ADCAssistant altitude.
    // Manual slider adds ±20px fine-tune on top. Display-only.
    void SetRGBAlignEnabled(bool e)    { m_rgbAlignEnabled = e; }
    bool RGBAlignEnabled()       const { return m_rgbAlignEnabled; }
    void ToggleRGBAlign()              { m_rgbAlignEnabled = !m_rgbAlignEnabled; }
    void SetRGBAlignManual(int px)     { m_rgbAlignManual = px; }
    int  RGBAlignManual()        const { return m_rgbAlignManual; }
    int  RGBAlignShift()         const { return m_rgbAlignShift; }

    // ── Pixel Value Readout — Phase 24 ───────────────────────
    // Hover: live tooltip at cursor. Click: lock to pixel. Click again: unlock.
    // Disabled by default — toggle with X key or panel button.
    void SetPixelReadoutEnabled(bool e) { m_pixelReadout = e; }
    bool PixelReadoutEnabled()    const { return m_pixelReadout; }
    void TogglePixelReadout()           { m_pixelReadout = !m_pixelReadout;
                                          if (!m_pixelReadout) m_pixelLocked = false; }
    // Feed mouse position (D2D coords, already DPI-corrected) each WM_MOUSEMOVE
    void SetPixelHover(float sx, float sy) {
        if (!m_pixelLocked) { m_pixelHoverX = sx; m_pixelHoverY = sy; }
    }
    // ── Screen position to sensor pixel ───────────────────
    //
    // D2D coords (DPI-corrected) into frame pixels, through whatever
    // zoom and letterboxing the last draw used. The pixel readout did
    // this inline; phase 47 needs the same answer for a click, and a
    // second copy would be a second idea of where the user pointed.
    //
    // False when the position is outside the image, which is a real
    // answer: the click was on the frame bar or the letterbox, not on
    // the sky.
    bool ScreenToFramePixel(float sx, float sy, int& fx, int& fy) const {
        const float dW = m_lastDestRect.right  - m_lastDestRect.left;
        const float dH = m_lastDestRect.bottom - m_lastDestRect.top;
        if (dW <= 0.0f || dH <= 0.0f) return false;
        if (m_frameWidth <= 0 || m_frameHeight <= 0) return false;
        const float normX = (sx - m_lastDestRect.left) / dW;
        const float normY = (sy - m_lastDestRect.top)  / dH;
        if (normX < 0.0f || normX > 1.0f || normY < 0.0f || normY > 1.0f)
            return false;
        int px = (int)(normX * m_frameWidth);
        int py = (int)(normY * m_frameHeight);
        px = px < 0 ? 0 : (px >= m_frameWidth  ? m_frameWidth  - 1 : px);
        py = py < 0 ? 0 : (py >= m_frameHeight ? m_frameHeight - 1 : py);
        fx = px; fy = py;
        return true;
    }
    int  FrameWidthPx()  const { return m_frameWidth; }
    int  FrameHeightPx() const { return m_frameHeight; }

    // ── Phase 47b: naming the pixel, and the rose ─────────
    //
    // Both setters are MAIN THREAD ONLY. The solve that produces a
    // solution finishes on a worker, and GoToPanel::WcsTick hands
    // it over on the main thread for exactly this reason; calling
    // these from a solver callback would be a data race against
    // the draw.
    void SetPlateSolution(const raduk::sky::PlateSolution& s) {
        m_plate = s;
        m_plateAtMs = s.valid ? GetTickCount64() : 0;
    }

    // Any commanded move invalidates the solution outright. Not a
    // decay: the frame that was solved is simply not this frame
    // any more, and a coordinate from the old one is wrong by the
    // whole size of the move while looking entirely reasonable.
    void ClearPlateSolution() {
        m_plate = raduk::sky::PlateSolution{};
        m_plateAtMs = 0;
    }
    bool HasPlateSolution() const { return m_plate.valid; }

    // The measured guide response, px per ms of pulse. This is the
    // half of the rose that owes nothing to a solve or to any
    // convention, so it is set once after calibration and survives
    // everything the solution does not.
    void SetJogResponse(float exPerMs, float eyPerMs,
                        float nxPerMs, float nyPerMs) {
        m_jogEx = exPerMs; m_jogEy = eyPerMs;
        m_jogNx = nxPerMs; m_jogNy = nyPerMs;
        m_hasJog = true;
    }
    void ClearJogResponse() { m_hasJog = false; }

    // Field rotation rate for the staleness check, deg/hr. An
    // alt-az mount turns the field as it tracks, so a solve goes
    // stale sitting still; see PixelWCS.h. Zero for an equatorial
    // mount or a wedge.
    void SetFieldRotationRate(double degPerHour) { m_fieldRotRate = degPerHour; }

    // ── Phase 95: the star focus figure for the HUD ──────────
    //
    // Pushed from where the analysis result lives, rather than this
    // class reaching for it, matching how every other HUD figure
    // arrives. Cleared by passing an invalid figure, which is what a
    // planetary target must do: a stale HFD from the last star would
    // sit on screen reading as defocus.
    void SetStarFigure(const sharpness::StarFigure& f) { m_starFigure = f; }
    const sharpness::StarFigure& StarFigure() const { return m_starFigure; }
    void SetFocusFigure(const sharpness::FocusFigure& f) { m_focusFigure = f; }
    // ── Phase 187.1: the COLLIMATE tool's doughnut ──────────
    // Frame pixels. Drawn while the tool runs, overlays on or off, since
    // the drawing is the tool; cleared by an invalid figure.
    struct CollimationFigure {
        bool  valid = false;
        float ringX = 0, ringY = 0, radius = 0;   // the ring
        float holeX = 0, holeY = 0;                // the shadow's centre
        float fraction = 0;                        // offset / radius
        float goal = 0.05f;
    };
    void SetCollimationFigure(const CollimationFigure& f) { m_collimation = f; }

    void SetRoseEnabled(bool e) { m_roseOn = e; }
    bool RoseEnabled()    const { return m_roseOn; }
    void ToggleRose()           { m_roseOn = !m_roseOn; }

    // Left-click: toggle lock on current hover position
    void ClickPixelLock(float sx, float sy) {
        if (!m_pixelReadout) return;
        if (m_pixelLocked) { m_pixelLocked = false; }
        else { m_pixelHoverX = sx; m_pixelHoverY = sy; m_pixelLocked = true; }
    }

    // ── Display FX — Phase 25 ─────────────────────────────────
    // Boost or stack frames for display only. SER data unaffected.
    DisplayFX GetDisplayFX()       const { return m_displayFX; }
    void      SetDisplayFX(DisplayFX fx);   // defined in .cpp — handles alloc/free
    void      CycleDisplayFX() {
        // Normal → Boost2x → Boost4x → Stack3 → Stack5 → Stack10 → Normal
        switch (m_displayFX) {
            case DisplayFX::Normal:   SetDisplayFX(DisplayFX::Boost2x);  break;
            case DisplayFX::Boost2x:  SetDisplayFX(DisplayFX::Boost4x);  break;
            case DisplayFX::Boost4x:  SetDisplayFX(DisplayFX::Stack3);   break;
            case DisplayFX::Stack3:   SetDisplayFX(DisplayFX::Stack5);   break;
            case DisplayFX::Stack5:   SetDisplayFX(DisplayFX::Stack10);  break;
            case DisplayFX::Stack10:  SetDisplayFX(DisplayFX::Normal);   break;
        }
    }
    const wchar_t* DisplayFXLabel() const {
        switch (m_displayFX) {
            case DisplayFX::Boost2x:  return L"BOOST ×2";
            case DisplayFX::Boost4x:  return L"BOOST ×4";
            case DisplayFX::Stack3:   return L"STACK 3 BEST";
            case DisplayFX::Stack5:   return L"STACK 5 BEST";
            case DisplayFX::Stack10:  return L"STACK 10 BEST";
            default:                  return L"NORMAL";
        }
    }

    // Phase 74: quick-look stacker readout, for the HUD and the log.
    float       QuickLookLive()   const { return m_qlLive;  }
    float       QuickLookStack()  const { return m_qlStack; }
    int         QuickLookDepth()  const { return m_fxFilled; }
    bool        QuickLookActive() const { return m_fxN > 0; }
    bool        QuickLookLearning() const { return m_ql.Learning(); }
    int         QuickLookAdmitted() const { return m_ql.Admitted(); }
    const char* QuickLookReason() const { return m_qlReason; }
    // Phase 185.1: the Detail meter on the aligned stack, at most every 2 s.
    // Valid only while a stack mode runs; cleared with the stack.
    void SetDetailOptics(double arcsecPerPx, double apertureMm) {
        m_detArcsecPx = arcsecPerPx; m_detApertureMm = apertureMm;
    }
    const raduk::core::DetailResult& QuickLookDetail() const { return m_detail; }
    // Phase 185.1b: the meter's own stack while a run records, with or
    // without a STACK mode (core/DetailRunStack.h). Turning it on starts a
    // fresh stack, so no frame from before the run is in its readings.
    // RunDetailReadings() counts readings since then; a new count is a
    // new RunDetail().
    void SetRunDetailWanted(bool on) {
        if (on && !m_runDetailWanted) m_detailRun.Reset();
        m_runDetailWanted = on;
    }
    const raduk::core::DetailResult& RunDetail() const { return m_detailRun.Last(); }
    int RunDetailReadings() const { return m_detailRun.Readings(); }
    // Phase 188.1: the seeing figure line, empty to hide.
    void SetSeeingText(const wchar_t* s) { m_seeingText = s ? s : L""; }
    // Phase 225: the Red Spot's next transit, "GRS CM 1h12m +-5m", on
    // Jupiter; amber when its longitude is stale. Empty to hide. Phase
    // 215.0: the next moment of a pass the site sees ("GRS into view
    // 0h40m"), from the same jupiter::GrsDockLine.
    void SetGrsText(const wchar_t* s, bool stale) { m_grsText = s ? s : L""; m_grsStale = stale; }
    // Phase 204.2: the aircraft in the camera's field, or crossing it or
    // passing within one field of it in the next 30 s ("AAL1234 B738
    // 31,000 ft, 12 km - crosses in 8 s", net/FlightWatch.h). Amber while
    // it is in the field or will cross it, plain for a near miss. Empty to
    // hide. First of the measurements, so it is the last to give way.
    void SetAircraftText(const wchar_t* s, bool crossing) { m_aircraftText = s ? s : L""; m_aircraftCrossing = crossing; }
    // Phase 174.7, moved by 174.10: the Focus and temperature window's figures,
    // drawn in the lower-right panel.
    // Measured here, at the readout's 2 Hz, not on every frame.
    void SetFocusHud(raduk::core::focushud::Readout r);

    // Phase 183.1b: the live stack's sharpening (Shift+B) and SAVE.
    void CycleSharpen() { m_sharpen = (m_sharpen + 1) % 4; m_liveSharpenedAt = 0; }
    int  SharpenLevel() const { return m_sharpen; }
    const wchar_t* SharpenLabel() const {
        static const wchar_t* k[4] = {L"SHARPEN OFF", L"SHARPEN LOW", L"SHARPEN MED", L"SHARPEN HIGH"};
        return k[m_sharpen & 3];
    }
    // rig.ini: LiveStackGains=g1,...,g6 replaces the HIGH preset;
    // LiveStackExponential=1 weights new frames instead of a ring.
    void SetLiveStackOptions(bool exponential, float alpha, const raduk::core::livestack::Gains* custom) {
        m_liveExponential = exponential; m_liveAlpha = alpha;
        if (custom) { m_customGains = *custom; m_haveCustomGains = true; }
    }
    int  LiveStackFrames() const { return m_live.Filled(); }
    bool SaveLiveStack(const std::wstring& pngPath, const std::string& fitsPath, std::string& why);

    // Phase 26: Night Vision Mode — red tint for dark adaptation
    void SetNightVision(bool on)   { m_nightVision = on; }
    // The busy glow (core/BusyGlow.h): a red glow along the edges while
    // autofocus runs, 0 = none, 1 = peak. Drawn last, over everything.
    void SetBusyGlow(float level)  { m_busyGlow = level; }
    bool NightVisionOn()     const { return m_nightVision; }
    void ToggleNightVision()       { m_nightVision = !m_nightVision; }

    // Phase 29: Ghost Frame Overlay
    // CaptureGhost() snaps the current RGB frame as reference.
    // ToggleGhost() captures on first press, clears on second (and any time
    // GhostEnabled() is true), matching the [GH] button cycle.
    void CaptureGhost() {
        if (!m_rgbBuffer || m_frameWidth == 0 || m_frameHeight == 0) return;
        size_t bytes = (size_t)m_frameWidth * m_frameHeight * 3;
        if (m_ghostFrameSize != bytes) {
            delete[] m_ghostFrame;
            m_ghostFrame     = new uint8_t[bytes];
            m_ghostFrameSize = bytes;
        }
        memcpy(m_ghostFrame, m_rgbBuffer, bytes);
        m_ghostW       = m_frameWidth;
        m_ghostH       = m_frameHeight;
        m_ghostEnabled = true;
    }
    void ClearGhost() {
        m_ghostEnabled = false;
    }
    void ToggleGhost() {
        if (m_ghostEnabled) ClearGhost();
        else                CaptureGhost();
    }
    bool GhostEnabled() const { return m_ghostEnabled; }

    // Phase 38: Single-Channel Display Mode — R / G / B / All
    enum class ChannelMode { All = 0, R, G, B };
    ChannelMode GetChannelMode()   const { return m_channelMode; }
    void CycleChannelMode() {
        switch (m_channelMode) {
            case ChannelMode::All: m_channelMode = ChannelMode::R; break;
            case ChannelMode::R:   m_channelMode = ChannelMode::G; break;
            case ChannelMode::G:   m_channelMode = ChannelMode::B; break;
            case ChannelMode::B:   m_channelMode = ChannelMode::All; break;
        }
    }
    const wchar_t* ChannelLabel() const {
        switch (m_channelMode) {
            case ChannelMode::R:  return L"CH: RED";
            case ChannelMode::G:  return L"CH: GREEN";
            case ChannelMode::B:  return L"CH: BLUE";
            default:              return L"CH: ALL";
        }
    }

private:
    D2D1_RECT_F m_histRect{}, m_tempRect{};   // phase 181.3b, as last drawn
    // Phase 207.0: this pass's layout (core/ViewLayout.h), decided in
    // RenderFrame and used by DrawSidePanels; and which readings the panel
    // showed with their values, so the status strip leaves them out.
    raduk::core::viewlayout::Layout m_layout;
    bool m_carryFocus = false, m_carryTemps = false;
    bool m_carryFps = false;        // 207.0b
    double m_writeMBs = -1.0;       // 207.0b: < 0 while not recording
    float m_layoutPW = 0, m_layoutPH = 0;   // 207.0b: the size m_layout was decided for
    void DecideLayout(bool hasFrame, int frameW, int frameH, float pw, float ph);
    void DebayerRGGB(const uint8_t* raw, uint8_t* rgb, int width, int height, int bitDepth);
    D2D1_RECT_F CalculateZoomedRect(int frameW, int frameH, int previewX, int previewW, int previewH);
    // Brush lifecycle, separate from Init/Release so a palette change
    // does not tear down the fonts and frame buffers as well.
    bool CreateBrushes();
    void ReleaseBrushes();
    unsigned m_brushPaletteGen = 0;

    void DrawReticle(float cx, float cy, float rw, float rh);
    void DrawADCOverlay(float previewW, float previewH);
    void DrawCollimationOverlay();   // phase 187.1
    void DrawQualityGraph(float px, float pw, float ph);
    void DrawQualityGraphAt(float gx, float gy, float w, float h);   // phase 207.0: in a dock
    void DrawHistogramPanel(const raduk::core::AnalysisResult& a, bool valid,
                            float x, float y, float w, float h);
    // Phase 174.10: the focus figures and the temperature chart, one
    // readout in the lower right. right/bottom: its corner; w: its width;
    // topLimit: how high it may reach. Sets m_tempRect.
    // Phase 207.0: grow -- in a dock it fills the box it is given (the
    // plots take the spare height), where in a corner it is as short as
    // its contents. Sets m_carryFocus and m_carryTemps.
    void DrawTelemetryPanel(float right, float bottom, float w, float topLimit, bool grow = false);
    void FillPanelBg(float x, float y, float w, float h);
    void DrawPixelReadout(float px, float pw, float ph);
    void DrawViewReadouts(float px, float pw);               // phase 207.0c
    float TextW(IDWriteTextFormat* f, const std::wstring& t);   // 207.0c: cached width
    std::unordered_map<std::wstring, float> m_widthCache;   // 207.0c
    std::wstring m_readoutReport;                            // 207.0c: for the [VIEW] line
    void DrawDirectionRose(float px, float pw, float ph);
    raduk::sky::DirectionRose BuildRose() const;
    raduk::sky::SolveAge      PlateAge()  const;
    void DrawRubberBand();
    void DrawResetPopup();

    static bool HitTest(float x, float y, const D2D1_RECT_F& r) {
        return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
    }

    ID2D1HwndRenderTarget*  m_renderTarget  = nullptr;
    IDWriteFactory*         m_dwriteFactory = nullptr;
    PresentSink             m_presentSink;               // Phase 89 — share view

    // Phase 93: what the uploaded bitmap currently holds, so a pass
    // that would reproduce it exactly can skip the pixel work.
    uint64_t                m_lastFrameNumber = UINT64_MAX;
    uint64_t                m_lastPixelKey    = 0;
    bool                    m_haveUpload      = false;
    ID2D1Bitmap*            m_bitmap        = nullptr;   // CPU-path D2D bitmap
    ID2D1SolidColorBrush*   m_textBrush     = nullptr;
    ID2D1SolidColorBrush*   m_accentBrush   = nullptr;
    ID2D1SolidColorBrush*   m_dimBrush      = nullptr;
    ID2D1SolidColorBrush*   m_reticleBrush  = nullptr;
    ID2D1SolidColorBrush*   m_greenBrush    = nullptr;
    ID2D1SolidColorBrush*   m_amberBrush    = nullptr;
    ID2D1LinearGradientBrush* m_glowBrush   = nullptr;   // busy glow
    float                   m_busyGlow      = 0.0f;
    void DrawBusyGlow();
    ID2D1SolidColorBrush*   m_redBrush      = nullptr;
    ID2D1SolidColorBrush*   m_barBgBrush    = nullptr;  // frame bar background
    ID2D1SolidColorBrush*   m_barHiBrush    = nullptr;  // frame bar active button
    // Side-panel channel colours, cached rather than created per frame:
    // the histogram redraws three rows of bars at up to 30fps.
    ID2D1SolidColorBrush*   m_histRBrush    = nullptr;
    ID2D1SolidColorBrush*   m_histGBrush    = nullptr;
    ID2D1SolidColorBrush*   m_histBBrush    = nullptr;
    ID2D1SolidColorBrush*   m_panelBgBrush  = nullptr;  // translucent backing
    IDWriteTextFormat*      m_hudFont       = nullptr;
    IDWriteTextFormat*      m_titleFont     = nullptr;
    IDWriteTextFormat*      m_barFont       = nullptr;   // smaller font for frame bar


    uint8_t*                m_rgbBuffer     = nullptr;
    size_t                  m_rgbBufferSize = 0;
    int                     m_frameWidth    = 0;
    int                     m_frameHeight   = 0;

    bool                    m_showReticle   = false;
    ReticleShape            m_reticleShape  = ReticleShape::Crosshair;
    float                   m_reticleScale  = 0.35f;
    float                   m_reticleDX     = 0.0f;   // fraction of width
    float                   m_reticleDY     = 0.0f;   // fraction of height
    float                   m_reticleRot    = 0.0f;   // degrees
    ZoomMode                m_zoom          = ZoomMode::Fit;
    int                     m_viewHoldW = 0, m_viewHoldH = 0;   // 2026-11-24: FIT's scale held through a wide acquisition
    DebayerMode             m_debayerMode   = DebayerMode::Color;

    // ADC overlay
    double                  m_mountAltDeg   = -1.0;
    bool                    m_showADC       = true;

    // Clipping warning
    bool                    m_showClip      = false;
    float                   m_clipPct       = 0.0f;
    int                     m_clipFlash     = 0;

    // Snapshot notification (Phase 22)
    std::wstring            m_snapMsg;
    int                     m_snapTimer     = 0;

    // RGB Align (Phase 23)
    bool                    m_rgbAlignEnabled = false;
    int                     m_rgbAlignManual  = 0;     // user fine-tune ±20px
    int                     m_rgbAlignShift   = 0;     // last applied shift (for HUD)

    // Pixel Value Readout (Phase 24)
    bool                    m_pixelReadout  = false;
    bool                    m_pixelLocked   = false;
    float                   m_pixelHoverX   = 0.0f;
    float                   m_pixelHoverY   = 0.0f;

    // Pixel position readout + directional rose (Phase 47b)
    raduk::sky::PlateSolution m_plate;
    unsigned long long      m_plateAtMs     = 0;
    double                  m_fieldRotRate  =
        raduk::sky::DefaultFieldRotationDegPerHour();
    sharpness::StarFigure   m_starFigure{};   // phase 95
    CollimationFigure       m_collimation{};  // phase 187.1
    sharpness::FocusFigure  m_focusFigure{};  // 2026-11-15
    bool                    m_roseOn        = true;
    bool                    m_hasJog        = false;
    float                   m_jogEx = 0.0f, m_jogEy = 0.0f;
    float                   m_jogNx = 0.0f, m_jogNy = 0.0f;

    // Display FX (Phase 25)
    DisplayFX               m_displayFX     = DisplayFX::Normal;
    // Stack accumulator — uint32 per channel to avoid overflow
    static constexpr int    FX_STACK_MAX    = 10;
    uint8_t*                m_fxFrames[FX_STACK_MAX] = {}; // circular history of RGB frames
    uint32_t*               m_fxAccum       = nullptr;     // running sum (R,G,B per pixel)
    int                     m_fxHead        = 0;           // next slot to write
    int                     m_fxFilled      = 0;           // how many slots valid
    int                     m_fxN           = 0;           // current stack depth (3/5/10)
    // Phase 74 quick-look stacker. The stacker owns no pixels; these
    // buffers and their teardown stay here, in SetFrameSize.
    raduk::core::QuickLookStacker m_ql;
    std::vector<uint8_t>    m_fxStackBuf;                  // last composed stack, as shown (sharpened)
    // Phase 183.1b: the live stack itself, 16-bit superpixels, sub-pixel registered.
    raduk::core::livestack::LiveStack m_live;
    std::vector<uint16_t>   m_live16;
    std::vector<float>      m_liveFrame, m_liveSharp;
    std::vector<uint8_t>    m_liveMean8;                   // unsharpened, for the score
    int                     m_sharpen = 0;                 // 0 off .. 3 high
    unsigned long long      m_liveSharpenedAt = 0;
    bool                    m_liveExponential = false;
    float                   m_liveAlpha = 0.1f;
    bool                    m_haveCustomGains = false;
    raduk::core::livestack::Gains m_customGains = raduk::core::livestack::NeutralGains();
    raduk::core::livestack::Gains SharpenGains() const {
        if (m_sharpen == 3 && m_haveCustomGains) return m_customGains;
        return raduk::core::livestack::PresetGains(m_sharpen);
    }
    float                   m_qlLive        = 0.0f;        // live frame score
    float                   m_qlStack       = 0.0f;        // composed stack score
    const char*             m_qlReason      = "";          // why a frame was skipped
    raduk::core::DetailResult m_detail;                     // phase 185.1
    raduk::core::DetailRunStack m_detailRun;                // phase 185.1b
    bool                    m_runDetailWanted = false;      // phase 185.1b: a run is recording
    std::wstring            m_seeingText;                   // phase 188.1
    std::wstring            m_grsText;                      // phase 225
    std::wstring            m_aircraftText;                 // phase 204.2
    bool                    m_aircraftCrossing = false;
    bool                    m_grsStale = false;
    raduk::core::focushud::Readout m_focusHud;              // phase 174.7, 174.10
    // Phase 174.10: widths measured once per update, not once per frame.
    struct PanelWidths {
        std::vector<std::pair<float, float>> lines;          // each line's full and short width
        std::vector<std::pair<float, float>> keys[3];        // per lane: "KEY reading" and "KEY"
        float range[3] = {0, 0, 0};                          // per lane: the range label
        float span = 0;                                      // "last 25 min" (unused since 207.0)
        std::wstring spanText;
        float clock = 0;                                     // 207.0: "00:00" in the axis font
    } m_panelW;
    ID2D1SolidColorBrush*   m_seriesBrush   = nullptr;     // 174.10: recoloured per line
    double                  m_detArcsecPx   = 0.0;
    double                  m_detApertureMm = 0.0;
    std::chrono::steady_clock::time_point m_detLast{};

    // Night Vision Mode (Phase 26)
    bool                    m_nightVision   = false;
    const raduk::core::CalibrationFrames* m_cal = nullptr;
    bool                    m_calEnabled    = true;
    bool                    m_stretchOn     = false;
    bool                    m_stretchAuto   = false;   // phase 140.3
    int                     m_black         = 0;
    int                     m_white         = 255;
    bool                    m_calApplied    = false;
    std::vector<uint8_t>    m_calBuf;

    // Single-Channel Display Mode (Phase 38)
    ChannelMode             m_channelMode   = ChannelMode::All;

    // Ghost Frame Overlay (Phase 29)
    // Stores a snapshot of m_rgbBuffer at the moment CaptureGhost() is called.
    // Blended at 50% opacity over the live frame for framing reference.
    uint8_t*                m_ghostFrame    = nullptr;
    size_t                  m_ghostFrameSize= 0;
    int                     m_ghostW        = 0;
    int                     m_ghostH        = 0;
    bool                    m_ghostEnabled  = false;

    // Quality bar graph (Phase 25a)
    static constexpr int    QUAL_HISTORY    = 200; // ~5s at 40fps
    float                   m_qualHistory[200] = {};
    int                     m_qualHead      = 0;
    int                     m_qualCount     = 0;
    bool                    m_showOverlays = true;
    bool                    m_showQualityGraph = true; // on by default

    // Last drawn frame rect — used for hit testing frame bar clicks
    D2D1_RECT_F             m_lastDestRect  = {};
    bool                    m_hasLastRect   = false;

    // Full preview region — frame bar spans this, not just the image rect.
    // Updated every RenderFrame call so DrawFrameBar always uses current extents.
    float                   m_lastPreviewX  = 0;
    float                   m_lastPreviewW  = 0;
    float                   m_lastPreviewH  = 0;

    // HUD status line rect — clickable to show reset popup
    D2D1_RECT_F             m_hudStatusRect  = {};
    D2D1_RECT_F             m_btnResetMax    = {};
    bool                    m_showResetPopup = false;

    bool                    m_goToPanelVisible = false;
    bool                    m_skyMapVisible    = false;
    int                     m_acqStage  = 0;
    bool                    m_lockReady = false;
    bool                    m_roiReady  = false;

    std::function<void(int,int,int,int)> m_onROIChange;

    // ROI rubber-band selection state
    enum class DragState { Idle, Dragging, Confirming };
    DragState               m_dragState     = DragState::Idle;
    float                   m_dragStartX    = 0;
    float                   m_dragStartY    = 0;
    float                   m_dragCurX      = 0;
    float                   m_dragCurY      = 0;
    // v1.1.1: last-frame hold — preview redraws the newest frame between
    // camera deliveries instead of flashing NO SIGNAL (see RenderFrame)
    static constexpr int    HOLD_TIMEOUT_MS = 2000;
    std::vector<uint8_t>    m_holdBuf;
    int                     m_holdW = 0, m_holdH = 0;
    uint8_t                 m_holdDepth = 8;
    std::chrono::steady_clock::time_point m_holdTime{};

    bool                    m_roiAutoApplyPending = false; // Phase 56 (G2)
    int                     m_pendingROIW   = 0;
    int                     m_pendingROIH   = 0;
    int                     m_pendingROIX   = 0;
    int                     m_pendingROIY   = 0;
    std::chrono::steady_clock::time_point m_confirmTime;

    int                     m_maxSensorW    = 3840;   // until SetSensorMax (phase 149.0)
    int                     m_maxSensorH    = 2160;
    int                     m_sensorW       = 3840;
    int                     m_sensorH       = 2160;
};

} // namespace raduk::gui
