// telemetry_deck: phase 212.0. The telemetry deck that takes the place of
// the four spare-screen windows (Histogram, Sharpness, Focus and
// temperature, Status): its 3D (core/Raster3D.h), its five scenes
// (core/TelemetryScene.h), its layout (core/DeckLayout.h) and what it may
// spend (core/DeckBudget.h).
//
//   telemetry_deck              the checks, and the time each scene takes
//   telemetry_deck --dump DIR   also writes each scene as DIR/<scene>.ppm and
//                               its labels as DIR/<scene>.tsv (the mock-ups
//                               in docs/images/phase212 are made from these)
#include "core/Raster3D.h"
#include "core/TelemetryScene.h"
#include "core/DeckLayout.h"
#include "core/DeckBudget.h"
#include "core/FocusHud.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

// A night like 2026-12-19's: the focuser cooling a few degrees, the camera
// warmer than it, the air and dew point from the weather, humidity rising,
// two AF runs (one not trusted) and a keeper move; the mount on Saturn with
// a creep in azimuth; a minute of histograms with a planet in them; a
// recording under way.
static deckscene::Data Night() {
    using namespace raduk::core::focusenv;
    History h;
    const int64_t t0 = 1797732000000LL;   // 2026-12-19 19:00 MST
    for (int i = 0; i <= 6 * 360; ++i) {   // six hours, a sample every 10 s
        Sample s;
        s.unixMs = t0 + (int64_t)i * 10000;
        const double hr = i / 360.0;
        s.focC = 13.0 - 3.2 * (1.0 - std::exp(-hr / 2.0)) + 0.15 * std::sin(hr * 5.0);
        s.camC = s.focC + 5.0 + 0.4 * std::sin(hr * 2.3);
        s.airC = 9.5 - 2.6 * hr / 6.0;
        s.dewC = 1.0 + 0.6 * hr / 6.0;
        s.humPct = 38.0 + 14.0 * hr / 6.0;
        s.cloudPct = hr > 4.5 ? 20.0 * (hr - 4.5) : 0.0;
        s.focPos = 152600.0 + 60.0 * (13.0 - s.focC) + (hr > 2.0 ? 25.0 : 0.0);
        s.sharpPct = 55.0 + 18.0 * std::sin(hr * 3.0) * std::exp(-hr / 8.0);
        h.Push(s);
    }
    Marker m1; m1.unixMs = t0 + 30 * 60000; m1.kind = MarkKind::Sweep; m1.from = 152400; m1.to = 152650; m1.ok = true;
    Marker m2; m2.unixMs = t0 + 150 * 60000; m2.kind = MarkKind::Sweep; m2.from = 152650; m2.to = 152780; m2.ok = false;
    Marker m3; m3.unixMs = t0 + 250 * 60000; m3.kind = MarkKind::Keep; m3.from = 152780; m3.to = 152800;
    h.Mark(m1); h.Mark(m2); h.Mark(m3);

    deckscene::Data d;
    d.panel = focushud::BuildPanel(h);
    // The dock's text lines, as the app's Hud() writes them (a sample).
    auto line = [](const wchar_t* t, focushud::Tone tone) { focushud::Line l; l.text = t; l.shortText = t; l.tone = tone; return l; };
    d.panel.lines = { line(L"AF 21:30  152,650  trusted", focushud::Tone::Accent),
                      line(L"since AF -3.1\u00B0F, model says +22 steps", focushud::Tone::Text),
                      line(L"FOC -0.4\u00B0F/h, tube +6.9\u00B0F over the air", focushud::Tone::Text) };
    d.offsetMin = -7 * 60;
    d.nowMs = t0 + 6 * 3600000LL;
    d.seriesEndMs = d.nowMs;
    // A minute of histograms: sky at the left, Saturn's disc in the middle.
    for (int s = 0; s < 60; ++s) {
        uint32_t bins[256] = {};
        for (int b = 0; b < 256; ++b) {
            const double sky = 900000.0 * std::exp(-b / 2.5);
            const double disc = 4000.0 * std::exp(-0.5 * std::pow((b - 120.0 - 15.0 * std::sin(s * 0.2)) / 22.0, 2.0));
            const double ring = 1500.0 * std::exp(-0.5 * std::pow((b - 70.0) / 12.0, 2.0));
            bins[b] = (uint32_t)(sky + disc + ring);
        }
        if (s > 50) bins[255] = 400;
        // 2026-12-23: the colour camera's three channels; Saturn is yellow,
        // so red reaches furthest and blue stops short.
        uint32_t ch[3][256] = {};
        const double shift[3] = { 12.0, 0.0, -28.0 }, gain[3] = { 1.0, 1.1, 0.7 };
        for (int k = 0; k < 3; ++k)
            for (int b = 0; b < 256; ++b) {
                const double sky = 900000.0 * std::exp(-b / 2.5);
                const double disc = gain[k] * 4000.0 * std::exp(-0.5 * std::pow((b - 120.0 - shift[k] - 15.0 * std::sin(s * 0.2)) / 22.0, 2.0));
                ch[k][b] = (uint32_t)(sky + disc);
            }
        if (s > 50) ch[0][255] = 400;
        d.hist.push_back(deckscene::RowFromChannels(bins, ch[0], ch[1], ch[2], s > 50 ? 0.3f : 0.0f,
                                                    s > 50 ? 0.3f : 0.0f, 0.0f, 0.0f));
    }
    for (int i = 0; i < 600; ++i) {
        d.sharp.push_back(60.0f + 12.0f * std::sin(i * 0.05f) + 6.0f * std::sin(i * 0.31f));
        d.seeing.push_back(1.7f + 0.5f * std::sin(i * 0.02f) + 0.25f * std::sin(i * 0.17f));
    }
    d.seeingNow = L"1.8\"";
    d.poseValid = true;
    d.altDeg = 41.6f; d.azDeg = 214.3f; d.airmass = 1.50f;
    for (int i = 0; i <= 360; ++i) {
        deckscene::PoseSample p;
        p.ms = d.nowMs - (int64_t)(360 - i) * 5000;
        p.altDeg = 44.0f - 2.4f * i / 360.0f + (i % 90 < 3 ? 0.4f : 0.0f);   // stick-slip kinks
        p.azDeg = 208.0f + 6.3f * i / 360.0f;
        d.trail.push_back(p);
    }
    d.cap.streaming = true; d.cap.recording = true;
    d.cap.fps = 38.2f; d.cap.writeMBs = 191.0;
    d.cap.bufferPct = 34.0f; d.cap.bufferFrames = 174; d.cap.bufferTotal = 512;
    d.cap.retroShow = true; d.cap.retroPct = 100.0f; d.cap.retroText = L"30 s held";
    d.cap.writtenGB = 25.4f; d.cap.framesLost = 0; d.cap.frames = 5050;
    d.cap.elapsedSec = 133.0; d.cap.remainingSec = 47.0;
    d.cap.roiW = 3840; d.cap.roiH = 2160; d.cap.bitDepth = 8;
    for (int i = 0; i < 60; ++i) d.cap.writeHist.push_back(i < 8 ? NAN : 185.0f + 10.0f * std::sin(i * 0.7f));
    d.cap.diskLetter = 'E'; d.cap.diskTotalGB = 1000.2; d.cap.diskFreeGB = 412.6;   // 2026-12-23: the capture drive
    return d;
}

