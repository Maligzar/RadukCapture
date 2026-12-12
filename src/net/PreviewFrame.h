#pragma once
// ============================================================
// PreviewFrame.h -- B3
//
// The dashboard's preview canvas sat black from the first public
// release until 2026-10-25: nothing drew into it and the app sent no
// image at all. This is the pixel half of the fix: a raw frame in, a
// small 8-bit BGR picture out, cheap enough to run on the render loop
// once or twice a second. PreviewStreamer does the rest -- JPEG and
// sending -- on a thread of its own.
//
// Decisions worth knowing (revised 2026-12-12, the "sharper feed"):
//
//   A CROP COMES AT ITS OWN SIZE. A frame no wider than the limit is
//   debayered bilinearly, one output pixel per sensor pixel, so a
//   640x480 planet crop reaches the dashboard at 640x480. Until this
//   change it arrived at 320x240, one pixel per 2x2 cell.
//
//   A BIGGER FRAME IS AVERAGED, NOT SAMPLED. Above the limit each
//   output pixel is the mean of a step x step block of Bayer cells.
//   The first version read one cell per output pixel to save time; at
//   2 Hz the whole frame is cheap enough (16 MB of RAW16 at the full
//   sensor, 33 MB a second) and the mean shows the planet without the
//   aliased noise.
//
//   LEVELLED FROM 16 BITS. The brightness is chosen and applied before
//   anything is cut to 8 bits, so a dim RAW16 planet stretched up to
//   white keeps smooth tones instead of the bands that 8-bit steps make.
//   For 8-bit input the level and the mapping are exactly as before.
//
//   AUTO-LEVELLED. A planet on a dark sky in raw 8 bits is a dim smudge
//   at whatever exposure the histogram wants. The 99.9th percentile of
//   the preview is stretched to white, as the eye wants for framing. It
//   is a monitoring picture, not data: raw frames never cross the
//   network, and nothing here changes what is recorded.
//
// It runs on the render loop, twice a second and only while a dashboard
// is subscribed, never on the capture thread.
//
// Pure arithmetic, no Windows: tests/preview_frame.cpp gates it.
// ============================================================

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace raduk::net {

struct PreviewImage {
    int width  = 0;
    int height = 0;
    std::vector<uint8_t> bgr;   // width * height * 3, top row first
    int levelFrom = 0;          // the 8-bit value stretched to 255
};

// The widest picture sent. 1280 lets the common crops (up to 1280x960)
// arrive at their own size and the full sensor at 960x540. At JPEG
// quality 0.9 a real planet frame is tens of KB, a few hundred KB a
// second at most on the home network.
constexpr int kPreviewMaxWidth = 1280;

// `data` is one raw frame: 8 bits a pixel, or 16 left-aligned bits (the
// SDK's RAW16), little-endian. `bayer` true means RGGB, which is what
// the ASI678MC and the emulator deliver; false treats it as mono.
// Returns false, and leaves `out` empty, for a frame too small to
// make a picture of or with a bit depth it does not know.
inline bool DecimateFrame(const uint8_t* data, int w, int h, int bitDepth,
                          bool bayer, PreviewImage& out,
                          int maxWidth = kPreviewMaxWidth,
                          bool autoLevel = true)
{
    out = PreviewImage{};
    if (!data || w < 2 || h < 2 || maxWidth < 1) return false;
    if (bitDepth != 8 && bitDepth != 16) return false;

    const uint16_t* d16 = reinterpret_cast<const uint16_t*>(data);
    // Every sample as 16 bits, left-aligned like the SDK's RAW16, so 8-bit
    // input lands on exact multiples of 256 and gives the old picture.
    auto px = [&](int x, int y) -> uint32_t {
        const size_t i = (size_t)y * (size_t)w + (size_t)x;
        return bitDepth == 16 ? (uint32_t)d16[i] : ((uint32_t)data[i] << 8);
    };

    int ow = 0, oh = 0;
    std::vector<uint16_t> v16;   // ow * oh * 3, R G B, before levelling

    if (bayer && w <= maxWidth) {
        // Bilinear RGGB at full resolution. Edges reflect by two pixels,
        // which keeps the colour of the cell the reflection lands on.
        ow = w; oh = h;
        v16.resize((size_t)ow * oh * 3);
        auto rx = [&](int x) { return x < 0 ? -x : (x >= w ? 2 * (w - 1) - x : x); };
        auto ry = [&](int y) { return y < 0 ? -y : (y >= h ? 2 * (h - 1) - y : y); };
        auto at = [&](int x, int y) { return px(rx(x), ry(y)); };
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const uint32_t c = px(x, y);
                const uint32_t ortho = (at(x - 1, y) + at(x + 1, y) + at(x, y - 1) + at(x, y + 1) + 2) / 4;
                const uint32_t diag  = (at(x - 1, y - 1) + at(x + 1, y - 1) +
                                        at(x - 1, y + 1) + at(x + 1, y + 1) + 2) / 4;
                const uint32_t horiz = (at(x - 1, y) + at(x + 1, y) + 1) / 2;
                const uint32_t vert  = (at(x, y - 1) + at(x, y + 1) + 1) / 2;
                const bool ey = (y & 1) == 0, ex = (x & 1) == 0;
                uint32_t r, g, b;
                if (ey && ex)       { r = c;     g = ortho; b = diag;  }   // R
                else if (!ey && !ex){ r = diag;  g = ortho; b = c;     }   // B
                else if (ey)        { r = horiz; g = c;     b = vert;  }   // Gr
                else                { r = vert;  g = c;     b = horiz; }   // Gb
                uint16_t* o = &v16[((size_t)y * ow + x) * 3];
                o[0] = (uint16_t)r; o[1] = (uint16_t)g; o[2] = (uint16_t)b;
            }
        }
    } else {
        // Averaged blocks: 2x2 cells for Bayer, pixels for mono.
        const int cell  = bayer ? 2 : 1;
        const int gridW = w / cell;
        const int gridH = h / cell;
        if (gridW < 1 || gridH < 1) return false;
        const int step = (gridW + maxWidth - 1) / maxWidth;   // >= 1
        ow = gridW / step;
        oh = gridH / step;
        if (ow < 1 || oh < 1) return false;
        v16.resize((size_t)ow * oh * 3);
        const uint32_t nc = (uint32_t)step * (uint32_t)step;   // cells per block
        for (int oy = 0; oy < oh; ++oy) {
            for (int ox = 0; ox < ow; ++ox) {
                uint64_t sr = 0, sg = 0, sb = 0;   // 64-bit: no step can overflow it
                for (int cy = 0; cy < step; ++cy) {
                    const int y = (oy * step + cy) * cell;
                    for (int cx = 0; cx < step; ++cx) {
                        const int x = (ox * step + cx) * cell;
                        if (bayer) {
                            sr += px(x, y);
                            sg += px(x + 1, y) + px(x, y + 1);
                            sb += px(x + 1, y + 1);
                        } else {
                            const uint32_t m = px(x, y);
                            sr += m; sg += 2u * m; sb += m;
                        }
                    }
                }
                uint16_t* o = &v16[((size_t)oy * ow + ox) * 3];
                o[0] = (uint16_t)((sr + nc / 2) / nc);
                o[1] = (uint16_t)((sg + nc) / (2u * nc));
                o[2] = (uint16_t)((sb + nc / 2) / nc);
            }
        }
    }

    // 99.9th percentile of the brightest channel, on 4096 bins of the
    // 16-bit value. A floor of 16 (in 8-bit terms) keeps a frame of pure
    // noise from being stretched into a grey snowstorm that reads as a
    // target.
    const size_t n = (size_t)ow * oh;
    std::vector<uint32_t> hist(4096, 0);
    for (size_t i = 0; i < n; ++i) {
        const uint16_t* o = &v16[i * 3];
        ++hist[std::max(o[0], std::max(o[1], o[2])) >> 4];
    }
    const size_t keep = n - n / 1000;
    size_t acc = 0;
    uint32_t p16 = 0xFFF0;
    for (int v = 0; v < 4096; ++v) {
        acc += hist[v];
        if (acc >= keep) { p16 = (uint32_t)v << 4; break; }
    }
    const uint32_t level16 = std::max<uint32_t>(p16, 16u << 8);

    out.width = ow;
    out.height = oh;
    out.bgr.resize(n * 3);
    const bool stretch = autoLevel && level16 < (255u << 8);
    out.levelFrom = stretch ? (int)(level16 >> 8) : 255;
    for (size_t i = 0; i < n; ++i) {
        const uint16_t* s = &v16[i * 3];
        uint8_t* o = &out.bgr[i * 3];
        for (int k = 0; k < 3; ++k) {
            const uint32_t v = s[k];
            const uint32_t m = stretch
                ? std::min<uint32_t>(255u, (v * 255u + level16 / 2) / level16)
                : (v >> 8);
            o[2 - k] = (uint8_t)m;   // R G B in, B G R out
        }
    }
    return true;
}

} // namespace raduk::net
