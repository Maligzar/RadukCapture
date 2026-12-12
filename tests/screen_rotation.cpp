// screen_rotation: the four panel screens swap round every 15 minutes,
// windows and all, so no panel holds one picture all night (screen
// burn). The main screen takes no part. Since 2026-12-12 ordinary
// windows move too and keep their size and place; before, only
// full-screen windows did.
#include "core/ScreenRotation.h"
#include <cstdio>

using namespace raduk::core::rotation;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static Screen Scr(long l, long t, long w, long h, bool primary = false) {
    Screen s; s.full = {l, t, l + w, t + h}; s.work = {l, t, l + w, t + h - 40}; s.primary = primary; return s;
}
static const Move* For(const std::vector<Move>& v, intptr_t id) {
    for (const auto& m : v) if (m.id == id) return &m;
    return nullptr;
}

int main() {
    // The rig: a primary with the main window, and four display screens,
    // given out of order (enumeration order is not left to right).
    const std::vector<Screen> s = {
        Scr(0, 0, 2560, 1440, true),      // 0 primary
        Scr(4480, 0, 1920, 1080),         // 1 second
        Scr(2560, 0, 1920, 1080),         // 2 first
        Scr(8320, 0, 1920, 1080),         // 3 last
        Scr(6400, 0, 1920, 1080),         // 4 third
    };
    // Display order by x: 2 (2560), 1 (4480), 4 (6400), 3 (8320).

    // 1. Four full-screen windows, one each, filled three different ways;
    //    the main window maximised on the primary is excluded.
    std::vector<Win> w(6);
    w[0].id = 100; w[0].rect = {-8, -8, 2568, 1408}; w[0].zoomed = true; w[0].excluded = true;   // main
    w[1].id = 1; w[1].rect = s[2].full;                                    // sky map, whole screen
    w[2].id = 2; w[2].rect = s[1].work;                                    // status, work area
    w[3].id = 3; w[3].rect = {6392, -8, 8328, 1048}; w[3].zoomed = true;   // object panel, maximised
    w[4].id = 4; w[4].rect = {8322, 1, 10238, 1079};                       // weather, within the slack
    w[5].id = 5; w[5].rect = {4600, 100, 5000, 500};                       // a small panel: not full-screen
    auto m = PlanRotation(s, w);
    CHECK(m.size() == 5);
    CHECK(!For(m, 100));                                                    // the main window stays
    CHECK(For(m, 1) && For(m, 1)->to == 1 && For(m, 1)->fill == Fill::Full);
    CHECK(For(m, 1)->target.l == 4480 && For(m, 1)->target.b == 1080);     // whole screen at its new home
    CHECK(For(m, 2) && For(m, 2)->to == 4 && For(m, 2)->fill == Fill::Work);
    CHECK(For(m, 2)->target.b == 1040);                                     // work area kept
    CHECK(For(m, 3) && For(m, 3)->to == 3 && For(m, 3)->fill == Fill::Maximized);
    CHECK(For(m, 4) && For(m, 4)->to == 2);                                 // the last goes to the first
    // The small panel moves with its screen, as an ordinary window, at
    // the same size and the same place within the work area.
    CHECK(For(m, 5) && For(m, 5)->from == 1 && For(m, 5)->to == 4 && For(m, 5)->fill == Fill::None);
    CHECK(For(m, 5)->target.l == 6400 + 120 && For(m, 5)->target.t == 100);
    CHECK(For(m, 5)->target.r - For(m, 5)->target.l == 400 && For(m, 5)->target.b - For(m, 5)->target.t == 400);

    // 2. Four turns bring every window home.
    {
        std::vector<Win> cur = {w[1], w[2], w[3], w[4], w[5]};
        const std::vector<Win> start = cur;
        for (int turn = 0; turn < 4; ++turn) {
            auto mv = PlanRotation(s, cur);
            CHECK(mv.size() == 5);
            for (auto& x : cur) {
                const Move* p = For(mv, x.id);
                if (!p) continue;
                if (p->fill == Fill::Maximized) {   // as the app: restore, move, maximise
                    x.rect = {p->target.l - 8, p->target.t - 8, p->target.r + 8, p->target.b + 8};
                } else x.rect = p->target;
            }
        }
        CHECK(cur[4].rect.l == start[4].rect.l && cur[4].rect.t == start[4].rect.t &&
              cur[4].rect.r == start[4].rect.r);           // the ordinary window is exactly home
        const auto now = PlanRotation(s, cur), then = PlanRotation(s, start);
        for (size_t i = 0; i < cur.size(); ++i) {
            const Move* back = For(now, cur[i].id);
            const Move* orig = For(then, start[i].id);
            CHECK(back && orig && back->from == orig->from);   // each is on its first screen again
        }
    }

    // 3. All four panel screens swap, even when only two hold anything:
    //    the screens move, not just the windows that fill them.
    {
        std::vector<Win> two = {w[0], w[1], w[2]};   // main, plus screens 2 and 1
        auto mv = PlanRotation(s, two);
        CHECK(mv.size() == 2);
        CHECK(For(mv, 1)->to == 1 && For(mv, 2)->to == 4);
    }

    // 4. Nothing on the main screen moves, full screen or not -- the
    //    second sky map lives there -- and nothing goes onto it.
    {
        Win map2;  map2.id = 20; map2.rect = {300, 300, 1100, 900};        // windowed on the primary
        Win full0; full0.id = 21; full0.rect = s[0].full;                  // full screen on the primary
        auto mv = PlanRotation(s, {w[0], map2, full0, w[1], w[4]});
        CHECK(!For(mv, 20) && !For(mv, 21));
        for (const auto& x : mv) CHECK(x.to != 0 && x.from != 0);
        // With no excluded window, the primary is the main screen.
        auto mv2 = PlanRotation(s, {map2, w[1]});
        CHECK(!For(mv2, 20) && For(mv2, 1) && For(mv2, 1)->to == 1);
    }

    // 5. Hidden windows move with their screen, so a panel closed now
    //    opens beside its neighbours later. Minimised ones, and anything
    //    marked to stay, do not.
    {
        Win hidden = w[5]; hidden.visible = false;
        Win stay = w[2]; stay.id = 22; stay.stay = true;
        auto mv = PlanRotation(s, {w[0], hidden, stay});
        CHECK(For(mv, 5) && For(mv, 5)->to == 4);
        CHECK(!For(mv, 22));
    }

    // 6. Fewer than two panel screens: nothing moves.
    {
        const std::vector<Screen> pair = { Scr(0, 0, 2560, 1440, true), Scr(2560, 0, 1920, 1080) };
        Win main = w[0];
        Win p; p.id = 30; p.rect = pair[1].full;
        CHECK(PlanRotation(pair, {main, p}).empty());
        CHECK(PlanRotation(s, {}).empty());
    }

    // 7. Two windows stacked on one screen travel together.
    {
        Win under = w[1]; under.id = 9;
        auto mv = PlanRotation(s, {w[1], under, w[2]});
        CHECK(mv.size() == 3 && For(mv, 9)->to == For(mv, 1)->to);
    }

    // 8. An ordinary window is pulled in to fit a smaller screen, and
    //    shrunk only if it is bigger than the whole work area.
    {
        const Rect big = {0, 0, 3000, 2000}, small = {5000, 0, 6920, 1040};
        const Rect r = TranslateRect({2500, 1500, 2900, 1900}, big, small);
        CHECK(r.r == 6920 && r.b == 1040 && r.r - r.l == 400 && r.b - r.t == 400);
        const Rect huge = TranslateRect({0, 0, 2500, 1500}, big, small);
        CHECK(huge.l == 5000 && huge.t == 0 && huge.r == 6920 && huge.b == 1040);
    }

    // 9. ScreenAfter runs both ways: the layout save uses it backwards to
    //    record where windows live rather than where the rotation has them.
    {
        const std::vector<int> ring = PanelRing(s, {w[0]});
        CHECK(ring.size() == 4 && ring[0] == 2 && ring[1] == 1 && ring[2] == 4 && ring[3] == 3);
        CHECK(ScreenAfter(ring, 2, 1) == 1 && ScreenAfter(ring, 3, 1) == 2);
        CHECK(ScreenAfter(ring, 1, -1) == 2 && ScreenAfter(ring, 2, -1) == 3);
        CHECK(ScreenAfter(ring, 4, -6) == 2);                               // -6 is -2 round four
        CHECK(ScreenAfter(ring, 0, 3) == 0);                                // the main screen stays put
        for (int k = -9; k <= 9; ++k)
            for (int sc : ring) CHECK(ScreenAfter(ring, ScreenAfter(ring, sc, k), -k) == sc);
    }

    // 10. The timer: off at 0; the first period starts at the first tick;
    //    a turn waits while the owner is dragging, then comes.
    {
        RotationTimer t;
        t.Configure(0);
        CHECK(!t.Due(0, false) && !t.Due(100000, false));
        t.Configure(15);
        CHECK(!t.Due(1000, false));
        CHECK(!t.Due(1000 + 899, false));
        CHECK(!t.Due(1000 + 900, true));       // busy: put off
        CHECK(t.Due(1000 + 905, false));       // then it comes
        CHECK(!t.Due(1000 + 906, false));      // and the next period starts from it
        CHECK(t.Due(1000 + 905 + 900, false));
        t.Restart(5000);
        CHECK(!t.Due(5000 + 899, false) && t.Due(5000 + 900, false));
    }

    std::printf("screen_rotation: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