static void WritePpm(const std::string& path, const r3d::Canvas& c) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", c.W(), c.H());
    for (uint32_t p : c.Pixels()) {
        const unsigned char rgb[3] = { (unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p };
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
}

static void WriteLabels(const std::string& path, const deckscene::Out& o) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    for (const auto& l : o.labels) {
        std::string t;
        for (wchar_t ch : l.text) {   // UTF-8
            if (ch < 0x80) t += (char)ch;
            else if (ch < 0x800) { t += (char)(0xC0 | (ch >> 6)); t += (char)(0x80 | (ch & 0x3F)); }
            else { t += (char)(0xE0 | (ch >> 12)); t += (char)(0x80 | ((ch >> 6) & 0x3F)); t += (char)(0x80 | (ch & 0x3F)); }
        }
        std::fprintf(f, "%.1f\t%.1f\t%06X\t%.2f\t%d\t%d\t%s\n", l.x, l.y, l.rgb, l.alpha, (int)l.align, (int)l.size, t.c_str());
    }
    std::fclose(f);
}

// The pixels a scene drew over its plain background.
static size_t Lit(const r3d::Canvas& c, int scene) {
    r3d::Canvas bg;
    bg.Resize(c.W(), c.H());
    if (scene == decklayout::Sky) bg.Clear({ 0.030f, 0.038f, 0.060f, 1 }, { 0.010f, 0.012f, 0.018f, 1 });
    else bg.Clear(deckscene::look::BgTop(), deckscene::look::BgBottom());
    size_t n = 0;
    for (size_t i = 0; i < c.Pixels().size(); ++i) if (c.Pixels()[i] != bg.Pixels()[i]) ++n;
    return n;
}

