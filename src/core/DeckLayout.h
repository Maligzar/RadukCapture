#pragma once
// ============================================================
// DeckLayout.h -- phase 212.0: where the telemetry deck puts things
//
// One window for what were four on the spare screen (Histogram, Sharpness,
// Focus and temperature, Status), sized for a screen of its own, full
// screen with F11, from 1280x720 to 4K. The owner, 2026-12-20: "Upscale for
// being able to view when you don't have any object viewer on the screen."
//
//   +-------------------------------------------------------------+
//   | header: clock, REC and its timer, the target, FPS, WRITE    |
//   +---------------------------------------+---------------------+
//   | FOCUS AND TEMPERATURE (3D)            | SKY AND MOUNT (3D)  |
//   |  the dock's lanes, as ribbons         |  the dome, the tube |
//   |  over the night                       |  and its trail      |
//   +--------------+-----------+------------+---------------------+
//   | HISTOGRAM    | SHARPNESS | CAPTURE: buffer, retro, disk,    |
//   | waterfall    | and seeing|  FPS, write, frames, lost         |
//   +--------------+-----------+----------------------------------+
//
// Under 1000 wide the top row stacks (the sky under the ribbons) and the
// bottom row keeps three across. A scene picked with its number (1-5) takes
// the whole body; 0 or Esc brings the deck back. The type grows with the
// window (the short side over 1080), never under the dock's 14 px, so it
// reads across a room. Pure, so tests/telemetry_deck.cpp proves nothing
// overlaps and everything stays inside at every size.
// ============================================================

#include <algorithm>
#include <cmath>

namespace raduk::core::decklayout {

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    float R() const { return x + w; }
    float B() const { return y + h; }
    bool Empty() const { return w <= 0.5f || h <= 0.5f; }
    bool Overlaps(const Box& o) const {
        return !Empty() && !o.Empty() && x < o.R() - 0.5f && o.x < R() - 0.5f && y < o.B() - 0.5f && o.y < B() - 0.5f;
    }
};

enum Scene { Ribbons = 0, Sky = 1, Waterfall = 2, Sharpness = 3, Capture = 4, kScenes = 5 };

inline const wchar_t* SceneTitle(int s) {
    switch (s) {
        case Ribbons:   return L"FOCUS AND TEMPERATURE";
        case Sky:       return L"SKY AND MOUNT";
        case Waterfall: return L"HISTOGRAM";
        case Sharpness: return L"SHARPNESS AND SEEING";
        case Capture:   return L"CAPTURE";
        default:        return L"";
    }
}

struct Layout {
    Box header;
    Box scene[kScenes];     // an empty box is a scene not shown (zoomed away)
    float textPx = 14.0f;   // body text
    float titlePx = 13.0f;  // a scene's title
    float bigPx = 28.0f;    // the capture numbers and the header clock
    float gap = 10.0f;
    float pad = 10.0f;      // inside a scene, before its title
    bool stacked = false;
};

// zoom: -1 for the whole deck, else the one scene.
inline Layout Decide(float W, float H, int zoom = -1) {
    Layout L;
    const float k = (std::max)(1.0f, (std::min)(W / 1920.0f, H / 1080.0f) * 1.0f);
    const float shortK = (std::min)(W, H) / 1080.0f;
    L.textPx  = std::round((std::max)(14.0f, 17.0f * (std::max)(shortK, 0.8f)));
    L.titlePx = std::round((std::max)(13.0f, 15.0f * (std::max)(shortK, 0.8f)));
    L.bigPx   = std::round((std::max)(24.0f, 40.0f * (std::max)(shortK, 0.6f)));
    L.gap = std::round(10.0f * k);
    L.pad = std::round(10.0f * k);
    const float g = L.gap;
    const float headH = std::round((std::max)(44.0f, L.bigPx * 1.6f));
    L.header = { g, g, (std::max)(0.0f, W - 2 * g), headH };
    const float top = L.header.B() + g;
    const Box body{ g, top, (std::max)(0.0f, W - 2 * g), (std::max)(0.0f, H - top - g) };
    if (body.Empty()) return L;

    if (zoom >= 0 && zoom < kScenes) {
        L.scene[zoom] = body;
        return L;
    }

    L.stacked = W < 1000.0f;
    if (!L.stacked) {
        const float topH = std::round(body.h * 0.60f);
        const float botH = body.h - topH - g;
        const float leftW = std::round(body.w * 0.64f);
        L.scene[Ribbons] = { body.x, body.y, leftW, topH };
        L.scene[Sky] = { body.x + leftW + g, body.y, body.w - leftW - g, topH };
        const float wfW = std::round(body.w * 0.33f);
        const float shW = leftW - wfW - g;
        L.scene[Waterfall] = { body.x, body.y + topH + g, wfW, botH };
        L.scene[Sharpness] = { body.x + wfW + g, body.y + topH + g, shW, botH };
        L.scene[Capture] = { body.x + leftW + g, body.y + topH + g, body.w - leftW - g, botH };
    } else {
        const float h1 = std::round(body.h * 0.38f), h2 = std::round(body.h * 0.30f);
        const float h3 = body.h - h1 - h2 - 2 * g;
        L.scene[Ribbons] = { body.x, body.y, body.w, h1 };
        const float half = std::round((body.w - g) * 0.5f);
        L.scene[Sky] = { body.x, body.y + h1 + g, half, h2 };
        L.scene[Capture] = { body.x + half + g, body.y + h1 + g, body.w - half - g, h2 };
        L.scene[Waterfall] = { body.x, body.y + h1 + h2 + 2 * g, half, h3 };
        L.scene[Sharpness] = { body.x + half + g, body.y + h1 + h2 + 2 * g, body.w - half - g, h3 };
    }
    return L;
}

// The big numbers' size in a scene of this width: the deck's, but never so
// big that "3840x2160" outgrows a quarter of the scene.
inline float BigPxFor(const Layout& L, float viewW) {
    return std::round((std::max)(L.textPx * 1.2f, (std::min)(L.bigPx, viewW / 24.0f)));
}

// The 3D area of a scene: under its title row.
inline Box ViewOf(const Layout& L, const Box& s) {
    const float t = L.pad + L.titlePx * 1.5f;
    return { s.x, s.y + t, s.w, (std::max)(0.0f, s.h - t) };
}

}  // namespace raduk::core::decklayout
