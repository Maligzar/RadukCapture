// view_layout: phase 207.0. Where the image and the instruments go on the
// main view (core/ViewLayout.h): nothing in a dock lies on the image or past
// the preview, and (207.0b) the dock holds whatever the frame, so a slew that
// changes the ROI does not send the instruments back over the image.
#include "core/ViewLayout.h"
#include <cstdio>

using namespace raduk::core::viewlayout;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static Layout At(float pw, float ph, float fw, float fh, bool fit = true, bool overlays = true) {
    Input in; in.pw = pw; in.ph = ph; in.fit = fit; in.overlays = overlays;
    const Box a = FitArea(pw, ph);
    FitSize(fw, fh, a.w, a.h, in.fitW, in.fitH);
    return Decide(in);
}

// The old FIT: inside 36 above and 30 below.
static float OldFitH(float pw, float ph, float fw, float fh) {
    float w, h; FitSize(fw, fh, pw, ph - 66.0f, w, h); return h;
}

static bool Inside(const Box& in, const Box& out) {
    return in.Empty() || (in.x >= out.x - 0.5f && in.y >= out.y - 0.5f &&
                          in.R() <= out.R() + 0.5f && in.B() <= out.B() + 0.5f);
}

static void Common(const Layout& L, float pw, float ph, const char* what) {
    // The image stays inside the preview and keeps its FIT size.
    if (!Inside(L.image, Box{0, 0, pw, ph})) { std::printf("  %s: image outside\n", what); ++fails; }
    if (L.mode == Mode::Overlay) { CHECK(L.dock.Empty()); return; }
    // Nothing in a dock lies on the image, and every instrument is in it.
    CHECK(!L.dock.Overlaps(L.image));
    // 207.0c: the tool row is the image's ceiling; the info lines sit in the dock.
    CHECK(L.image.y >= L.toolRow.B() - 0.5f);
    for (const Box* b : { &L.hist, &L.qual, &L.frames, &L.tele, &L.info }) {
        CHECK(!b->Overlaps(L.image));
        CHECK(Inside(*b, L.dock));
    }
    CHECK(!L.hist.Overlaps(L.tele) && !L.qual.Overlaps(L.tele) && !L.hist.Overlaps(L.qual));
    CHECK(!L.frames.Overlaps(L.qual) && !L.frames.Overlaps(L.hist));
    CHECK(!L.info.Overlaps(L.frames) && !L.info.Overlaps(L.tele) && !L.info.Overlaps(L.qual));
    CHECK(L.tele.w >= kTeleMinW - 1.0f || L.mode == Mode::DockRight);
}

