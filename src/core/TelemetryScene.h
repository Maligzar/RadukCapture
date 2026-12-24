#pragma once
// ============================================================
// TelemetryScene.h -- phase 212.0: the telemetry deck's five scenes
//
// The owner, 2026-12-20: "The external temp focus and other telemetry
// panels that I display on the monitor need to be combined now into one
// telemetry panel. It should be high quality with 3d graphics ... Take the
// UI panel changes as the baseline and then upscale for being able to view
// when you don't have any object viewer on the screen. Be creative."
//
// So the deck's data IS the dock's (core/FocusHud.h's Panel, phase 207.0):
// the same three lanes, the same series in the same colours, the same keys
// and readings, the same clock. Nothing is relabelled. In particular every
// temperature slot the dock shows is shown here under the same name, with
// no "inferred" word on it: the owner, 2026-12-19, "leave the sensor data
// there and do not label it as inferred. We do that in the database ...
// For a user we present this in a way they can consume it to make their own
// decisions." What changes is the size and the depth:
//
//   RIBBONS    the FOCUS, TEMP and AIR lanes as lit curtains standing on a
//              floor, one row per line, the clock along the floor, each AF
//              run and keeper move a sheet of light through every row;
//   SKY        the sky as a dome seen from the north (the planets are in
//              the south from here), the tube a beam to where the mount
//              says it points, and the last half hour of where it pointed
//              as a trail on the dome (a stick-slip or a creep shows as a
//              kink or a drift in it);
//   WATERFALL  the histogram, once a second for a minute, newest in front,
//              as a landscape; clipping in red;
//   SHARPNESS  the live sharpness and the seeing in arcseconds over ten
//              minutes, as two ribbons on the same clock;
//   CAPTURE    the write buffer and the retro ring as glass tanks filling,
//              beside the numbers that matter across a room.
//
// Each scene draws into an r3d::Canvas and returns its text as labels at
// canvas pixels, which the window draws sharp with DirectWrite. Pure: the
// bench test draws every scene and the mock-ups are these pixels.
// ============================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

#include "Raster3D.h"
#include "FocusHud.h"
#include "DeckLayout.h"

