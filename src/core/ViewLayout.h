#pragma once
// ============================================================
//  ViewLayout.h -- phase 207.0: where the image and the instruments go
//
//  The owner, 2026-12-19: "I want the UI improved. With all of the changes
//  the view and telemetry data can be shifted around to allow more of the
//  view field to be available. There is also repeating of telemetry data
//  that we should have removed."
//
//  Until now the image was fitted inside fixed margins (36 above, 30
//  below) and centred, so a frame of another shape than the preview left
//  two dark bands, one each side, while the histogram, the sharpness graph
//  and the telemetry panel floated over the image itself. This decides,
//  once per pass, where everything goes:
//
//    DockBottom  the fitted image leaves at least kDockMinH of letterbox.
//                The image moves to the top of the preview, all of the
//                spare height becomes one instrument band along the bottom
//                (histogram and sharpness on the left, telemetry on the
//                right), and nothing is drawn over the image.
//    DockRight   the same with spare width: a column on the right.
//    Overlay     no spare room (or a zoom that fills the view): the
//                instruments float in the corners, as before.
//
//  207.0b, the owner after a slew changed the ROI to 640x480 and the view
//  fell back to the corners: "make sure the changes to the UI persist." So
//  the dock no longer depends on the frame's shape. Whenever the preview
//  can hold one, there is a band (at least kDockStdH) or a column (at least
//  kDockStdW), whichever leaves the image larger, and the image is fitted
//  into the room left. Spare letterbox beyond that still goes to the dock,
//  so a frame that leaves room is drawn exactly as large as before. A zoom
//  is centred in the same room. Only a preview too small for any dock, or
//  U, puts the instruments back in the corners.
//
//  Pure: numbers in, boxes out. tests/view_layout.cpp holds it to that.
// ============================================================

#include <algorithm>
#include <cmath>

namespace raduk::core::viewlayout {

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    bool  Empty() const { return w <= 0.0f || h <= 0.0f; }
    float R() const { return x + w; }
    float B() const { return y + h; }
    bool  Overlaps(const Box& o) const {
        return !Empty() && !o.Empty() && x < o.R() && o.x < R() && y < o.B() && o.y < B();
    }
};

enum class Mode { Overlay, DockBottom, DockRight };

inline const char* ModeName(Mode m) {
    return m == Mode::DockBottom ? "dock-bottom" : m == Mode::DockRight ? "dock-right" : "overlay";
}

// The sizes the instruments need. The histogram and sharpness boxes are the
// sizes the preview has always drawn them at.
// 207.0c: the tool row. The view buttons (COLOR, RETICLE, CLIP, GHOST) sit
// at the preview's top left (gui/ToolbarStrip.h: 8 + 28); with the image
// starting at 8 (207.0) they sat on it. The row is theirs and the view
// states' chips', so the image starts under it again.
constexpr float kTop       = 36.0f;    // the tool row, above a fitted image (207.0 had 8)
constexpr float kToolBtnsW = 232.0f;   // the view buttons' width, with their margin
constexpr float kBottom    = 8.0f;     // below one (was 30)
constexpr float kInset     = 8.0f;     // inside a dock
constexpr float kGap       = 8.0f;     // between two instruments
constexpr float kLeftColW  = 304.0f;   // the histogram and sharpness column
constexpr float kHistH     = 104.0f;
constexpr float kQualH     = 72.0f;    // 207.0b: three label rows fit (was 56; RUN AF ran out of the box)
constexpr float kFramesH   = 20.0f;    // the FRAMES, FPS and write-speed line
constexpr float kInfoH     = 48.0f;    // 207.0c: three info lines (SEEING, LIVE/STACK, DETAIL)
// 207.0b: kept clear at the foot of a band. The owner's screen showed the
// bottom ~16 of the preview hidden (FRAMES cut in half at an 8 inset); the
// corner layout always kept its lowest line 24 up, so the band does too.
constexpr float kFoot      = 26.0f;
constexpr float kDockMinH  = 150.0f;   // (207.0) the least letterbox worth a band
constexpr float kDockMaxH  = 360.0f;
constexpr float kDockMinW  = 300.0f;
constexpr float kDockMaxW  = 560.0f;
constexpr float kTeleMinW  = 340.0f;
// 207.0b: the band and column the view always keeps, whatever the frame:
// the left column's histogram, sharpness graph and FRAMES line with the
// insets, and a column that holds the panel with its keys under the plots.
constexpr float kDockStdH  = 294.0f;   // 207.0c: with the info lines (was 244)
constexpr float kDockStdW  = 400.0f;
constexpr float kImageMin  = 240.0f;   // a dock that leaves less image than this is not worth it

