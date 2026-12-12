// tests/workspace_state.cpp -- phase 101, the saved open/closed state,
// and the saved full-screen state (2026-12-12)
//
// Phase 98 recorded whether each panel was open and then never applied
// it on restore, so locations persisted and nothing else did. The
// recording half was already right; what had no test was the contract
// between the file and the restore, which is StateFor.

#include <cstdio>
#include <cstdlib>
#include <string>
#include "gui/WorkspaceLayout.h"

static int failures = 0;
static int checks   = 0;
static void ok(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; printf("  FAIL: %s\n", what); }
}

using WL = raduk::gui::WorkspaceLayout;

static std::string TempPath(const char* leaf) {
    char buf[MAX_PATH] = {};
    GetTempPathA(MAX_PATH, buf);
    return std::string(buf) + leaf;
}

static void Write(const std::string& path, const char* body) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) { printf("  FAIL: could not write %s\n", path.c_str()); ++failures; return; }
    fputs(body, f);
    fclose(f);
}

static std::string ReadAll(const std::string& path) {
    std::string out;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return out;
    char buf[1024];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    fclose(f);
    return out;
}

// The line for one role in a saved layout, or "" if there is none.
static std::string LineFor(const std::string& text, const char* role) {
    const std::string want = std::string(role) + " = ";
    size_t at = 0;
    while ((at = text.find(want, at)) != std::string::npos) {
        if (at == 0 || text[at - 1] == '\n') {
            const size_t end = text.find('\n', at);
            return text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        }
        at += want.size();
    }
    return "";
}

static bool SameRect(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

static LRESULT CALLBACK TestWndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    return DefWindowProcW(h, m, w, l);
}