namespace raduk::core::deckscene {

using namespace raduk::core::r3d;
namespace fh = raduk::core::focushud;

// ── What the deck is fed ────────────────────────────────────────────
struct HistRow {
    std::array<uint8_t, 128> v{};   // 0..255, a log scale, 128 bins across
    float clipPct = 0.0f;           // share of pixels at the top
    // 2026-12-23 (the owner: "make the HISTOGRAM panel show red, green and
    // blue channels"): the colour camera's three channels, on one shared
    // log scale so their heights compare. rgb false: luminance only (v).
    bool rgb = false;
    std::array<uint8_t, 128> r{}, g{}, b{};
    float clipR = 0.0f, clipG = 0.0f, clipB = 0.0f;
};

struct PoseSample {
    int64_t ms = 0;
    float altDeg = 0.0f, azDeg = 0.0f;
};

struct Capture {
    bool  streaming = false, recording = false;
    float fps = 0.0f;
    double writeMBs = -1.0;          // the last second's, -1 when not recording
    float bufferPct = 0.0f;
    int   bufferFrames = 0, bufferTotal = 0;
    bool  retroShow = false;
    float retroPct = 0.0f;
    std::wstring retroText;          // "RETRO 30 s"
    float writtenGB = 0.0f;          // this run
    int   framesLost = 0;
    uint64_t frames = 0;
    double elapsedSec = 0.0, remainingSec = -1.0;
    int roiW = 0, roiH = 0, bitDepth = 8;
    std::vector<float> writeHist;    // MB/s, one a second, oldest first (NaN: not recording)
    // 2026-12-23: the drive the recordings go to, as a third tank beside
    // the write buffer: its fill is the share in use, its text what is left.
    char   diskLetter = 0;           // 0: not known (no drive letter, or not scanned yet)
    double diskTotalGB = 0.0, diskFreeGB = 0.0;
    // 2026-12-24 (the owner: "shows all the drives on this panel but in the
    // background and brings forward the drive that is being filled up"):
    // every fixed drive the scan saw, the capture drive among them or not.
    struct Drive { char letter = 0; double totalGB = 0.0, freeGB = 0.0; };
    std::vector<Drive> drives;
};

// The capture drive's tank: how full it is, and its two lines of text.
struct DiskTank {
    bool show = false;
    float usedPct = 0.0f;
    std::wstring a, b;               // "E: 412 GB", "free of 931 GB"
    int warn = 0;                    // 0 fine, 1 under 100 GB free, 2 under 20 GB
};
inline std::wstring SizeText(double gb) {
    wchar_t s[32];
    if (gb >= 1000.0) std::swprintf(s, 32, L"%.2f TB", gb / 1000.0);
    else if (gb >= 100.0) std::swprintf(s, 32, L"%.0f GB", gb);
    else std::swprintf(s, 32, L"%.1f GB", gb);
    return s;
}
inline DiskTank DriveTank(char letter, double totalGB, double freeGBIn) {
    DiskTank t;
    if (letter == 0 || !(totalGB > 0.0)) return t;
    const double freeGB = (std::max)(0.0, (std::min)(totalGB, freeGBIn));
    t.show = true;
    t.usedPct = (float)(100.0 * (totalGB - freeGB) / totalGB);
    t.a = std::wstring(1, (wchar_t)letter) + L": " + SizeText(freeGB);
    t.b = L"free of " + SizeText(totalGB);
    // By what is left, not the share used: a big drive half full is fine,
    // 100 GB is about nine minutes at 190 MB/s.
    t.warn = freeGB < 20.0 ? 2 : freeGB < 100.0 ? 1 : 0;
    return t;
}
inline DiskTank DiskTankOf(const Capture& k) { return DriveTank(k.diskLetter, k.diskTotalGB, k.diskFreeGB); }

// 2026-12-24: the drives set back behind the tanks, in letter order: every
// one the scan saw but the capture drive, which stands in front. At most
// kBackDrives; the rest are counted in `more`.
constexpr int kBackDrives = 8;
struct BackRow { std::vector<DiskTank> tanks; int more = 0; };
inline BackRow BackDrivesOf(const Capture& k) {
    std::vector<Capture::Drive> ds;
    for (const auto& d : k.drives)
        if (d.letter && d.letter != k.diskLetter && d.totalGB > 0.0) ds.push_back(d);
    std::sort(ds.begin(), ds.end(), [](const Capture::Drive& a, const Capture::Drive& b) { return a.letter < b.letter; });
    BackRow r;
    for (const auto& d : ds) {
        if ((int)r.tanks.size() == kBackDrives) { ++r.more; continue; }
        r.tanks.push_back(DriveTank(d.letter, d.totalGB, d.freeGB));
    }
    return r;
}

struct Data {
    fh::Panel panel;                 // the dock's lanes (phase 207.0 baseline)
    int offsetMin = 0;               // local time, east of UTC, for the clocks
    std::deque<HistRow> hist;        // oldest first, one a second
    std::vector<float> sharp;        // %, one a second, oldest first, NaN a gap
    std::vector<float> seeing;       // arcsec, one a second, NaN a gap
    int64_t seriesEndMs = 0;         // when the newest sharp/seeing/write point was taken
    bool poseValid = false;
    float altDeg = 0.0f, azDeg = 0.0f, airmass = 0.0f;
    std::vector<PoseSample> trail;   // oldest first
    std::wstring seeingNow;          // "1.8\"", empty for none
    Capture cap;
    int64_t nowMs = 0;
};

// How a scene was turned by hand (a drag), added to its slow sway.
struct View {
    float yaw = 0.0f, pitch = 0.0f;
    bool sway = true;
};

enum class Align { Left, Center, Right };
enum class Size { Body, Small, Big };

struct Label {
    float x = 0, y = 0;              // canvas pixels: the text's left (or centre, right) and its top
    std::wstring text;
    uint32_t rgb = 0xE2E2DF;
    float alpha = 1.0f;
    Align align = Align::Left;
    Size size = Size::Body;
};

struct Out {
    std::vector<Label> labels;
    int tris = 0, lines = 0;
};

// The canvas pixels one display pixel is, and the body text's height in
// canvas pixels, so lines and label spacing keep their size at any scale.
struct Style {
    float px = 1.0f;          // canvas px per display px (the render scale)
    float textH = 17.0f;      // body text height, canvas px
    float smallH = 13.0f;
    float bigH = 28.0f;       // the capture numbers
};

// ── The look ──────────────────────────────────────────────────────
namespace look {
constexpr uint32_t Text   = 0xE2E2DF;
constexpr uint32_t Dim    = 0x8E9096;
constexpr uint32_t Accent = 0x8FA7C4;   // gui/Theme.h ACCENT: the one signal
constexpr uint32_t Warn   = 0xD9A441;
constexpr uint32_t Live   = 0x7DB38E;
constexpr uint32_t Fault  = 0xE5484D;
inline Rgba BgTop()    { return { 0.060f, 0.066f, 0.082f, 1.0f }; }
inline Rgba BgBottom() { return { 0.018f, 0.020f, 0.026f, 1.0f }; }
inline Rgba Floor()    { return { 0.085f, 0.095f, 0.115f, 1.0f }; }
inline Rgba Grid()     { return { 0.55f, 0.60f, 0.70f, 0.16f }; }
inline V3 Light()      { return Norm({ -0.4f, 0.9f, 0.6f }); }
}  // namespace look

inline float Sway(double tSec, double periodSec, float amp) {
    return amp * (float)std::sin(tSec * 6.283185307 / periodSec);
}

// Labels at one end of a set of rows overlap where lines end close
// together; push them apart in y, keeping their order.
// keepOrder: in the order given (the rows' order, back to front), not by
// height, so a lane's keys stay together under its name.
inline void Spread(std::vector<Label>& v, size_t from, float minGap, bool keepOrder = false) {
    if (v.size() <= from + 1) return;
    if (!keepOrder)
        std::sort(v.begin() + (long)from, v.end(), [](const Label& a, const Label& b) { return a.y < b.y; });
    for (size_t i = from + 1; i < v.size(); ++i) {
        // A lane's name (small, dim) gets a little more room above it.
        const float gap = v[i].size == Size::Small ? minGap * 1.35f : minGap;
        if (v[i].y < v[i - 1].y + gap) v[i].y = v[i - 1].y + gap;
    }
}

// ── A ribbon: one line of a lane, standing on the floor ───────────
struct Row {
    std::wstring key, now;           // "FOC", "65°F"
    uint32_t rgb = 0xFFFFFF;
    fh::Stroke stroke = fh::Stroke::Solid;
    const std::vector<float>* x = nullptr;   // 0..1
    const std::vector<float>* y = nullptr;   // 0..1, NaN a gap
    float z = 0.0f;
    int lane = 0;
};

struct RibbonGeom {
    float halfW = 5.0f, height = 2.4f;
};

inline void DrawRow(Canvas& c, const Row& r, const RibbonGeom& g, const Style& st) {
    const auto& xs = *r.x;
    const auto& ys = *r.y;
    const size_t n = (std::min)(xs.size(), ys.size());
    const bool solid = r.stroke == fh::Stroke::Solid;
    const Rgba base = FromRgb(r.rgb);
    const Rgba top = WithA(Shade(base, { 0, 0.2f, 1 }, look::Light(), 0.55f), solid ? 0.55f : 0.30f);
    const Rgba bot = WithA(Scale(base, 0.5f), 0.05f);
    auto X = [&](float f) { return -g.halfW + 2.0f * g.halfW * f; };
    std::vector<V3> line;
    line.reserve(n);
    for (size_t i = 0; i < n; ++i)
        line.push_back(std::isfinite(ys[i]) ? V3{ X(xs[i]), (std::max)(0.0f, ys[i]) * g.height, r.z }
                                            : V3{ X(xs[i]), NAN, r.z });
    // The curtain, under the line, fading to the floor.
    for (size_t i = 1; i < n; ++i) {
        const V3 a = line[i - 1], b = line[i];
        if (!std::isfinite(a.y) || !std::isfinite(b.y)) continue;
        c.Quad({ a.x, 0.0f, r.z }, { b.x, 0.0f, r.z }, b, a, bot, bot, top, top, /*zwrite*/ false);
    }
    // The line itself, and its glow underneath.
    const int on = r.stroke == fh::Stroke::Dash ? 3 : r.stroke == fh::Stroke::Dot ? 1 : 0;
    const int off = r.stroke == fh::Stroke::Dash ? 2 : r.stroke == fh::Stroke::Dot ? 1 : 0;
    c.Polyline(line, WithA(base, 0.22f), 6.0f * st.px, on, off);
    c.Polyline(line, WithA(Mix(base, { 1, 1, 1, 1 }, 0.15f), 1.0f), 2.2f * st.px, on, off);
    for (size_t i = n; i-- > 0;)
        if (std::isfinite(line[i].y)) { c.Glow(line[i], base, 3.0f * st.px, 11.0f * st.px); break; }
}

// The keys at the rows' right ends stand in one column (as the dock's side
// keys do), at the right-most end's x, each at its own line's height.
inline void KeyColumn(std::vector<Label>& v, size_t from, float gapPx) {
    float x = -1e9f;
    for (size_t i = from; i < v.size(); ++i) x = (std::max)(x, v[i].x);
    for (size_t i = from; i < v.size(); ++i) v[i].x = x + gapPx;
}

inline float LastFinite(const std::vector<float>& v, float dflt = NAN) {
    for (size_t i = v.size(); i-- > 0;) if (std::isfinite(v[i])) return v[i];
    return dflt;
}

// The floor under the rows: a slab per lane, the clock's lines across it,
// its labels along the front edge.
inline void DrawFloor(Canvas& c, Out& o, const RibbonGeom& g, float zBack, float zFront,
                      const std::vector<fh::Tick>& ticks, const Style& st) {
    const Rgba fl = look::Floor();
    const float m = 0.35f;
    c.Quad({ -g.halfW - m, 0, zBack - m }, { g.halfW + m, 0, zBack - m },
           { g.halfW + m, 0, zFront + m }, { -g.halfW - m, 0, zFront + m },
           Scale(fl, 0.75f), Scale(fl, 0.75f), fl, fl);
    auto X = [&](float f) { return -g.halfW + 2.0f * g.halfW * f; };
    for (const auto& t : ticks) {
        if (t.x < -0.001f || t.x > 1.001f) continue;
        c.Line({ X(t.x), 0.002f, zBack - m }, { X(t.x), 0.002f, zFront + m }, look::Grid(), 1.0f * st.px);
        if (t.x < 0.03f || t.x > 0.93f) continue;   // none so near an end that it meets "now" or the edge
        const P2 p = c.Project({ X(t.x), 0.0f, zFront + m + 0.15f });
        if (p.ok) o.labels.push_back({ p.x, p.y + 2.0f * st.px, t.label, look::Dim, 1.0f, Align::Center, Size::Small });
    }
    // "now": the right edge, a frame standing up.
    c.Line({ g.halfW, 0.002f, zBack - m }, { g.halfW, 0.002f, zFront + m }, WithA(FromRgb(look::Accent), 0.55f), 1.5f * st.px);
    c.Line({ g.halfW, 0.0f, zBack - m }, { g.halfW, g.height * 1.05f, zBack - m }, WithA(FromRgb(look::Accent), 0.30f), 1.0f * st.px);
    const P2 n = c.Project({ g.halfW, 0.0f, zFront + m + 0.15f });
    if (n.ok) o.labels.push_back({ n.x, n.y + 2.0f * st.px, L"now", look::Accent, 1.0f, Align::Center, Size::Small });
}

// ── 1. FOCUS AND TEMPERATURE ─────────────────────────────────────
inline Out DrawRibbons(Canvas& c, const Data& d, double tSec, const View& v, const Style& st) {
    Out o;
    c.ResetCounts();
    c.Clear(look::BgTop(), look::BgBottom());
    const fh::Panel& p = d.panel;
    std::vector<Row> rows;
    const fh::Lane* lanes[3] = { &p.focus, &p.temp, &p.air };
    const float ROW = 0.9f, LANEGAP = 0.7f;
    float z = 0.0f;
    std::vector<std::pair<int, float>> laneZ;   // lane index, its first row's z
    for (int li = 0; li < 3; ++li) {
        const fh::Lane& lane = *lanes[li];
        if (!lane.Valid()) continue;
        if (!rows.empty()) z += LANEGAP;
        laneZ.push_back({ li, z });
        for (const auto& s : lane.series) {
            if (s.Finite() < 2) continue;
            Row r;
            r.key = s.key; r.now = s.now; r.rgb = s.rgb; r.stroke = s.stroke;
            r.x = &p.x; r.y = &s.y; r.z = z; r.lane = li;
            rows.push_back(r);
            z += ROW;
        }
    }
    if (rows.empty()) {
        o.labels.push_back({ c.W() * 0.5f, c.H() * 0.45f, L"Collecting the night's focus and temperature...",
                             look::Dim, 1.0f, Align::Center, Size::Body });
        return o;
    }
    // Back of the scene is the first row: the FOCUS lane stands behind the
    // temperatures, as it stands above them in the dock.
    const float depth = z - ROW;
    for (auto& r : rows) r.z = -(depth - r.z) + depth * 0.5f;   // centre the rows on z = 0, first at the back
    for (auto& lz : laneZ) lz.second = -(depth - lz.second) + depth * 0.5f;
    const float zBack = rows.front().z, zFront = rows.back().z;
    RibbonGeom g;
    g.halfW = 5.0f;
    g.height = 2.2f;

    Orbit cam;
    cam.target = { 1.1f, 0.85f, 0.0f };
    cam.distance = 10.2f + depth * 0.45f;
    cam.yawDeg = -24.0f + (v.sway ? Sway(tSec, 90.0, 7.0f) : 0.0f) + v.yaw;
    cam.pitchDeg = (std::max)(5.0f, (std::min)(80.0f, 24.0f + v.pitch));
    cam.fovDeg = 34.0f;
    c.SetMatrix(cam.ViewProj((float)c.W() / (float)c.H()));

    const std::vector<fh::Tick> ticks = fh::TimeTicks(p.t0Ms, p.t1Ms, d.offsetMin,
                                                      (std::max)(2, (int)(c.W() / (st.textH * 10.0f))));
    DrawFloor(c, o, g, zBack, zFront, ticks, st);

    // The AF runs and keeper moves: a sheet of light through every row.
    for (const auto& m : p.marks) {
        const uint32_t col = m.tone == fh::MarkTone::AfGood ? look::Accent
                           : m.tone == fh::MarkTone::AfPoor ? look::Warn : look::Dim;
        const float x = -g.halfW + 2.0f * g.halfW * m.x;
        const Rgba sheet = WithA(FromRgb(col), m.tone == fh::MarkTone::Keep ? 0.05f : 0.10f);
        c.Quad({ x, 0, zBack - 0.3f }, { x, 0, zFront + 0.3f }, { x, g.height * 1.08f, zFront + 0.3f },
               { x, g.height * 1.08f, zBack - 0.3f }, sheet, sheet, WithA(sheet, 0.0f), WithA(sheet, 0.0f), false);
        c.Line({ x, 0.003f, zBack - 0.3f }, { x, 0.003f, zFront + 0.3f }, WithA(FromRgb(col), 0.8f), 1.6f * st.px);
        if (m.tone != fh::MarkTone::Keep) {
            const P2 q = c.Project({ x, g.height * 1.1f, zBack - 0.3f });
            if (q.ok) o.labels.push_back({ q.x, q.y - st.smallH, m.tone == fh::MarkTone::AfGood ? L"AF" : L"AF?",
                                           col, 0.9f, Align::Center, Size::Small });
        }
    }

    // Back to front.
    for (const auto& r : rows) DrawRow(c, r, g, st);

    // Each row's key and reading at its right end, in its own colour, each
    // lane's keys together under its name and range (as the dock's side keys
    // are, 207.0b), the block level with where the lane's lines end.
    const size_t from = o.labels.size();
    for (const auto& lz : laneZ) {
        const fh::Lane& lane = *lanes[lz.first];
        float top = 1e9f, x = -1e9f;
        for (const auto& r : rows) {
            if (r.lane != lz.first) continue;
            const P2 q = c.Project({ g.halfW + 0.25f, LastFinite(*r.y, 0.0f) * g.height, r.z });
            if (q.ok) { top = (std::min)(top, q.y); x = (std::max)(x, q.x); }
        }
        if (top > 1e8f) continue;
        // The FOCUS lane's first key already says FOCUS (the dock, 207.0b).
        const std::wstring head = lane.name == L"FOCUS" || lane.name.empty() ? lane.range
                                : lane.range.empty() ? lane.name : lane.name + L"  " + lane.range;
        float y = top - st.textH * 0.55f;
        o.labels.push_back({ x, y - st.textH * 1.25f, head, look::Dim, 1.0f, Align::Left, Size::Small });
        for (const auto& r : rows) {
            if (r.lane != lz.first) continue;
            o.labels.push_back({ x, y, r.key + L"  " + r.now, r.rgb, 1.0f, Align::Left, Size::Body });
            y += st.textH * 1.05f;
        }
    }
    Spread(o.labels, from, st.textH * 1.05f, /*keepOrder*/ true);
    KeyColumn(o.labels, from, 6.0f * st.px);
    o.tris = c.Tris(); o.lines = c.Lines();
    return o;
}

// ── 2. SKY AND MOUNT ─────────────────────────────────────────────
// Az from north through east; seen from the north side looking south, so
// south is away, east on the left, west on the right.
inline V3 SkyDir(float altDeg, float azDeg) {
    const float a = altDeg * 3.14159265f / 180.0f, z = azDeg * 3.14159265f / 180.0f;
    return { -std::sin(z) * std::cos(a), std::sin(a), std::cos(z) * std::cos(a) };
}

inline Out DrawSky(Canvas& c, const Data& d, double tSec, const View& v, const Style& st) {
    Out o;
    c.ResetCounts();
    c.Clear({ 0.030f, 0.038f, 0.060f, 1 }, { 0.010f, 0.012f, 0.018f, 1 });
    const float R = 3.0f;
    Orbit cam;
    cam.target = { 0.0f, 0.95f, -0.2f };
    cam.distance = 10.2f;
    cam.yawDeg = (v.sway ? Sway(tSec, 120.0, 14.0f) : 0.0f) + v.yaw;
    cam.pitchDeg = (std::max)(5.0f, (std::min)(85.0f, 28.0f + v.pitch));
    cam.fovDeg = 38.0f;
    c.SetMatrix(cam.ViewProj((float)c.W() / (float)c.H()));

    // The ground: a disc, darker at the rim.
    const int SEG = 72;
    const Rgba gIn{ 0.075f, 0.085f, 0.100f, 1 }, gOut{ 0.040f, 0.045f, 0.055f, 1 };
    for (int i = 0; i < SEG; ++i) {
        const float a0 = 6.2831853f * i / SEG, a1 = 6.2831853f * (i + 1) / SEG;
        c.Tri({ 0, 0, 0 }, { std::cos(a0) * R * 1.12f, 0, std::sin(a0) * R * 1.12f },
              { std::cos(a1) * R * 1.12f, 0, std::sin(a1) * R * 1.12f }, gIn, gOut, gOut);
    }
    // The compass: a spoke every 30 degrees of azimuth, the four named.
    for (int az = 0; az < 360; az += 30) {
        const V3 dir = SkyDir(0.0f, (float)az);
        c.Line({ 0, 0.002f, 0 }, dir * (R * 1.12f) + V3{ 0, 0.002f, 0 }, WithA(look::Grid(), az % 90 ? 0.12f : 0.30f), 1.0f * st.px);
    }
    const struct { float az; const wchar_t* n; } names[] = { { 0, L"N" }, { 90, L"E" }, { 180, L"S" }, { 270, L"W" } };
    for (const auto& nm : names) {
        const P2 q = c.Project(SkyDir(0.0f, nm.az) * (R * 1.24f));
        if (q.ok) o.labels.push_back({ q.x, q.y - st.textH * 0.5f, nm.n, look::Text, 0.9f, Align::Center, Size::Body });
    }
    // The dome: the horizon, 30 and 60 degrees, and meridians.
    auto ring = [&](float alt, Rgba col, float w) {
        std::vector<V3> pts;
        for (int i = 0; i <= SEG; ++i) pts.push_back(SkyDir(alt, 360.0f * i / SEG) * R);
        c.Polyline(pts, col, w);
    };
    ring(0.0f, WithA(FromRgb(look::Accent), 0.55f), 1.6f * st.px);
    ring(30.0f, WithA(look::Grid(), 0.22f), 1.0f * st.px);
    ring(60.0f, WithA(look::Grid(), 0.22f), 1.0f * st.px);
    for (int az = 0; az < 360; az += 30) {
        std::vector<V3> pts;
        for (int a = 0; a <= 90; a += 5) pts.push_back(SkyDir((float)a, (float)az) * R);
        c.Polyline(pts, WithA(look::Grid(), 0.13f), 1.0f * st.px);
    }
    for (float alt : { 30.0f, 60.0f }) {
        const P2 q = c.Project(SkyDir(alt, 225.0f) * R);
        if (q.ok) o.labels.push_back({ q.x, q.y - st.smallH * 0.5f, alt == 30.0f ? L"30\u00B0" : L"60\u00B0",
                                       look::Dim, 0.8f, Align::Center, Size::Small });
    }
    // The mount: a small pier.
    const Rgba pier{ 0.30f, 0.32f, 0.36f, 1 };
    for (int i = 0; i < 12; ++i) {
        const float a0 = 6.2831853f * i / 12, a1 = 6.2831853f * (i + 1) / 12, r = 0.16f, h = 0.35f;
        const V3 b0{ std::cos(a0) * r, 0, std::sin(a0) * r }, b1{ std::cos(a1) * r, 0, std::sin(a1) * r };
        const Rgba sh = Shade(pier, { std::cos((a0 + a1) / 2), 0, std::sin((a0 + a1) / 2) }, look::Light());
        c.Quad(b0, b1, b1 + V3{ 0, h, 0 }, b0 + V3{ 0, h, 0 }, sh, sh, sh, sh);
    }
    const V3 head{ 0, 0.35f, 0 };

    // Where it has pointed: the last half hour on the dome, older fainter.
    if (d.trail.size() >= 2) {
        const int64_t t1 = d.trail.back().ms, span = (std::max)((int64_t)1, t1 - d.trail.front().ms);
        for (size_t i = 1; i < d.trail.size(); ++i) {
            const auto& a = d.trail[i - 1];
            const auto& b = d.trail[i];
            if (b.ms - a.ms > 120000) continue;   // a gap (the mount was away)
            const float age = (float)(t1 - b.ms) / (float)span;
            c.Line(SkyDir(a.altDeg, a.azDeg) * (R * 0.995f), SkyDir(b.altDeg, b.azDeg) * (R * 0.995f),
                   WithA(FromRgb(look::Live), 0.25f + 0.70f * (1.0f - age)), 3.0f * st.px);
        }
        const P2 q = c.Project(SkyDir(d.trail.front().altDeg, d.trail.front().azDeg) * R);
        if (q.ok) {
            const int mins = (int)((t1 - d.trail.front().ms + 30000) / 60000);
            wchar_t b[32];
            std::swprintf(b, 32, L"-%d min", mins);
            o.labels.push_back({ q.x, q.y + 4.0f * st.px, b, look::Live, 0.8f, Align::Center, Size::Small });
        }
    }

    if (d.poseValid) {
        const V3 dir = SkyDir(d.altDeg, d.azDeg);
        const V3 tip = dir * R;
        // Its foot on the ground and the arc up to it: the azimuth and the altitude.
        const V3 foot = SkyDir(0.0f, d.azDeg) * R;
        c.Line({ 0, 0.004f, 0 }, foot + V3{ 0, 0.004f, 0 }, WithA(FromRgb(look::Accent), 0.45f), 1.4f * st.px);
        std::vector<V3> arc;
        for (int i = 0; i <= 24; ++i) arc.push_back(SkyDir(d.altDeg * i / 24.0f, d.azDeg) * R);
        c.Polyline(arc, WithA(FromRgb(look::Accent), 0.55f), 1.4f * st.px, 2, 2);
        // The tube: a beam of light from the pier to the sky.
        c.Line(head, tip, WithA(FromRgb(look::Accent), 0.18f), 10.0f * st.px);
        c.Line(head, tip, WithA(Mix(FromRgb(look::Accent), { 1, 1, 1, 1 }, 0.35f), 1.0f), 3.0f * st.px);
        c.Glow(tip, Mix(FromRgb(look::Accent), { 1, 1, 1, 1 }, 0.5f), 5.0f * st.px, 22.0f * st.px, false);
        // The readings in the scene's corner, where a turn never carries them.
        wchar_t b[64];
        const float lx = 12.0f * st.px, ly = 8.0f * st.px;
        std::swprintf(b, 64, L"ALT  %.1f\u00B0", d.altDeg);
        o.labels.push_back({ lx, ly, b, look::Text, 1.0f, Align::Left, Size::Body });
        std::swprintf(b, 64, L"AZ   %.1f\u00B0", d.azDeg);
        o.labels.push_back({ lx, ly + st.textH * 1.25f, b, look::Text, 1.0f, Align::Left, Size::Body });
        if (d.airmass > 0.0f) {
            std::swprintf(b, 64, L"AIRMASS %.2f", d.airmass);
            o.labels.push_back({ lx, ly + st.textH * 2.5f, b, look::Dim, 1.0f, Align::Left, Size::Small });
        }
    } else {
        o.labels.push_back({ c.W() * 0.5f, c.H() * 0.12f, L"No mount position", look::Dim, 1.0f, Align::Center, Size::Body });
    }
    o.tris = c.Tris(); o.lines = c.Lines();
    return o;
}

// ── 3. HISTOGRAM ─────────────────────────────────────────────────
inline Rgba HistColour(float bin01, float h01) {
    // Shadows slate, midtones the signal, highlights near white; brighter with height.
    const Rgba lo{ 0.20f, 0.26f, 0.38f, 1 }, mid = FromRgb(look::Accent), hi{ 0.95f, 0.96f, 0.98f, 1 };
    const Rgba c = bin01 < 0.5f ? Mix(lo, mid, bin01 * 2.0f) : Mix(mid, hi, (bin01 - 0.5f) * 2.0f);
    return Scale(c, 0.45f + 0.75f * h01);
}

// 2026-12-23: the channel colours, for the key and anything that names a channel.
inline constexpr uint32_t kChanRgb[3] = { 0xFF4A3D, 0x52F261, 0x578CFF };
// What clips in a row: "CLIP R 1.2%  G 0.4%" for colour, "CLIP 1.2%" for
// luminance, empty when nothing does.
inline std::wstring ClipText(const HistRow& r) {
    wchar_t b[64];
    if (!r.rgb) {
        if (!(r.clipPct > 0.0f)) return L"";
        std::swprintf(b, 64, L"CLIP %.1f%%", r.clipPct);
        return b;
    }
    std::wstring t;
    const float cl[3] = { r.clipR, r.clipG, r.clipB };
    const wchar_t* nm[3] = { L"R", L"G", L"B" };
    for (int k = 0; k < 3; ++k) {
        if (!(cl[k] > 0.0f)) continue;
        std::swprintf(b, 64, L"%ls%ls %.1f%%", t.empty() ? L"CLIP " : L"  ", nm[k], cl[k]);
        t += b;
    }
    return t;
}

inline Out DrawWaterfall(Canvas& c, const Data& d, double tSec, const View& v, const Style& st) {
    Out o;
    c.ResetCounts();
    c.Clear(look::BgTop(), look::BgBottom());
    const size_t N = d.hist.size();
    const float W = 4.2f, H = 1.8f, DZ = 0.085f;
    const float depth = (std::max)(1.0f, (float)(N > 1 ? N - 1 : 1)) * DZ;
    Orbit cam;
    cam.target = { 0.0f, 0.55f, -depth * 0.5f };
    cam.distance = 11.0f + depth * 0.4f;
    cam.yawDeg = 18.0f + (v.sway ? Sway(tSec, 100.0, 6.0f) : 0.0f) + v.yaw;
    cam.pitchDeg = (std::max)(5.0f, (std::min)(85.0f, 32.0f + v.pitch));
    cam.fovDeg = 36.0f;
    c.SetMatrix(cam.ViewProj((float)c.W() / (float)c.H()));
    auto X = [&](int bin) { return -W + 2.0f * W * (float)bin / 127.0f; };

    // The floor and its scale: 0, 50 and 100 % of full.
    const Rgba fl = look::Floor();
    c.Quad({ -W - 0.2f, 0, 0.3f }, { W + 0.2f, 0, 0.3f }, { W + 0.2f, 0, -depth - 0.3f }, { -W - 0.2f, 0, -depth - 0.3f },
           fl, fl, Scale(fl, 0.7f), Scale(fl, 0.7f));
    for (int k = 0; k <= 4; ++k) {
        const float x = -W + 2.0f * W * k / 4.0f;
        c.Line({ x, 0.002f, 0.3f }, { x, 0.002f, -depth - 0.3f }, look::Grid(), 1.0f * st.px);
        if (k % 2 == 0) {
            const P2 q = c.Project({ x, 0, 0.55f });
            if (q.ok) o.labels.push_back({ q.x, q.y + 2.0f * st.px, k == 0 ? L"0" : k == 2 ? L"50%" : L"100%",
                                           look::Dim, 1.0f, Align::Center, Size::Small });
        }
    }
    if (N == 0) {
        o.labels.push_back({ c.W() * 0.5f, c.H() * 0.35f, L"No frames yet", look::Dim, 1.0f, Align::Center, Size::Body });
        return o;
    }
    // Oldest at the back, newest in front; a surface between each pair.
    auto Zof = [&](size_t i) { return -(float)(N - 1 - i) * DZ; };
    const HistRow& last = d.hist.back();
    if (last.rgb) {
        // 2026-12-23: red, green and blue, each a translucent surface in its
        // own colour, so where two or three overlap they mix as light does
        // (the overlap of all three is near white). Drawn back to front.
        const Rgba chan[3] = { { 1.00f, 0.28f, 0.24f, 1 }, { 0.32f, 0.95f, 0.38f, 1 }, { 0.34f, 0.55f, 1.00f, 1 } };
        auto ch = [](const HistRow& r, int k) -> const std::array<uint8_t, 128>& { return k == 0 ? r.r : k == 1 ? r.g : r.b; };
        for (size_t i = 0; i + 1 < N; ++i) {
            const HistRow& a = d.hist[i];
            const HistRow& b = d.hist[i + 1];
            if (!a.rgb || !b.rgb) continue;
            const float za = Zof(i), zb = Zof(i + 1);
            const float fade = 0.30f + 0.70f * (float)(i + 1) / (float)N;
            for (int k = 2; k >= 0; --k) {
                const auto& av = ch(a, k);
                const auto& bv = ch(b, k);
                for (int j = 0; j + 1 < 128; ++j) {
                    const float h00 = av[j] / 255.0f, h01 = av[j + 1] / 255.0f, h10 = bv[j] / 255.0f, h11 = bv[j + 1] / 255.0f;
                    if (h00 + h01 + h10 + h11 <= 0.0f) continue;
                    auto col = [&](float h) { return WithA(Scale(chan[k], 0.55f + 0.6f * h), (0.22f + 0.30f * h) * fade); };
                    c.Quad({ X(j), h00 * H, za }, { X(j + 1), h01 * H, za }, { X(j + 1), h11 * H, zb }, { X(j), h10 * H, zb },
                           col(h00), col(h01), col(h11), col(h10), false);
                }
            }
        }
        // The newest row: a bright line per channel along its top, and a faint skirt.
        for (int k = 2; k >= 0; --k) {
            const auto& lv = ch(last, k);
            std::vector<V3> top;
            for (int j = 0; j < 128; ++j) top.push_back({ X(j), lv[j] / 255.0f * H, 0.0f });
            for (int j = 0; j + 1 < 128; ++j)
                c.Quad({ X(j), 0, 0.0f }, { X(j + 1), 0, 0.0f }, top[j + 1], top[j], WithA(chan[k], 0.05f), WithA(chan[k], 0.05f),
                       WithA(chan[k], 0.22f), WithA(chan[k], 0.22f), false);
            c.Polyline(top, WithA(Mix(chan[k], { 1, 1, 1, 1 }, 0.25f), 0.95f), 1.8f * st.px);
        }
    } else {
        for (size_t i = 0; i + 1 < N; ++i) {
            const HistRow& a = d.hist[i];
            const HistRow& b = d.hist[i + 1];
            const float za = Zof(i), zb = Zof(i + 1);
            const float fade = 0.35f + 0.65f * (float)(i + 1) / (float)N;
            for (int j = 0; j + 1 < 128; ++j) {
                const float h00 = a.v[j] / 255.0f, h01 = a.v[j + 1] / 255.0f, h10 = b.v[j] / 255.0f, h11 = b.v[j + 1] / 255.0f;
                if (h00 + h01 + h10 + h11 <= 0.0f) continue;
                const bool clip = j >= 126 && (a.clipPct > 0.0f || b.clipPct > 0.0f);
                auto col = [&](int bin, float h) {
                    Rgba cc = clip ? Scale(FromRgb(look::Fault), 0.6f + 0.6f * h) : HistColour(bin / 127.0f, h);
                    return Scale(cc, fade);
                };
                c.Quad({ X(j), h00 * H, za }, { X(j + 1), h01 * H, za }, { X(j + 1), h11 * H, zb }, { X(j), h10 * H, zb },
                       col(j, h00), col(j + 1, h01), col(j + 1, h11), col(j, h10));
            }
        }
        // The newest row as a bright line along its top, and a skirt to the floor.
        std::vector<V3> top;
        for (int j = 0; j < 128; ++j) top.push_back({ X(j), last.v[j] / 255.0f * H, 0.0f });
        for (int j = 0; j + 1 < 128; ++j) {
            const Rgba a = WithA(HistColour(j / 127.0f, last.v[j] / 255.0f), 0.85f);
            c.Quad({ X(j), 0, 0.0f }, { X(j + 1), 0, 0.0f }, top[j + 1], top[j], WithA(a, 0.25f), WithA(a, 0.25f), a, a, false);
        }
        c.Polyline(top, WithA({ 1, 1, 1, 1 }, 0.9f), 1.8f * st.px);
    }
    {
        const P2 q = c.Project({ W + 0.3f, 0.0f, 0.0f });
        if (q.ok) o.labels.push_back({ q.x, q.y - st.smallH, L"now", look::Accent, 1.0f, Align::Left, Size::Small });
        const P2 r = c.Project({ W + 0.3f, 0.0f, -depth });
        wchar_t b[24];
        std::swprintf(b, 24, L"-%d s", (int)(N - 1));
        if (r.ok && N > 5) o.labels.push_back({ r.x, r.y - st.smallH, b, look::Dim, 1.0f, Align::Left, Size::Small });
    }
    // What clips, in the fault colour: each colour channel by name, or the luminance.
    const std::wstring clipText = ClipText(last);
    if (!clipText.empty()) {
        const P2 q = c.Project({ W, H * 1.05f, 0.0f });
        if (q.ok) o.labels.push_back({ q.x, q.y - st.textH, clipText, look::Fault, 1.0f, Align::Right, Size::Body });
    }
    if (last.rgb) {
        // A key, so the three colours read as channels, not as heat.
        const P2 q = c.Project({ -W, H * 1.05f, 0.0f });
        if (q.ok) {
            const float y = q.y - st.textH, w = 0.612f * st.textH;
            o.labels.push_back({ q.x, y, L"R", kChanRgb[0], 1.0f, Align::Left, Size::Body });
            o.labels.push_back({ q.x + w * 2.0f, y, L"G", kChanRgb[1], 1.0f, Align::Left, Size::Body });
            o.labels.push_back({ q.x + w * 4.0f, y, L"B", kChanRgb[2], 1.0f, Align::Left, Size::Body });
        }
    }
    o.tris = c.Tris(); o.lines = c.Lines();
    return o;
}

// ── 4. SHARPNESS AND SEEING ──────────────────────────────────────
inline Out DrawSharpness(Canvas& c, const Data& d, double tSec, const View& v, const Style& st) {
    Out o;
    c.ResetCounts();
    c.Clear(look::BgTop(), look::BgBottom());
    const size_t n = (std::max)(d.sharp.size(), d.seeing.size());
    if (n < 2) {
        o.labels.push_back({ c.W() * 0.5f, c.H() * 0.40f, L"No sharpness yet", look::Dim, 1.0f, Align::Center, Size::Body });
        return o;
    }
    std::vector<float> xs(n), sy(n, NAN), ey(n, NAN);
    for (size_t i = 0; i < n; ++i) xs[i] = (float)i / (float)(n - 1);
    // Sharpness on its own 0-100 % scale; the seeing on 0 to 2x its worst, up
    // is worse (as the arcseconds read), never under 3".
    const size_t s0 = n - d.sharp.size(), e0 = n - d.seeing.size();
    for (size_t i = 0; i < d.sharp.size(); ++i) sy[s0 + i] = std::isfinite(d.sharp[i]) ? d.sharp[i] / 100.0f : NAN;
    float worst = 3.0f;
    for (float a : d.seeing) if (std::isfinite(a)) worst = (std::max)(worst, a);
    for (size_t i = 0; i < d.seeing.size(); ++i) ey[e0 + i] = std::isfinite(d.seeing[i]) ? d.seeing[i] / worst : NAN;
    const float lastSharp = LastFinite(d.sharp);
    wchar_t sb[32], eb[32];
    if (std::isfinite(lastSharp)) std::swprintf(sb, 32, L"%.0f%%", lastSharp); else std::swprintf(sb, 32, L"--");
    std::swprintf(eb, 32, L"%ls", d.seeingNow.empty() ? L"--" : d.seeingNow.c_str());
    std::vector<Row> rows;
    bool haveSee = false;
    for (float a : ey) if (std::isfinite(a)) { haveSee = true; break; }
    if (haveSee) rows.push_back({ L"SEEING", eb, 0x40D0D0, fh::Stroke::Solid, &xs, &ey, -0.5f, 1 });
    rows.push_back({ L"SHARP", sb, fh::colour::Sharp, fh::Stroke::Solid, &xs, &sy, haveSee ? 0.5f : 0.0f, 0 });

    RibbonGeom g;
    g.halfW = 4.0f;
    g.height = 1.7f;
    Orbit cam;
    cam.target = { 1.4f, 0.65f, 0.0f };
    cam.distance = 10.4f;
    cam.yawDeg = -20.0f + (v.sway ? Sway(tSec, 80.0, 5.0f) : 0.0f) + v.yaw;
    cam.pitchDeg = (std::max)(5.0f, (std::min)(85.0f, 22.0f + v.pitch));
    cam.fovDeg = 34.0f;
    c.SetMatrix(cam.ViewProj((float)c.W() / (float)c.H()));
    const int64_t t1 = d.seriesEndMs, t0 = t1 - (int64_t)(n - 1) * 1000;
    const auto ticks = fh::TimeTicks(t0, t1, d.offsetMin, (std::max)(2, (int)(c.W() / (st.textH * 9.0f))));
    DrawFloor(c, o, g, rows.front().z, rows.back().z, ticks, st);
    for (const auto& r : rows) DrawRow(c, r, g, st);
    const size_t from = o.labels.size();
    for (const auto& r : rows) {
        const P2 q = c.Project({ g.halfW + 0.25f, LastFinite(*r.y, 0.0f) * g.height, r.z });
        if (q.ok) o.labels.push_back({ q.x, q.y - st.textH * 0.55f, r.key + L"  " + r.now, r.rgb, 1.0f, Align::Left, Size::Body });
    }
    Spread(o.labels, from, st.textH * 1.05f);
    KeyColumn(o.labels, from, 6.0f * st.px);
    o.tris = c.Tris(); o.lines = c.Lines();
    return o;
}

// ── 5. CAPTURE ───────────────────────────────────────────────────
inline uint32_t FillTone(float pct) { return pct >= 85.0f ? look::Fault : pct >= 60.0f ? look::Warn : look::Live; }

inline void DrawTank(Canvas& c, V3 base, float r, float h, float pct, uint32_t rgb, const Style& st, bool marks = true) {
    const int SEG = 40;
    const float lv = h * (std::max)(0.0f, (std::min)(100.0f, pct)) / 100.0f;
    const Rgba liquid = FromRgb(rgb);
    const V3 L = look::Light();
    // The liquid: its side, then its top.
    if (lv > 0.001f) {
        for (int i = 0; i < SEG; ++i) {
            const float a0 = 6.2831853f * i / SEG, a1 = 6.2831853f * (i + 1) / SEG;
            const V3 n0{ std::cos(a0), 0, std::sin(a0) }, n1{ std::cos(a1), 0, std::sin(a1) };
            const V3 p0 = base + n0 * (r * 0.92f), p1 = base + n1 * (r * 0.92f);
            const Rgba c0 = Shade(liquid, n0, L, 0.30f), c1 = Shade(liquid, n1, L, 0.30f);
            c.Quad(p0, p1, p1 + V3{ 0, lv, 0 }, p0 + V3{ 0, lv, 0 }, Scale(c0, 0.6f), Scale(c1, 0.6f), c1, c0);
        }
        const Rgba topc = Mix(liquid, { 1, 1, 1, 1 }, 0.25f);
        for (int i = 0; i < SEG; ++i) {
            const float a0 = 6.2831853f * i / SEG, a1 = 6.2831853f * (i + 1) / SEG;
            c.Tri(base + V3{ 0, lv, 0 }, base + V3{ std::cos(a0) * r * 0.92f, lv, std::sin(a0) * r * 0.92f },
                  base + V3{ std::cos(a1) * r * 0.92f, lv, std::sin(a1) * r * 0.92f }, topc, Scale(topc, 0.8f), Scale(topc, 0.8f));
        }
    }
    // The glass: rims, a few staves, and a faint skin, drawn last.
    std::vector<V3> bot, topr;
    for (int i = 0; i <= SEG; ++i) {
        const float a = 6.2831853f * i / SEG;
        bot.push_back(base + V3{ std::cos(a) * r, 0, std::sin(a) * r });
        topr.push_back(base + V3{ std::cos(a) * r, h, std::sin(a) * r });
    }
    const Rgba glass{ 0.75f, 0.82f, 0.95f, 1 };
    c.Polyline(bot, WithA(glass, 0.35f), 1.2f * st.px);
    c.Polyline(topr, WithA(glass, 0.55f), 1.4f * st.px);
    for (int i = 0; i < SEG; i += 10) c.Line(bot[i], topr[i], WithA(glass, 0.12f), 1.0f * st.px);
    for (int i = 0; i < SEG; ++i) {
        const float a0 = 6.2831853f * i / SEG, a1 = 6.2831853f * (i + 1) / SEG;
        const float sh = 0.04f + 0.10f * (0.5f + 0.5f * std::cos(a0 - 0.8f));
        c.Quad(bot[i], bot[i + 1], topr[i + 1], topr[i], WithA(glass, sh * 0.4f), WithA(glass, sh * 0.4f),
               WithA(glass, sh), WithA(glass, sh), false);
        (void)a1;
    }
    // Marks at 60 and 85 %, where the tone changes.
    if (marks) for (float m : { 0.60f, 0.85f }) {
        std::vector<V3> ring;
        for (int i = 0; i <= SEG; ++i) {
            const float a = 6.2831853f * i / SEG;
            ring.push_back(base + V3{ std::cos(a) * r * 1.01f, h * m, std::sin(a) * r * 1.01f });
        }
        c.Polyline(ring, WithA(FromRgb(m < 0.7f ? look::Warn : look::Fault), 0.30f), 1.0f * st.px, 2, 2);
    }
}

inline std::wstring Clock(double sec) {
    if (sec < 0) return L"";
    const long s = (long)(sec + 0.5);
    wchar_t b[24];
    if (s >= 3600) std::swprintf(b, 24, L"%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
    else std::swprintf(b, 24, L"%02ld:%02ld", s / 60, s % 60);
    return b;
}

inline Out DrawCapture(Canvas& c, const Data& d, double tSec, const View& v, const Style& st) {
    Out o;
    c.ResetCounts();
    c.Clear(look::BgTop(), look::BgBottom());
    const Capture& k = d.cap;
    // Three columns: the tanks, the last minute's writing as bars, and the
    // numbers (the window's own text) at the right.
    Orbit cam;
    cam.target = { 0.0f, 0.95f, 0.0f };
    cam.distance = 9.0f;
    cam.yawDeg = (v.sway ? Sway(tSec, 110.0, 6.0f) : 0.0f) + v.yaw;
    cam.pitchDeg = (std::max)(5.0f, (std::min)(80.0f, 18.0f + v.pitch));
    cam.fovDeg = 34.0f;
    const float aspect = (float)c.W() / (float)c.H();
    c.SetMatrix(cam.ViewProj(aspect));
    // The half-width of the view at the target, so the columns follow the canvas.
    const float halfW = cam.distance * std::tan(cam.fovDeg * 3.14159265f / 360.0f) * aspect;
    // Three tanks (buffer, retro, disk) take a little of the bars' room.
    const bool threeTanks = (k.retroShow ? 1 : 0) + (DiskTankOf(k).show ? 1 : 0) >= 2;
    const float tanksX = -halfW * (threeTanks ? 0.58f : 0.64f), barsX0 = -halfW * (threeTanks ? 0.17f : 0.30f),
                barsX1 = -halfW * 0.02f;
    const Rgba fl = look::Floor();
    c.Quad({ -halfW * 0.98f, 0, 1.5f }, { barsX1 + 0.3f, 0, 1.5f }, { barsX1 + 0.3f, 0, -1.5f }, { -halfW * 0.98f, 0, -1.5f },
           fl, fl, Scale(fl, 0.7f), Scale(fl, 0.7f));
    // 2026-12-24: every other drive, smaller, dimmer and set back behind
    // the tanks (drawn first, so the front row stands over it); the drive
    // being filled is the one brought forward, beside the write buffer.
    {
        const BackRow back = BackDrivesOf(k);
        const size_t m = back.tanks.size();
        if (m) {
            // Spread evenly along the back of the floor, behind the tanks
            // and the bars alike, so no drive hides wholly behind another.
            const float br = 0.24f, bh = 1.15f, bz = -1.3f;
            const float L = -halfW * 0.92f, R = barsX1 - 0.2f;
            const size_t slots = m + (back.more > 0 ? 1 : 0);
            const float bgap = (R - L) / (float)slots;
            // Labels a line apart when the row is tight, so neighbours never overlap.
            const P2 pa = c.Project({ L, bh, bz }), pb = c.Project({ L + bgap, bh, bz });
            const bool stagger = pa.ok && pb.ok && std::fabs(pb.x - pa.x) < 0.612f * st.smallH * 11.0f;
            for (size_t i = 0; i < m; ++i) {
                const DiskTank& t = back.tanks[i];
                const V3 b{ L + bgap * ((float)i + 0.5f), 0.0f, bz };
                const uint32_t tone = t.warn == 2 ? look::Fault : t.warn == 1 ? look::Warn : look::Dim;
                DrawTank(c, b, br, bh, t.usedPct, tone, st, false);
                const P2 q = c.Project(b + V3{ 0, bh + 0.12f, 0 });
                const float up = st.smallH * (stagger && (i % 2) ? 2.3f : 1.1f);
                if (q.ok) o.labels.push_back({ q.x, q.y - up, t.a, t.warn ? tone : look::Dim, 0.8f, Align::Center, Size::Small });
            }
            if (back.more > 0) {
                const P2 q = c.Project({ L + bgap * ((float)m + 0.5f), bh * 0.5f, bz });
                if (q.ok) o.labels.push_back({ q.x, q.y, L"+" + std::to_wstring(back.more), look::Dim, 0.8f, Align::Center, Size::Small });
            }
        }
    }
    // The retro ring is meant to be full (it holds the last N seconds), so
    // it keeps the signal colour; only the write buffer warns as it fills.
    struct T { float pct; std::wstring a, b; bool ring = false; int disk = -1; };
    std::vector<T> tanks;
    {
        wchar_t a[32], b[48];
        std::swprintf(a, 32, L"BUF %.0f%%", k.bufferPct);
        if (k.bufferTotal > 0) std::swprintf(b, 48, L"%d of %d", k.bufferFrames, k.bufferTotal);
        else std::swprintf(b, 48, L"write buffer");
        tanks.push_back({ k.bufferPct, a, b });
    }
    if (k.retroShow) {
        wchar_t a[32];
        std::swprintf(a, 32, L"RETRO %.0f%%", k.retroPct);
        tanks.push_back({ k.retroPct, a, k.retroText, true });
    }
    // 2026-12-23: the capture drive, filled to the share in use; it warns
    // as it fills, as the write buffer does.
    const DiskTank disk = DiskTankOf(k);
    if (disk.show) tanks.push_back({ disk.usedPct, disk.a, disk.b, false, disk.warn });
    const bool three = tanks.size() >= 3;
    const float r = three ? 0.42f : 0.50f, h = 2.0f, gap = halfW * (three ? 0.33f : 0.34f);
    const float x0 = tanksX - gap * 0.5f * (float)(tanks.size() - 1);
    for (size_t i = 0; i < tanks.size(); ++i) {
        const V3 b{ x0 + gap * (float)i, 0.0f, 0.0f };
        const uint32_t tone = tanks[i].ring ? look::Accent
                            : tanks[i].disk >= 0 ? (tanks[i].disk == 2 ? look::Fault : tanks[i].disk == 1 ? look::Warn : look::Live)
                            : FillTone(tanks[i].pct);
        DrawTank(c, b, r, h, tanks[i].pct, tone, st, !tanks[i].ring);
        const P2 q = c.Project(b + V3{ 0, 0, r + 0.25f });
        if (q.ok) {
            o.labels.push_back({ q.x, q.y + 4.0f * st.px, tanks[i].a, tone, 1.0f, Align::Center, Size::Body });
            o.labels.push_back({ q.x, q.y + 4.0f * st.px + st.textH * 1.15f, tanks[i].b, look::Dim, 1.0f, Align::Center, Size::Small });
        }
    }
    // The last minute's writing: a bar a second, a stall shows as a dip.
    {
        float hi = 50.0f;
        for (float w : k.writeHist) if (std::isfinite(w)) hi = (std::max)(hi, w);
        const float bw = (barsX1 - barsX0) / 60.0f, H = 1.6f;
        c.Line({ barsX0, 0.002f, 0.0f }, { barsX1, 0.002f, 0.0f }, look::Grid(), 1.0f * st.px);
        const size_t n = (std::min)((size_t)60, k.writeHist.size());
        for (size_t i = 0; i < n; ++i) {
            const float w = k.writeHist[k.writeHist.size() - n + i];
            if (!std::isfinite(w) || w <= 0.0f) continue;
            const float x = barsX0 + bw * (float)(60 - n + i), hh = H * w / hi, dz = bw * 0.4f;
            const Rgba col = FromRgb(look::Accent);
            const Rgba side = Shade(col, { 1, 0, 0 }, look::Light(), 0.3f), front = Shade(col, { 0, 0, 1 }, look::Light(), 0.45f);
            c.Quad({ x, 0, dz }, { x + bw * 0.78f, 0, dz }, { x + bw * 0.78f, hh, dz }, { x, hh, dz },
                   Scale(front, 0.45f), Scale(front, 0.45f), front, front);
            c.Quad({ x + bw * 0.78f, 0, dz }, { x + bw * 0.78f, 0, -dz }, { x + bw * 0.78f, hh, -dz }, { x + bw * 0.78f, hh, dz },
                   Scale(side, 0.4f), Scale(side, 0.4f), side, side);
            c.Quad({ x, hh, dz }, { x + bw * 0.78f, hh, dz }, { x + bw * 0.78f, hh, -dz }, { x, hh, -dz },
                   Mix(col, { 1, 1, 1, 1 }, 0.3f), Mix(col, { 1, 1, 1, 1 }, 0.3f), col, col);
        }
        const P2 q = c.Project({ (barsX0 + barsX1) * 0.5f, H * 1.08f, 0.0f });
        wchar_t b[48];
        std::swprintf(b, 48, n ? L"WRITE %zu s" : L"not recording", n);
        if (q.ok) o.labels.push_back({ q.x, q.y - st.smallH * 1.3f, b, look::Dim, 1.0f, Align::Center, Size::Small });
    }
    // The numbers, big, in two columns down the right.
    const float colW = c.W() * 0.25f;
    const float nx0 = c.W() * 0.51f;
    float ny = c.H() * 0.06f;
    int col = 0;
    const float step = st.smallH * 1.25f + st.bigH * 1.25f;
    auto big = [&](const std::wstring& head, const std::wstring& val, uint32_t rgb) {
        const float nx = nx0 + colW * (float)col;
        o.labels.push_back({ nx, ny, head, look::Dim, 1.0f, Align::Left, Size::Small });
        o.labels.push_back({ nx, ny + st.smallH * 1.25f, val, rgb, 1.0f, Align::Left, Size::Big });
        if (++col == 2) { col = 0; ny += step; }
    };
    wchar_t b[64];
    std::swprintf(b, 64, L"%.1f", k.fps);
    big(L"FPS", b, look::Text);
    if (k.writeMBs >= 0.0) std::swprintf(b, 64, L"%.0f MB/s", k.writeMBs); else std::swprintf(b, 64, L"--");
    big(L"WRITE", b, k.writeMBs >= 0.0 ? look::Text : look::Dim);
    std::swprintf(b, 64, L"%llu", (unsigned long long)k.frames);
    big(L"FRAMES", b, look::Text);
    std::swprintf(b, 64, L"%d", k.framesLost);
    big(L"LOST", b, k.framesLost > 0 ? look::Warn : look::Text);
    std::swprintf(b, 64, L"%.2f GB", k.writtenGB);
    big(L"WRITTEN", b, look::Text);
    if (k.roiW > 0) {
        std::swprintf(b, 64, L"%dx%d", k.roiW, k.roiH);
        big(L"FRAME, " + std::to_wstring(k.bitDepth) + L"-bit", b, look::Text);
    }
    o.tris = c.Tris(); o.lines = c.Lines();
    return o;
}

// Text that a turn of the camera carried past an edge is kept on the
// canvas, at the edge, rather than lost (a label is a reading).
inline void KeepLabelsIn(Out& o, const Canvas& c, const Style& st) {
    const float W = (float)c.W(), H = (float)c.H();
    for (auto& l : o.labels) {
        const float h = l.size == Size::Big ? st.bigH : l.size == Size::Small ? st.smallH : st.textH;
        // The deck's text is Space Mono, monospaced at 0.612 of its size a
        // character, so a label's width is known here without the font.
        const float w = 0.612f * h * (float)l.text.size();
        const float left = l.align == Align::Left ? l.x : l.align == Align::Center ? l.x - w * 0.5f : l.x - w;
        float shift = 0.0f;
        if (left + w > W - 2.0f) shift = (W - 2.0f) - (left + w);
        if (left + shift < 2.0f) shift = 2.0f - left;
        l.x += shift;
        l.y = (std::max)(0.0f, (std::min)(H - h * 1.3f, l.y));
    }
}

inline Out Draw(int scene, Canvas& c, const Data& d, double tSec, const View& v, const Style& st) {
    Out o;
    switch (scene) {
        case decklayout::Ribbons:   o = DrawRibbons(c, d, tSec, v, st); break;
        case decklayout::Sky:       o = DrawSky(c, d, tSec, v, st); break;
        case decklayout::Waterfall: o = DrawWaterfall(c, d, tSec, v, st); break;
        case decklayout::Sharpness: o = DrawSharpness(c, d, tSec, v, st); break;
        case decklayout::Capture:   o = DrawCapture(c, d, tSec, v, st); break;
        default: break;
    }
    KeepLabelsIn(o, c, st);
    return o;
}

// ── The header: the clock, and whether a recording runs ────────────
// Everything else has its home in a scene; the header carries only what
// the whole deck is about: what time it is and whether frames are going to
// disk, read from across the room.
struct HeaderItem {
    std::wstring text;
    uint32_t rgb = look::Text;
    bool big = false;
    bool dot = false;          // a lit dot before it (recording)
};
inline std::vector<HeaderItem> Header(const Data& d, const std::wstring& clock) {
    std::vector<HeaderItem> v;
    v.push_back({ L"TELEMETRY", look::Dim, false, false });
    if (!clock.empty()) v.push_back({ clock, look::Text, true, false });
    const Capture& k = d.cap;
    if (k.recording) {
        v.push_back({ L"REC " + Clock(k.elapsedSec), look::Fault, true, true });
        if (k.remainingSec >= 0) v.push_back({ Clock(k.remainingSec) + L" left", look::Dim, false, false });
    } else {
        v.push_back({ k.streaming ? L"LIVE, not recording" : L"No camera", k.streaming ? look::Live : look::Dim, false, false });
    }
    return v;
}
// The dock's text lines (the last AF, since AF, the trend, the mirror) keep
// their tones: the deck draws them along the ribbons' title row.
inline uint32_t ToneRgb(fh::Tone t) {
    switch (t) {
        case fh::Tone::Accent: return look::Accent;
        case fh::Tone::Warn:   return look::Warn;
        case fh::Tone::Dim:    return look::Dim;
        default:               return look::Text;
    }
}
inline const wchar_t* HeaderHint() { return L"1-5 one scene   0 all   drag to turn   Space hold still   F11 full screen"; }

// ── The feed's arithmetic, here so the bench reaches it ─────────────
// A frame's 256-bin histogram to the deck's 128, on a log scale: a planet
// is a few per cent of the frame, and on a linear scale its whole tonal
// range is a sliver beside the sky's spike at zero.
inline HistRow RowFromHistogram(const uint32_t* bins256, float clipPct) {
    HistRow r;
    r.clipPct = clipPct;
    double v[128];
    double hi = 0.0;
    for (int i = 0; i < 128; ++i) {
        v[i] = std::log1p((double)bins256[2 * i] + (double)bins256[2 * i + 1]);
        hi = (std::max)(hi, v[i]);
    }
    for (int i = 0; i < 128; ++i) r.v[i] = (uint8_t)(hi > 0.0 ? (std::min)(255.0, v[i] / hi * 255.0 + 0.5) : 0);
    return r;
}

// 2026-12-23: the same, with the colour camera's three channels as well,
// all three on one log scale (the highest bin of any channel is full
// height), so a channel standing lower or ending further left reads as the
// colour balance it is. v stays the luminance, for anything that wants it.
inline HistRow RowFromChannels(const uint32_t* lum256, const uint32_t* r256, const uint32_t* g256,
                               const uint32_t* b256, float clipPct, float clipR, float clipG, float clipB) {
    HistRow row = RowFromHistogram(lum256, clipPct);
    row.rgb = true;
    row.clipR = clipR; row.clipG = clipG; row.clipB = clipB;
    const uint32_t* src[3] = { r256, g256, b256 };
    std::array<uint8_t, 128>* dst[3] = { &row.r, &row.g, &row.b };
    double v[3][128];
    double hi = 0.0;
    for (int c = 0; c < 3; ++c)
        for (int i = 0; i < 128; ++i) {
            v[c][i] = std::log1p((double)src[c][2 * i] + (double)src[c][2 * i + 1]);
            hi = (std::max)(hi, v[c][i]);
        }
    for (int c = 0; c < 3; ++c)
        for (int i = 0; i < 128; ++i)
            (*dst[c])[i] = (uint8_t)(hi > 0.0 ? (std::min)(255.0, v[c][i] / hi * 255.0 + 0.5) : 0);
    return row;
}

// Keep at most cap of the newest, dropping from the front.
template <class Seq>
inline void KeepNewest(Seq& s, size_t cap) {
    while (s.size() > cap) s.erase(s.begin());
}

}  // namespace raduk::core::deckscene