struct Input {
    float pw = 0, ph = 0;          // the preview, DIPs
    float fitW = 0, fitH = 0;      // the image at FIT inside the full area (0: no frame)
    bool  fit = true;              // the zoom is FIT (207.0b: a zoom keeps the dock too)
    bool  overlays = true;         // U has not hidden the instruments
    // 207.0b, optional: the frame, and the frame FIT's scale is held for
    // (2026-11-24: a wide acquisition keeps the scale of the frame before
    // it). When given, every fit scales by the held frame and draws this one.
    float frameW = 0, frameH = 0, holdW = 0, holdH = 0;
    // 207.0b: the dock last pass. A band stays a band (and a column a
    // column) through an ROI change unless the other gives the image a
    // quarter more room, so the view does not jump between them on a slew.
    Mode  prefer = Mode::Overlay;
};

struct Layout {
    Mode mode = Mode::Overlay;
    Box  area;                     // where the image is centred
    Box  image;                    // the fitted image (FIT only)
    Box  dock;                     // the band or column, empty in Overlay
    Box  hist, qual, frames, tele; // the instruments' boxes in a dock
    Box  info;                     // 207.0c: the measurements' lines, under FRAMES
    Box  toolRow;                  // 207.0c: the view states' chips, right of the view buttons
    float labelRight = 0;          // the right edge the top-right labels align to
};

// The area a FIT image is fitted into: the whole preview less the margins.
inline Box FitArea(float pw, float ph) {
    return Box{ 0.0f, kTop, pw, (std::max)(1.0f, ph - kTop - kBottom) };
}

// The size of a frame of fw x fh at FIT inside a box of aw x ah.
inline void FitSize(float fw, float fh, float aw, float ah, float& w, float& h) {
    w = h = 0.0f;
    if (fw <= 0 || fh <= 0 || aw <= 0 || ah <= 0) return;
    const float s = (std::min)(aw / fw, ah / fh);
    w = fw * s; h = fh * s;
}

inline Box Centred(const Box& a, float w, float h) {
    return Box{ a.x + (a.w - w) * 0.5f, a.y + (a.h - h) * 0.5f, w, h };
}