int main(int argc, char** argv) {
    std::string dump;
    int deckW = 0, deckH = 0, zoom = -1;
    for (int i = 1; i + 1 < argc; ++i) {
        if (!std::strcmp(argv[i], "--dump")) dump = argv[i + 1];
        if (!std::strcmp(argv[i], "--deck") && i + 2 < argc) { deckW = std::atoi(argv[i + 1]); deckH = std::atoi(argv[i + 2]); }
        if (!std::strcmp(argv[i], "--zoom")) zoom = std::atoi(argv[i + 1]);
    }
    // The mock-ups: every scene at the size the deck gives it on a screen of
    // deckW x deckH, and the layout, for tools/deck_mockup.py to put together.
    if (!dump.empty() && deckW > 0) {
        const deckscene::Data d = Night();
        const auto L = decklayout::Decide((float)deckW, (float)deckH, zoom);
        FILE* f = std::fopen((dump + "/layout.tsv").c_str(), "wb");
        if (!f) return 1;
        std::fprintf(f, "deck\t%d\t%d\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\n", deckW, deckH, L.textPx, L.titlePx, L.bigPx, L.gap, L.pad);
        std::fprintf(f, "header\t%.0f\t%.0f\t%.0f\t%.0f\n", L.header.x, L.header.y, L.header.w, L.header.h);
        auto u8 = [](const std::wstring& w) {
            std::string t;
            for (wchar_t ch : w) {
                if (ch < 0x80) t += (char)ch;
                else if (ch < 0x800) { t += (char)(0xC0 | (ch >> 6)); t += (char)(0x80 | (ch & 0x3F)); }
                else { t += (char)(0xE0 | (ch >> 12)); t += (char)(0x80 | ((ch >> 6) & 0x3F)); t += (char)(0x80 | (ch & 0x3F)); }
            }
            return t;
        };
        for (const auto& h : deckscene::Header(d, L"22:41"))
            std::fprintf(f, "head\t%06X\t%d\t%d\t%s\n", h.rgb, h.big ? 1 : 0, h.dot ? 1 : 0, u8(h.text).c_str());
        std::fprintf(f, "hint\t%s\n", u8(deckscene::HeaderHint()).c_str());
        for (const auto& l : d.panel.lines)
            std::fprintf(f, "line\t%06X\t%s\n", deckscene::ToneRgb(l.tone), u8(l.text).c_str());
        const char* names[] = { "ribbons", "sky", "waterfall", "sharpness", "capture" };
        for (int s = 0; s < decklayout::kScenes; ++s) {
            if (L.scene[s].Empty()) continue;
            const auto v = decklayout::ViewOf(L, L.scene[s]);
            std::fprintf(f, "scene\t%s\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\t%.0f\n", names[s],
                         L.scene[s].x, L.scene[s].y, L.scene[s].w, L.scene[s].h, v.x, v.y, v.w, v.h, decklayout::BigPxFor(L, v.w));
            r3d::Canvas c;
            c.Resize((int)v.w, (int)v.h);
            deckscene::Style st; st.textH = L.textPx; st.smallH = L.titlePx; st.bigH = decklayout::BigPxFor(L, v.w);
            deckscene::View view;
            const auto o = deckscene::Draw(s, c, d, 20.0, view, st);
            WritePpm(dump + "/" + names[s] + ".ppm", c);
            WriteLabels(dump + "/" + names[s] + ".tsv", o);
        }
        std::fclose(f);
        return 0;
    }

    // ── The rasteriser ──
    {
        r3d::Canvas c;
        c.Resize(200, 100);
        c.Clear({ 0, 0, 0, 1 }, { 0, 0, 0, 1 });
        r3d::Orbit cam; cam.distance = 5; cam.pitchDeg = 0; cam.yawDeg = 0;
        c.SetMatrix(cam.ViewProj(2.0f));
        // The target projects to the centre.
        const r3d::P2 mid = c.Project({ 0, 0, 0 });
        CHECK(mid.ok && std::fabs(mid.x - 100.0f) < 0.5f && std::fabs(mid.y - 50.0f) < 0.5f);
        // Up is up on the screen, right is right.
        const r3d::P2 up = c.Project({ 0, 1, 0 }), rt = c.Project({ 1, 0, 0 });
        CHECK(up.y < mid.y && rt.x > mid.x);
        // Behind the eye is not drawn.
        CHECK(!c.Project({ 0, 0, 10 }).ok);
        // A near red square hides a far green one, whichever is drawn first.
        c.Quad({ -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 });
        c.Quad({ -0.5f, -0.5f, 1 }, { 0.5f, -0.5f, 1 }, { 0.5f, 0.5f, 1 }, { -0.5f, 0.5f, 1 }, { 1, 0, 0, 1 }, { 1, 0, 0, 1 }, { 1, 0, 0, 1 }, { 1, 0, 0, 1 });
        CHECK(c.At(100, 50) == 0xFFFF0000u);
        r3d::Canvas c2; c2.Resize(200, 100); c2.Clear({ 0, 0, 0, 1 }, { 0, 0, 0, 1 }); c2.SetMatrix(cam.ViewProj(2.0f));
        c2.Quad({ -0.5f, -0.5f, 1 }, { 0.5f, -0.5f, 1 }, { 0.5f, 0.5f, 1 }, { -0.5f, 0.5f, 1 }, { 1, 0, 0, 1 }, { 1, 0, 0, 1 }, { 1, 0, 0, 1 }, { 1, 0, 0, 1 });
        c2.Quad({ -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 }, { 0, 1, 0, 1 });
        CHECK(c2.At(100, 50) == 0xFFFF0000u);
        // Glass lets what is behind it show, tinted.
        c2.Quad({ -2, -2, 2 }, { 2, -2, 2 }, { 2, 2, 2 }, { -2, 2, 2 }, { 0, 0, 1, 0.5f }, { 0, 0, 1, 0.5f }, { 0, 0, 1, 0.5f }, { 0, 0, 1, 0.5f }, false);
        const uint32_t g = c2.At(100, 50);
        CHECK(((g >> 16) & 0xFF) > 100 && (g & 0xFF) > 100);
        // A line behind a surface is hidden; in front, shown.
        r3d::Canvas c3; c3.Resize(200, 100); c3.Clear({ 0, 0, 0, 1 }, { 0, 0, 0, 1 }); c3.SetMatrix(cam.ViewProj(2.0f));
        c3.Quad({ -1, -1, 0 }, { 1, -1, 0 }, { 1, 1, 0 }, { -1, 1, 0 }, { 0.2f, 0.2f, 0.2f, 1 }, { 0.2f, 0.2f, 0.2f, 1 }, { 0.2f, 0.2f, 0.2f, 1 }, { 0.2f, 0.2f, 0.2f, 1 });
        const uint32_t grey = c3.At(100, 50);
        c3.Line({ -0.5f, 0, -1 }, { 0.5f, 0, -1 }, { 1, 1, 1, 1 }, 3.0f);
        CHECK(c3.At(100, 50) == grey);
        c3.Line({ -0.5f, 0, 1 }, { 0.5f, 0, 1 }, { 1, 1, 1, 1 }, 3.0f);
        CHECK(c3.At(100, 50) != grey);
        // Night vision leaves only red and a little green.
        c3.NightVision(0.1f);
        for (uint32_t p : c3.Pixels()) { CHECK((p & 0xFF) == 0); if ((p & 0xFF) != 0) break; }
        // A scale up keeps a flat colour flat.
        r3d::Canvas f; f.Resize(10, 10); f.Clear({ 0.5f, 0.25f, 1, 1 }, { 0.5f, 0.25f, 1, 1 });
        const auto up2 = r3d::Upscale(f, 33, 17);
        CHECK(up2.size() == 33u * 17u && up2[0] == f.At(0, 0) && up2.back() == f.At(9, 9));
    }

    // ── The layout ──
    {
        const float sizes[][2] = { { 1280, 720 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 }, { 900, 1200 }, { 1100, 640 } };
        for (const auto& s : sizes) {
            const auto L = decklayout::Decide(s[0], s[1]);
            const decklayout::Box win{ 0, 0, s[0], s[1] };
            auto inside = [&](const decklayout::Box& b) {
                return b.x >= win.x - 0.5f && b.y >= win.y - 0.5f && b.R() <= win.R() + 0.5f && b.B() <= win.B() + 0.5f;
            };
            CHECK(inside(L.header));
            for (int i = 0; i < decklayout::kScenes; ++i) {
                CHECK(!L.scene[i].Empty());
                CHECK(inside(L.scene[i]));
                CHECK(!L.scene[i].Overlaps(L.header));
                for (int j = i + 1; j < decklayout::kScenes; ++j) CHECK(!L.scene[i].Overlaps(L.scene[j]));
                CHECK(decklayout::ViewOf(L, L.scene[i]).h > 60.0f);
            }
            CHECK(L.textPx >= 14.0f);   // never under the dock's
            CHECK(L.stacked == (s[0] < 1000.0f));
        }
        // Across a room: the type at 4K is well over twice the dock's.
        CHECK(decklayout::Decide(3840, 2160).textPx >= 30.0f);
        // The ribbons get the most room.
        const auto L = decklayout::Decide(1920, 1080);
        for (int i = 1; i < decklayout::kScenes; ++i)
            CHECK(L.scene[0].w * L.scene[0].h > L.scene[i].w * L.scene[i].h);
        // One scene zoomed takes the body; the others are not drawn.
        const auto Z = decklayout::Decide(1920, 1080, decklayout::Sky);
        CHECK(!Z.scene[decklayout::Sky].Empty() && Z.scene[decklayout::Ribbons].Empty());
        CHECK(Z.scene[decklayout::Sky].w > 1800.0f);
    }

    // ── The budget ──
    {
        namespace db = deckbudget;
        db::Budget b;
        // Hidden: nothing drawn.
        CHECK(!b.Now(false, false).draw);
        // At rest, cheap frames: the full rate at full size.
        auto p = b.Now(true, false);
        CHECK(p.draw && p.fps == 20 && p.scale == 1.0f);
        // Recording: the recording rate, smaller, at once.
        p = b.Now(true, true);
        CHECK(p.draw && p.fps == 5 && p.scale < 1.0f);
        // Frames that cost too much while recording (5 x 20 ms = 10 % of a
        // core, over 4 %): it steps down every second until it holds.
        int64_t t = 0;
        double ms = 20.0;
        for (int sec = 0; sec < 12; ++sec) {
            p = b.Now(true, true);
            for (int f = 0; f < p.fps; ++f) { b.Frame(ms * p.scale * p.scale, t); t += 1000 / p.fps; }
            t += 1;
        }
        CHECK(b.LastSecondShare() <= 0.04 + 1e-9);
        // Paused while recording when the owner says so.
        db::Settings s; s.whileRecording = false;
        db::Budget q(s);
        CHECK(!q.Now(true, true).draw && q.Now(true, false).draw);
        // Back at rest, cheap again: steps back up, slowly (not in one second).
        db::Budget r;
        r.Now(true, false);
        t = 0;
        for (int sec = 0; sec < 3; ++sec) { for (int f = 0; f < 20; ++f) { r.Frame(30.0, t); t += 50; } t += 1; r.Now(true, false); }
        CHECK(r.Level() >= 2);   // 20 x 30 ms = 60 % of a core: stepped down
        const int high = r.Level();
        for (int f = 0; f < 20; ++f) { r.Frame(1.0, t); t += 50; }
        t += 1; r.Now(true, false);
        CHECK(r.Level() >= high);   // one calm second is not enough
        for (int sec = 0; sec < 12; ++sec) { for (int f = 0; f < 20; ++f) { r.Frame(1.0, t); t += 50; } t += 1; r.Now(true, false); }
        CHECK(r.Level() < high);
    }

    // ── The scenes, from a night's data ──
    {
        const deckscene::Data d = Night();
        // The baseline: the dock's own lanes, with every temperature slot it
        // shows, under the dock's names; nothing says "inferred".
        CHECK(d.panel.focus.Valid() && d.panel.temp.Valid() && d.panel.air.Valid());
        bool foc = false, cam = false, air = false, dew = false;
        for (const auto& s : d.panel.temp.series) { foc |= s.key == L"FOC"; cam |= s.key == L"CAM"; air |= s.key == L"AIR"; dew |= s.key == L"DEW"; }
        CHECK(foc && cam && air && dew);
        CHECK(d.panel.marks.size() == 3);

        const int W = 1180, H = 560;
        const char* names[] = { "ribbons", "sky", "waterfall", "sharpness", "capture" };
        deckscene::Style st; st.px = 1.0f; st.textH = 17.0f; st.smallH = 13.0f;
        for (int s = 0; s < decklayout::kScenes; ++s) {
            r3d::Canvas c;
            c.Resize(W, H);
            const auto t0 = std::chrono::steady_clock::now();
            deckscene::Out o;
            const int reps = 5;
            for (int k = 0; k < reps; ++k) o = deckscene::Draw(s, c, d, 12.0 + k, deckscene::View{}, st);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / reps;
            const size_t lit = Lit(c, s);
            std::printf("  %-10s %4dx%-4d %6.2f ms  %5d tris  %4d lines  %2zu labels  %4.1f%% drawn\n",
                        names[s], W, H, ms, o.tris, o.lines, o.labels.size(), 100.0 * lit / (W * H));
            CHECK(lit > (size_t)(W * H / 20));     // something real was drawn
            CHECK(!o.labels.empty());
            for (const auto& l : o.labels) {       // every label lands on the canvas
                CHECK(l.x > -40.0f && l.x < W + 40.0f && l.y > -40.0f && l.y < H + 40.0f);
                CHECK(l.text.find(L"inferred") == std::wstring::npos);
            }
            if (!dump.empty()) {
                WritePpm(dump + "/" + names[s] + ".ppm", c);
                WriteLabels(dump + "/" + names[s] + ".tsv", o);
            }
        }
        // The ribbons name every line with its reading, as the dock's keys do.
        {
            r3d::Canvas c; c.Resize(W, H);
            const auto o = deckscene::DrawRibbons(c, d, 0.0, {}, st);
            size_t keys = 0;
            for (const auto& lane : { &d.panel.focus, &d.panel.temp, &d.panel.air })
                for (const auto& s : lane->series) {
                    if (s.Finite() < 2) continue;
                    ++keys;
                    bool found = false;
                    for (const auto& l : o.labels) found |= l.text == s.key + L"  " + s.now && l.rgb == s.rgb;
                    CHECK(found);
                }
            CHECK(keys >= 7);
            // Labels at the right end do not overlap one another.
            std::vector<float> ys;
            for (const auto& l : o.labels) if (l.size == deckscene::Size::Body && l.align == deckscene::Align::Left) ys.push_back(l.y);
            std::sort(ys.begin(), ys.end());
            for (size_t i = 1; i < ys.size(); ++i) CHECK(ys[i] - ys[i - 1] >= st.textH * 1.0f);
        }
        // The sky: the tube points where the mount says. Up at 90 degrees
        // projects above the dome's centre; a south pointing lies away.
        {
            const r3d::V3 s = deckscene::SkyDir(0, 180), e = deckscene::SkyDir(0, 90), z = deckscene::SkyDir(90, 0);
            CHECK(s.z < -0.99f && e.x < -0.99f && z.y > 0.99f);
            deckscene::Data nd = d; nd.poseValid = false;
            r3d::Canvas c; c.Resize(W, H);
            const auto o = deckscene::DrawSky(c, nd, 0.0, {}, st);
            bool said = false;
            for (const auto& l : o.labels) said |= l.text == L"No mount position";
            CHECK(said);
        }
        // Nothing collected yet: each scene says so instead of drawing nothing.
        {
            deckscene::Data e;
            for (int s = 0; s < decklayout::kScenes; ++s) {
                r3d::Canvas c; c.Resize(400, 240);
                const auto o = deckscene::Draw(s, c, e, 0.0, {}, st);
                CHECK(!o.labels.empty());
            }
        }
        // The header: the clock and the recording, nothing a scene shows.
        {
            const auto h = deckscene::Header(d, L"22:41");
            CHECK(h.size() == 4 && h[1].text == L"22:41" && h[2].dot && h[2].text == L"REC 02:13" && h[3].text == L"00:47 left");
            deckscene::Data idle; idle.cap.streaming = true;
            const auto hi = deckscene::Header(idle, L"");
            CHECK(hi.size() == 2 && !hi[1].dot);
        }
        // The histogram feed: log scale, top bin 255, an empty frame all 0.
        {
            uint32_t b[256] = {};
            b[0] = 1000000; b[200] = 50;
            const auto r = deckscene::RowFromHistogram(b, 0.0f);
            CHECK(r.v[0] == 255 && r.v[100] > 60 && r.v[100] < 255 && r.v[50] == 0);
            uint32_t z[256] = {};
            const auto rz = deckscene::RowFromHistogram(z, 0.0f);
            CHECK(rz.v[0] == 0 && rz.v[127] == 0);
        }
        // 2026-12-23: the three channels share one scale; luminance stays.
        {
            uint32_t l[256] = {}, r[256] = {}, g[256] = {}, bl[256] = {};
            l[100] = 1000; r[100] = 1000; g[100] = 100; bl[0] = 10;
            const auto row = deckscene::RowFromChannels(l, r, g, bl, 0.0f, 1.5f, 0.0f, 0.25f);
            CHECK(row.rgb && row.r[50] == 255 && row.g[50] > 0 && row.g[50] < row.r[50] && row.b[0] > 0 && row.b[0] < row.g[50]);
            CHECK(row.v[50] == 255 && row.b[50] == 0);
            CHECK(deckscene::ClipText(row) == L"CLIP R 1.5%  B 0.2%");
            deckscene::HistRow mono; mono.clipPct = 2.0f;
            CHECK(deckscene::ClipText(mono) == L"CLIP 2.0%");
            CHECK(deckscene::ClipText(deckscene::HistRow{}).empty());
            // The waterfall says which colour is which, and which channel clips.
            r3d::Canvas c; c.Resize(640, 360);
            const auto o = deckscene::Draw(decklayout::Waterfall, c, d, 0.0, {}, st);
            int keys = 0;
            bool clipR = false;
            for (const auto& lb : o.labels) {
                if (lb.text == L"R" || lb.text == L"G" || lb.text == L"B") ++keys;
                if (lb.text == L"CLIP R 0.3%") clipR = true;
            }
            CHECK(keys == 3);
            CHECK(clipR);
        }
        // 2026-12-23: the capture drive's tank beside the write buffer.
        {
            const auto t = deckscene::DiskTankOf(d.cap);
            CHECK(t.show && std::fabs(t.usedPct - 58.75f) < 0.1f && t.a == L"E: 413 GB" && t.b == L"free of 1.00 TB");
            deckscene::Capture none;
            CHECK(!deckscene::DiskTankOf(none).show);
            deckscene::Capture small; small.diskLetter = 'D'; small.diskTotalGB = 64.0; small.diskFreeGB = 70.0;
            const auto ts = deckscene::DiskTankOf(small);
            CHECK(ts.show && ts.usedPct == 0.0f && ts.a == L"D: 64.0 GB" && ts.b == L"free of 64.0 GB");
            // It warns by what is left: 413 GB is fine, 64 GB amber, 12 GB red.
            CHECK(t.warn == 0 && ts.warn == 1);
            small.diskFreeGB = 12.0;
            CHECK(deckscene::DiskTankOf(small).warn == 2);
            r3d::Canvas c; c.Resize(640, 360);
            const auto o = deckscene::Draw(decklayout::Capture, c, d, 0.0, {}, st);
            int found = 0;
            for (const auto& lb : o.labels)
                if (lb.text == L"E: 413 GB" || lb.text == L"free of 1.00 TB" || lb.text == L"BUF 34%") ++found;
            CHECK(found == 3);
        }
        // 2026-12-24: every drive set back behind the tanks, in letter
        // order; the capture drive (E:) is not among them, it stands in front.
        {
            deckscene::Data dd = d;
            dd.cap.drives = { { 'F', 2000.4, 1500.0 }, { 'C', 512.1, 61.0 }, { 'E', 1000.2, 412.6 }, { 'D', 256.0, 10.0 } };
            const auto back = deckscene::BackDrivesOf(dd.cap);
            CHECK(back.tanks.size() == 3 && back.more == 0);
            CHECK(back.tanks[0].a == L"C: 61.0 GB" && back.tanks[1].a == L"D: 10.0 GB" && back.tanks[2].a == L"F: 1.50 TB");
            CHECK(back.tanks[0].warn == 1 && back.tanks[1].warn == 2 && back.tanks[2].warn == 0);
            r3d::Canvas c; c.Resize(640, 360);
            const auto o = deckscene::Draw(decklayout::Capture, c, dd, 0.0, {}, st);
            int backs = 0, front = 0;
            for (const auto& lb : o.labels) {
                if (lb.text == L"C: 61.0 GB" || lb.text == L"D: 10.0 GB" || lb.text == L"F: 1.50 TB") ++backs;
                if (lb.text == L"E: 413 GB") ++front;
            }
            CHECK(backs == 3 && front == 1);
            // No capture drive known: every drive stays at the back.
            deckscene::Capture none = dd.cap; none.diskLetter = 0;
            CHECK(deckscene::BackDrivesOf(none).tanks.size() == 4);
            // More than eight: the rest are counted.
            deckscene::Capture many;
            for (char l = 'C'; l <= 'M'; ++l) many.drives.push_back({ l, 100.0, 50.0 });
            const auto bm = deckscene::BackDrivesOf(many);
            CHECK(bm.tanks.size() == 8 && bm.more == 3);
        }
        // What a recording costs: the ribbons at the size the budget picks
        // while recording, on a 1920x1080 deck.
        {
            const auto L = decklayout::Decide(1920, 1080);
            double total = 0.0;
            deckbudget::Budget b;
            const float scale = b.Now(true, true).scale;
            for (int s = 0; s < decklayout::kScenes; ++s) {
                const auto v = decklayout::ViewOf(L, L.scene[s]);
                r3d::Canvas c; c.Resize((int)(v.w * scale), (int)(v.h * scale));
                deckscene::Style ss; ss.px = scale; ss.textH = L.textPx * scale; ss.smallH = L.titlePx * scale;
                const auto t0 = std::chrono::steady_clock::now();
                for (int k = 0; k < 3; ++k) deckscene::Draw(s, c, d, k, {}, ss);
                total += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 3;
            }
            // While recording the scenes stand still and each redraws when its
            // reading changes, about once a second: the five once a second.
            std::printf("  a whole 1920x1080 deck at the recording scale %.2f: %.1f ms for all five scenes;\n"
                        "    redrawn once a second while recording, %.1f%% of a core (all five at 5 fps would be %.1f%%)\n",
                        scale, total, total / 10.0, total * 5.0 / 10.0);
            const auto t1 = std::chrono::steady_clock::now();
            double rest = 0.0;
            for (int s = 0; s < decklayout::kScenes; ++s) {
                const auto v = decklayout::ViewOf(L, L.scene[s]);
                r3d::Canvas c; c.Resize((int)v.w, (int)v.h);
                deckscene::Style ss; ss.textH = L.textPx; ss.smallH = L.titlePx;
                deckscene::Draw(s, c, d, 1.0, {}, ss);
            }
            rest = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
            std::printf("  a whole 1920x1080 deck at full size: %.1f ms a frame\n", rest);
        }
    }

    std::printf("telemetry_deck: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