// ── The saved full-screen state ───────────────────────────────
//
// The owner: "Saving windows has been bugged for a while. They are not
// retaining their full screen assignments after saving." Every panel's
// F11 is a borderless SetWindowPos, not a maximise, and the capture only
// asked IsZoomed -- so a full-screen panel saved as a framed window the
// size of its screen. These pin down the file half of the fix: what is
// captured, what is written, what reads back, and that nothing changes
// for a file that has no opinion.
static void FullscreenChecks() {
    printf("\n=== the saved full-screen state ===\n\n");

    printf("WindowedOnMonitor\n");
    {
        const RECT full = { 0, 0, 1920, 1080 };
        const RECT work = { 0, 0, 1920, 1040 };
        const RECT on   = { 100, 100, 900, 700 };
        ok(SameRect(WL::WindowedOnMonitor(on, full, work), on),
           "a windowed rect already on the screen is kept exactly");

        // The burn-in rotation carried the full-screen window to this
        // screen; its pre-F11 rect is still on the one to the left.
        const RECT away = { -1500, 200, -700, 800 };   // 800x600
        const RECT moved = WL::WindowedOnMonitor(away, full, work);
        ok(moved.right - moved.left == 800 && moved.bottom - moved.top == 600,
           "a rect left on another screen keeps its size");
        ok(moved.left == (1920 - 800) / 2 && moved.top == (1040 - 600) / 2,
           "and is centred on the work area of the screen being filled");

        const RECT huge = { 5000, 0, 9000, 3000 };
        const RECT shrunk = WL::WindowedOnMonitor(huge, full, work);
        ok(shrunk.right - shrunk.left == 1920 - 80 &&
           shrunk.bottom - shrunk.top == 1040 - 80,
           "a rect too big for the screen is shrunk to fit with a margin");

        const RECT none = {};
        const RECT sized = WL::WindowedOnMonitor(none, full, work);
        ok(sized.right - sized.left == 960 && sized.bottom - sized.top == 520,
           "a window never sized gets half the work area, not zero");
    }

    WL wl;
    const int screens = wl.Detect();

    printf("FullFor from a hand-written file\n");
    {
        char body[1024];
        snprintf(body, sizeof(body),
            "[monitors.%d]\n"
            "skymap    = primary fullscreen @200,200,500,400\n"
            "histogram = primary fullscreen closed @100,100,400,300\n"
            "share     = primary windowed @300,300,640,360\n"
            "aichat    = primary maximized\n"
            "goto      = primary @300,300,320,600\n",
            screens);
        const std::string path = TempPath("raduk_ws_full_test.ini");
        Write(path, body);
        ok(wl.Load(path), "the layout file loads");
        wl.SelectProfile();

        ok(wl.FullFor("skymap") == WL::FullState::Fullscreen,
           "a role written 'fullscreen' reads back full screen");
        ok(wl.FullFor("histogram") == WL::FullState::Fullscreen,
           "full screen and closed are independent: both read back");
        ok(wl.StateFor("histogram") == WL::SavedState::Closed,
           "(and the closed half still reads closed)");
        ok(wl.FullFor("share") == WL::FullState::Windowed,
           "a role written 'windowed' reads back windowed");
        ok(wl.FullFor("aichat") == WL::FullState::Windowed,
           "maximised is an answer too: not full screen");

        // The guard for every file written before this fix: no token
        // must mean no opinion, so the share view keeps filling its
        // screen on Shift+V exactly as it did.
        ok(wl.FullFor("goto") == WL::FullState::Unknown,
           "an entry with neither token has no full-screen opinion");
        ok(wl.FullFor("objectpanel") == WL::FullState::Unknown,
           "an absent role has no full-screen opinion");

        printf("Round trip through Save and Load\n");
        const std::string rt = TempPath("raduk_ws_full_roundtrip.ini");
        ok(wl.Save(rt), "the layout saves again");
        WL back;
        back.Detect();
        ok(back.Load(rt), "and loads back");
        back.SelectProfile();
        ok(back.FullFor("skymap")    == WL::FullState::Fullscreen, "full screen survives");
        ok(back.FullFor("histogram") == WL::FullState::Fullscreen, "full screen and closed survives");
        ok(back.StateFor("histogram") == WL::SavedState::Closed,   "closed survives beside it");
        ok(back.FullFor("share")     == WL::FullState::Windowed,   "windowed survives");
        ok(back.FullFor("goto")      == WL::FullState::Unknown,    "no opinion stays no opinion");
        remove(rt.c_str());
        remove(path.c_str());
    }

    // First run writes the GENERATED layout to disk. It must not turn
    // into a pile of "windowed" opinions on the next start, or the
    // share view would stop filling its screen for a new user.
    printf("A generated layout has no full-screen opinion\n");
    {
        WL gen;
        gen.Detect();
        gen.Load(TempPath("raduk_ws_no_such_file.ini"));
        gen.SelectProfile();
        const std::string gp = TempPath("raduk_ws_generated.ini");
        ok(gen.Save(gp), "the generated layout saves");
        const std::string text = ReadAll(gp);
        ok(text.find(" windowed") == std::string::npos &&
           text.find(" fullscreen") == std::string::npos,
           "and writes neither 'windowed' nor 'fullscreen' for any role");
        WL back;
        back.Detect();
        back.Load(gp);
        back.SelectProfile();
        ok(back.FullFor("share") == WL::FullState::Unknown,
           "so the share view keeps its own default after a restart");
        remove(gp.c_str());
    }

    // The capture itself, on real windows, because this is the half
    // that was missing: it never asked anything but IsZoomed.
    printf("CaptureCurrent records full screen\n");
    {
        const auto& mons = wl.Monitors();
        if (mons.empty()) { ok(false, "no monitor to test on"); return; }
        const RECT mf = mons[0].full;
        const RECT mw = mons[0].work;

        WNDCLASSW wc = {};
        wc.lpfnWndProc   = TestWndProc;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"RadukWsFullTest";
        RegisterClassW(&wc);
        auto make = [&](RECT r) {
            HWND h = CreateWindowExW(0, wc.lpszClassName, L"t", WS_POPUP,
                                     r.left, r.top, r.right - r.left, r.bottom - r.top,
                                     nullptr, nullptr, wc.hInstance, nullptr);
            if (h) ShowWindow(h, SW_SHOWNA);
            return h;
        };
        // "skymap" fills monitor 0 the way F11 does; its windowed rect
        // is on the same screen. "goto" is an ordinary window. "share"
        // fills monitor 0 too, but its windowed rect was left on a
        // screen that does not exist -- the rotation case.
        const LONG w0 = mw.right - mw.left, h0 = mw.bottom - mw.top;
        const RECT skyWindowed = { mw.left + 20, mw.top + 20,
                                   mw.left + 20 + w0 / 3, mw.top + 20 + h0 / 3 };
        const RECT shareWindowed = { -100000, -100000, -100000 + w0 / 4, -100000 + h0 / 4 };
        HWND sky   = make(mf);
        HWND gto   = make(skyWindowed);
        HWND share = make(mf);
        ok(sky && gto && share, "test windows created");

        WL cap;
        cap.Detect();
        cap.SelectProfile();
        cap.CaptureCurrent({ { "skymap", sky }, { "goto", gto }, { "share", share } },
            [&](const char* role, RECT* windowed) {
                if (strcmp(role, "skymap") == 0) { *windowed = skyWindowed;   return true; }
                if (strcmp(role, "share")  == 0) { *windowed = shareWindowed; return true; }
                return false;
            });
        const std::string cp = TempPath("raduk_ws_captured.ini");
        ok(cap.Save(cp), "the captured layout saves");
        const std::string text = ReadAll(cp);

        char want[96];
        const std::string skyLine = LineFor(text, "skymap");
        ok(skyLine.find(" fullscreen") != std::string::npos,
           "a window filling its screen is saved 'fullscreen'");
        snprintf(want, sizeof(want), "@%ld,%ld,%ld,%ld", skyWindowed.left, skyWindowed.top,
                 skyWindowed.right - skyWindowed.left, skyWindowed.bottom - skyWindowed.top);
        ok(skyLine.find(want) != std::string::npos,
           "with its WINDOWED rectangle, not the screen's");

        const std::string gotoLine = LineFor(text, "goto");
        ok(gotoLine.find(" windowed") != std::string::npos &&
           gotoLine.find(" fullscreen") == std::string::npos,
           "an ordinary window is saved 'windowed'");

        const RECT moved = WL::WindowedOnMonitor(shareWindowed, mf, mw);
        snprintf(want, sizeof(want), "@%ld,%ld,%ld,%ld", moved.left, moved.top,
                 moved.right - moved.left, moved.bottom - moved.top);
        const std::string shareLine = LineFor(text, "share");
        ok(shareLine.find(" fullscreen") != std::string::npos &&
           shareLine.find(want) != std::string::npos,
           "a windowed rect left on another screen is moved onto the one it fills");

        // Without the query -- what every save did before -- nothing is
        // saved full screen. That is the bug this test exists to catch
        // coming back, read from the other side.
        WL old;
        old.Detect();
        old.SelectProfile();
        old.CaptureCurrent({ { "skymap", sky } });
        const std::string op = TempPath("raduk_ws_captured_old.ini");
        old.Save(op);
        ok(LineFor(ReadAll(op), "skymap").find(" fullscreen") == std::string::npos,
           "(with no query, a full-screen window is not recorded as one)");

        WL back;
        back.Detect();
        ok(back.Load(cp), "the captured layout loads back");
        back.SelectProfile();
        ok(back.FullFor("skymap") == WL::FullState::Fullscreen, "skymap reads back full screen");
        ok(back.FullFor("goto")   == WL::FullState::Windowed,   "goto reads back windowed");

        DestroyWindow(sky); DestroyWindow(gto); DestroyWindow(share);
        remove(cp.c_str());
        remove(op.c_str());
    }
}