inline Layout Decide(const Input& in) {
    Layout L;
    const Box full = FitArea(in.pw, in.ph);
    L.area = full;
    L.labelRight = in.pw;
    L.toolRow = Box{ kToolBtnsW, 0.0f, (std::max)(0.0f, in.pw - kToolBtnsW - 8.0f), kTop };
    const bool haveImage = in.fitW > 0.0f && in.fitH > 0.0f;
    if (haveImage) L.image = Centred(full, in.fitW, in.fitH);
    if (!haveImage || !in.overlays) return L;

    // The image's shape, and what it would be at FIT in a box.
    const float fw = in.fitW, fh = in.fitH;
    auto fitIn = [&](float aw, float ah, float& w, float& h) {
        if (in.frameW > 0 && in.frameH > 0) {
            const float rw = in.holdW > 0 ? in.holdW : in.frameW, rh = in.holdH > 0 ? in.holdH : in.frameH;
            const float sc = (aw > 0 && ah > 0) ? (std::min)(aw / rw, ah / rh) : 0.0f;
            w = in.frameW * sc; h = in.frameH * sc;
            return;
        }
        FitSize(fw, fh, aw, ah, w, h);
    };

    // A band: the spare height when there is enough, else the standard band,
    // and the image fitted above it.
    const float spareH = full.h - fh;
    float bandH = (std::min)(kDockMaxH, (std::max)(kDockStdH, spareH + kBottom - kGap * 0.5f));
    float bw = 0, bh = 0;
    fitIn(in.pw, in.ph - bandH - kTop - kGap * 0.5f, bw, bh);
    const bool bottomOk = in.pw >= kLeftColW + kTeleMinW + 3.0f * kInset && bh >= kImageMin;

    // A column: the same with width.
    const float spareW = full.w - fw;
    float colW = (std::min)(kDockMaxW, (std::max)(kDockStdW, spareW - kGap * 0.5f));
    float cw = 0, ch = 0;
    fitIn(in.pw - colW - kGap * 0.5f, full.h, cw, ch);
    const bool rightOk = in.ph >= kHistH + kQualH + kFramesH + 220.0f && cw >= kImageMin;

    // Whichever leaves the larger image; the band on a tie (its plots are
    // wider, which is what a time axis wants).
    float bias = 0.98f;                                     // a tie goes to the band
    if (in.prefer == Mode::DockBottom) bias = 1.0f / 1.25f; // keep the band unless the column is 25% better
    if (in.prefer == Mode::DockRight)  bias = 1.25f;        // keep the column unless the band is
    const bool useBottom = bottomOk && (!rightOk || bw * bh >= cw * ch * bias);
    if (useBottom) {
        L.mode = Mode::DockBottom;
        L.dock = Box{ 0.0f, in.ph - bandH, in.pw, bandH };
        L.area = Box{ 0.0f, kTop, in.pw, (std::max)(1.0f, L.dock.y - kTop - kGap * 0.5f) };
        L.image = Centred(L.area, bw, bh);
        // Left column: histogram, then sharpness, then the FRAMES line right
        // under them (207.0b, the owner: "we can move frames up").
        const float top = L.dock.y + kInset, bot = L.dock.B() - kFoot;
        L.hist = Box{ kInset, top, kLeftColW, (std::min)(kHistH, bot - top) };
        float y = L.hist.B() + kGap;
        if (y + kQualH + 4.0f + kFramesH <= bot) { L.qual = Box{ kInset, y, kLeftColW, kQualH }; y = L.qual.B() + 4.0f; }
        if (y + kFramesH <= bot) { L.frames = Box{ kInset, y, kLeftColW, kFramesH }; y = L.frames.B() + 2.0f; }
        if (y + 16.0f <= bot) L.info = Box{ kInset, y, kLeftColW, (std::min)(kInfoH, bot - y) };
        const float tx = kInset + kLeftColW + kGap * 1.5f;
        L.tele = Box{ tx, top, in.pw - tx - kInset, bot - top };
        return L;
    }
    if (rightOk) {
        L.mode = Mode::DockRight;
        L.dock = Box{ in.pw - colW, 0.0f, colW, in.ph };
        L.area = Box{ 0.0f, kTop, (std::max)(1.0f, L.dock.x - kGap * 0.5f), full.h };
        L.image = Centred(L.area, cw, ch);
        L.labelRight = L.dock.x;
        L.toolRow.w = (std::max)(0.0f, L.dock.x - kToolBtnsW - 8.0f);
        const float x = L.dock.x + kInset, w = colW - 2.0f * kInset;
        // The histogram and sharpness at their own width, the FRAMES line
        // under them, the telemetry the rest of the column.
        const float cwid = (std::min)(w, kLeftColW);
        L.hist = Box{ x, 8.0f, cwid, kHistH };
        L.qual = Box{ x, L.hist.B() + kGap, cwid, kQualH };
        L.frames = Box{ x, L.qual.B() + 4.0f, cwid, kFramesH };
        L.info = Box{ x, L.frames.B() + 2.0f, w, kInfoH };
        L.tele = Box{ x, L.info.B() + kGap, w, in.ph - (L.info.B() + kGap) - kFoot };
        return L;
    }
    return L;
}

// 207.0b: every box of a layout inside the preview, for the [VIEW] log line
// a scenario can check ("clipped" when one is not).
inline bool AllInside(const Layout& L, float pw, float ph) {
    auto in = [&](const Box& b) {
        return b.Empty() || (b.x >= -0.5f && b.y >= -0.5f && b.R() <= pw + 0.5f && b.B() <= ph + 0.5f);
    };
    return in(L.dock) && in(L.hist) && in(L.qual) && in(L.frames) && in(L.tele) && in(L.info) && in(L.toolRow) &&
           (L.mode == Mode::Overlay || in(L.image));
}

} // namespace raduk::core::viewlayout