int main() {
    // The common screens, with the control panel's 520 at the right (the
    // preview the owner sees), a 1280x960 (4:3) frame and a 1920x1080 one.
    struct Screen { float pw, ph; const char* name; };
    const Screen screens[] = {
        { 1280 - 520, 720 - 70, "1280x720" },  { 1600 - 520, 900 - 70, "1600x900" },
        { 1920 - 520, 1080 - 70, "1920x1080" }, { 2560 - 520, 1440 - 70, "2560x1440" },
        { 1274, 1048, "owner 2026-12-19" },
    };
    const float frames[][2] = { {1280, 960}, {1920, 1080}, {640, 480}, {3840, 2160}, {800, 800} };
    for (const auto& s : screens) {
        for (const auto& f : frames) {
            const Layout L = At(s.pw, s.ph, f[0], f[1]);
            Common(L, s.pw, s.ph, s.name);
            // 207.0b: every common screen keeps a dock, whatever the frame.
            CHECK(L.mode != Mode::Overlay);
            CHECK(AllInside(L, s.pw, s.ph));
            // A frame that leaves the room is drawn as large as plain FIT.
            float fw0, fh0; const Box a = FitArea(s.pw, s.ph); FitSize(f[0], f[1], a.w, a.h, fw0, fh0);
            if (a.h - fh0 >= kDockStdH) CHECK(L.image.h >= fh0 - 0.5f);
            std::printf("  %-18s frame %4.0fx%-4.0f  %-11s image %4.0fx%-4.0f at %4.0f,%-4.0f  tele %4.0fx%-4.0f\n",
                        s.name, f[0], f[1], ModeName(L.mode), L.image.w, L.image.h, L.image.x, L.image.y,
                        L.tele.w, L.tele.h);
        }
    }

    // 1. The owner's screenshot: a wide frame in a tall preview docks below,
    //    the image at the top, the band holding the histogram, the sharpness
    //    graph and the telemetry beside them.
    {
        const Layout L = At(1274, 1048, 1920, 1080);
        CHECK(L.mode == Mode::DockBottom);
        CHECK(L.image.y <= kTop + 1.0f);
        CHECK(L.dock.h >= kDockMinH && L.tele.h >= kDockMinH - 2 * kInset);
        CHECK(!L.qual.Empty() && !L.frames.Empty());
        CHECK(L.labelRight == 1274.0f);
        // 207.0b, the owner's screen: FRAMES right under the sharpness graph,
        // and nothing in the band's foot, which his screen did not show.
        CHECK(L.frames.y >= L.qual.B() && L.frames.y <= L.qual.B() + 6.0f);
        for (const Box* b : { &L.hist, &L.qual, &L.frames, &L.tele, &L.info }) CHECK(b->B() <= 1048.0f - kFoot + 0.5f);
        CHECK(!L.info.Empty() && L.info.h >= 48.0f);   // 207.0c: three info lines
        CHECK(L.toolRow.x >= kToolBtnsW && L.toolRow.R() <= 1274.0f);
        CHECK(L.qual.h >= 3 * 15.0f * 1.3f + 8.0f);   // three label rows at the 15 px HUD font, inside its padding
    }
    // 2. A square ROI in a wide preview docks on the right; the top-right
    //    labels move in to the image's own corner.
    {
        const Layout L = At(1400, 1010, 640, 640);
        CHECK(L.mode == Mode::DockRight);
        CHECK(L.labelRight == L.dock.x && L.image.R() <= L.dock.x);
        CHECK(L.tele.h > 300.0f);
    }
    // 3. 207.0b: a frame that fills the view still gets its band; the image
    //    is fitted into the room above it.
    {
        const Layout L = At(1400, 788, 1920, 1080);
        CHECK(L.mode != Mode::Overlay && !L.dock.Overlaps(L.image));
    }
    // 4. 207.0b: a zoom keeps the dock too; only U hides the instruments.
    CHECK(At(1274, 1048, 1920, 1080, false).mode == Mode::DockBottom);
    CHECK(At(1274, 1048, 1920, 1080, true, false).mode == Mode::Overlay);
    // 4b. 207.0b, the owner's slew to Venus: the ROI went from 3840x2160 to
    //     640x480 and the view fell back to the corners. At his window
    //     (1270x1040, the preview about 1262x1000) the band holds through
    //     the change and back, and every box stays on the screen.
    {
        const float pw = 1262, ph = 1000;
        const Layout a = At(pw, ph, 3840, 2160), b = At(pw, ph, 640, 480), c = At(pw, ph, 3840, 2160);
        CHECK(a.mode == Mode::DockBottom && b.mode == Mode::DockBottom && c.mode == Mode::DockBottom);
        CHECK(AllInside(a, pw, ph) && AllInside(b, pw, ph) && AllInside(c, pw, ph));
        CHECK(!b.dock.Overlaps(b.image) && b.image.w >= 800.0f);
        CHECK(a.image.x == c.image.x && a.image.w == c.image.w);
    }
    // 4d. 207.0b: on a screen where a square ROI alone would take a column,
    //     a band in use stays a band through the change and back.
    {
        Input in; in.pw = 1274; in.ph = 1048; in.prefer = Mode::DockBottom;
        in.frameW = 800; in.frameH = 800; in.fitW = 1; in.fitH = 1;
        CHECK(Decide(in).mode == Mode::DockBottom);
        in.prefer = Mode::Overlay;
        CHECK(Decide(in).mode == Mode::DockRight);   // fresh, the column is better
    }
    // 4c. A held FIT scale (a wide acquisition) scales by the held frame.
    {
        Input in; in.pw = 1262; in.ph = 1000; in.fitW = 1; in.fitH = 1;
        in.frameW = 3840; in.frameH = 2160; in.holdW = 640; in.holdH = 480;
        const Layout L = Decide(in);
        CHECK(L.mode == Mode::DockBottom && L.image.w > L.area.w);   // bigger than the room, as before the widen
    }
    // 5. No frame yet: nothing to fit around.
    {
        Input in; in.pw = 1274; in.ph = 1048;
        CHECK(Decide(in).mode == Mode::Overlay && Decide(in).image.Empty());
    }
    // 6. A square frame on a wide screen: a column, and the image as large
    //    as the old FIT (the column only took spare width).
    {
        const Layout L = At(1400, 1010, 640, 640);
        CHECK(L.mode == Mode::DockRight && L.image.h >= OldFitH(1400, 1010, 640, 640) + 20.0f);
    }
    // 7. A narrow preview never docks below with a telemetry box too thin
    //    to read, and a tiny one keeps the corners.
    CHECK(At(600, 1000, 1920, 1080).mode != Mode::DockBottom);
    CHECK(At(560, 420, 1920, 1080).mode == Mode::Overlay);
    // 8. The band never grows past its cap; the image is centred above it.
    {
        const Layout L = At(1600, 2000, 1920, 1080);
        CHECK(L.mode == Mode::DockBottom && L.dock.h <= kDockMaxH + 0.5f);
        CHECK(L.image.y > kTop + 50.0f);
    }

    std::printf(fails ? "view_layout: %d FAILURE(S)\n" : "view_layout: PASS (0 failures)\n", fails);
    return fails ? 1 : 0;
}