int main() {
    printf("=== phase 101: the saved panel state ===\n\n");

    WL wl;
    const int screens = wl.Detect();
    printf("Detected %d screen(s)\n", screens);

    // A layout file for this machine's screen count, with one panel
    // explicitly closed, one explicitly open, one left to the default,
    // and one role that is not mentioned at all.
    char body[1024];
    snprintf(body, sizeof(body),
        "# test layout\n"
        "[monitors.%d]\n"
        "histogram = primary closed @100,100,400,300\n"
        "skymap    = primary open @200,200,500,400\n"
        "goto      = primary @300,300,320,600\n",
        screens);
    const std::string path = TempPath("raduk_ws_state_test.ini");
    Write(path, body);

    ok(wl.Load(path), "the layout file loads");
    wl.SelectProfile();

    printf("StateFor\n");
    ok(wl.StateFor("histogram") == WL::SavedState::Closed,
       "a role written 'closed' reads back closed");
    ok(wl.StateFor("skymap") == WL::SavedState::Open,
       "a role written 'open' reads back open");

    // An entry with neither token defaults to open, which is what the
    // writer relies on: it only ever writes the closed case, so the
    // absence of a token has to mean open.
    ok(wl.StateFor("goto") == WL::SavedState::Open,
       "an entry with no visibility token defaults to open");

    // The one that matters most. A role with no line on disk must read
    // Unknown, NOT open: a generated fallback has visible defaulting
    // to true, and treating that as a saved "open" would throw the
    // share view up as a black full-screen rectangle on first run.
    ok(wl.StateFor("share") == WL::SavedState::Unknown,
       "a role with no line on disk is Unknown, not Open");
    ok(wl.StateFor("objectpanel") == WL::SavedState::Unknown,
       "and so is any other unmentioned role");
    ok(wl.StateFor("no-such-role-anywhere") == WL::SavedState::Unknown,
       "a role that does not exist at all is Unknown");

    // A layout that was never loaded has no opinion about anything.
    printf("An empty layout\n");
    {
        WL fresh;
        ok(fresh.StateFor("histogram") == WL::SavedState::Unknown,
           "nothing loaded means no saved state");
    }

    // Round trip: the three states survive a write and a re-read. This
    // is the property the restore depends on, and it spans the writer
    // and the parser, which are the two halves that could drift.
    printf("Round trip through Save and Load\n");
    {
        const std::string rt = TempPath("raduk_ws_state_roundtrip.ini");
        ok(wl.Save(rt), "the loaded layout saves again");

        WL back;
        back.Detect();
        ok(back.Load(rt), "and loads back");
        back.SelectProfile();
        ok(back.StateFor("histogram") == WL::SavedState::Closed,
           "closed survives the round trip");
        ok(back.StateFor("skymap") == WL::SavedState::Open,
           "open survives the round trip");
        ok(back.StateFor("goto") == WL::SavedState::Open,
           "a defaulted-open entry survives as open");
        ok(back.StateFor("share") == WL::SavedState::Unknown,
           "and an absent role is still absent");
        remove(rt.c_str());
    }

    remove(path.c_str());

    FullscreenChecks();

    printf("\n%d checks, %d failures\n", checks, failures);
    if (failures == 0) printf("PASS\n");
    return failures ? 1 : 0;
}
