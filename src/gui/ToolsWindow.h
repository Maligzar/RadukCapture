#pragma once
// TOOLS (2026-11-28): the four command-line tools, run inside RadukCapture.exe.
//
// The owner: everything launches from RadukCapture.exe; no separate
// executables. Pick a tool, choose its file, add options if it takes them,
// RUN. The tool runs on a worker thread (a light curve reads every frame of
// a recording) and what it says appears below, and in the log.
//
//   FITS to SER        a FITS cube to SER, recovering an unclosed recording
//   SER drop audit     how many frames a recording lost, and why
//   Moon light curve   a mutual event's light curve for IMCCE (two steps:
//                      --list to see the moons, then --pair-idx/--ref-idx)
//   Focus replay       recorded autofocus sweeps through today's rules
//
// And SKY SELF-TEST (phase 195.0), which opens the self-test window:
// one test, all in an hour, or all night, under the sky.
//
// The code of each is core/ToolRunner.h, tested by tests/tool_runner.cpp.

#include <windows.h>
#include <commdlg.h>
#include "../core/ToolRunner.h"
#include "Theme.h"
#include "FlatControls.h"   // phase 178.3
#include "Tooltips.h"   // phase 181.2

#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace raduk::gui {

class ToolsWindow {
public:
    // Called with each run's command and output, for the log. Main thread.
    void SetLogCallback(std::function<void(const std::string&)> cb) { m_onLog = std::move(cb); }
    // Phase 195.0: SKY SELF-TEST opens the self-test window (the sky run's).
    void SetSelfTestCallback(std::function<void()> cb) { m_onSelfTest = std::move(cb); }
    void SetDeleteSersCallback(std::function<void()> cb) { m_onDeleteSers = std::move(cb); }   // phase 203.6
    void SetCollimateCallback(std::function<void()> cb) { m_onCollimate = std::move(cb); }     // phase 187.1
    void SetRigModelCallback(std::function<void()> cb) { m_onRigModel = std::move(cb); }       // phase 205.0
    // The file a tool starts with (e.g. the focus history), if any.
    void SetDefaultFile(int tool, const std::string& path) {
        if (tool >= 0 && tool < kTools) m_default[tool] = path;
    }

    void Show(HWND owner) {
        if (!m_hwnd) Create(owner);
        if (!m_hwnd) return;
        ShowWindow(m_hwnd, SW_SHOW);
        SetForegroundWindow(m_hwnd);
    }

private:
    enum { kTools = 5 };
    enum { ID_TOOL = 100, ID_FILE, ID_BROWSE, ID_OPTS, ID_RUN, ID_OUT, ID_HINT, ID_SELFTEST, ID_DELSERS, ID_COLLIMATE, ID_RIGMODEL };
    static constexpr UINT WM_TOOL_DONE = WM_APP + 41;

    struct ToolDef {
        const wchar_t* label;
        const char*    name;
        const wchar_t* filter;
        const wchar_t* hint;
        const wchar_t* opts;   // suggested options
        int (*run)(const std::vector<std::string>&, raduk::core::tools::ToolOut&);
    };
    static const ToolDef& Def(int i) {
        using namespace raduk::core::tools;
        static const ToolDef d[kTools] = {
            { L"FITS to SER", "fits2ser", L"FITS\0*.fits;*.fit;*.fts\0All\0*.*\0",
              L"Converts a FITS cube to SER beside it. Options: an output .ser path, or --header to print the header only.",
              L"", &RunFits2Ser },
            { L"SER drop audit", "ser_drop_audit", L"SER\0*.ser\0All\0*.*\0",
              L"How many frames a recording lost, and whether the camera, the gate or the buffer account for them. No options.",
              L"", &RunSerDropAudit },
            { L"Moon light curve (mutual event)", "phemu_lightcurve", L"SER\0*.ser\0All\0*.*\0",
              L"Step 1: --list shows the moons. Step 2: --pair-idx A B --ref-idx R [--sheet <ID>.txt] writes the .dat for IMCCE.",
              L"--list", &RunPhemuLightcurve },
            { L"Focus replay", "focus_replay", L"Focus history\0*.jsonl\0All\0*.*\0",
              L"Recorded autofocus sweeps through today's rules, against where you settled. Option: --temp for focus against temperature.",
              L"", &RunFocusReplay },
            { L"Stack replay (live stacker check)", "stack_replay", L"SER\0*.ser\0All\0*.*\0",
              L"A recording through the live stacker: best frame, live stack and a global best-15% stack, scored alike. Options: --depth 3|5|10, --frames N, --percent P, --no-files.",
              L"", &RunStackReplay },
        };
        return d[i];
    }

    void Create(HWND owner) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = Theme::Brush(Theme::Rgb::DEEP);
        wc.lpszClassName = L"RadukToolsWindow";
        RegisterClassExW(&wc);   // fails harmlessly when already registered
        m_hwnd = CreateWindowExW(0, wc.lpszClassName, L"TOOLS",
                                 WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 760, 560, owner, nullptr,
                                 wc.hInstance, this);
        if (!m_hwnd) return;
        HFONT ui   = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        m_mono = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0,
                             FIXED_PITCH, L"Consolas");
        auto mk = [&](const wchar_t* cls, const wchar_t* txt, DWORD st, int id) {
            HWND h = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | st, 0, 0, 10, 10,
                                     m_hwnd, (HMENU)(INT_PTR)id, wc.hInstance, nullptr);
            SendMessageW(h, WM_SETFONT, (WPARAM)ui, TRUE);
            return h;
        };
        m_tool   = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, ID_TOOL);
        for (int i = 0; i < kTools; ++i) SendMessageW(m_tool, CB_ADDSTRING, 0, (LPARAM)Def(i).label);
        m_hint   = mk(L"STATIC", L"", SS_LEFT, ID_HINT);
        m_file   = mk(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, ID_FILE);
        m_browse = flat::Button(m_hwnd, L"Browse\u2026", 0, 0, 10, 10, ID_BROWSE);
        m_opts   = mk(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, ID_OPTS);
        m_run    = flat::Button(m_hwnd, L"RUN", 0, 0, 10, 10, ID_RUN);
        m_selfTest = flat::Button(m_hwnd, L"SKY SELF-TEST\u2026", 0, 0, 10, 10, ID_SELFTEST);   // phase 195.0
        m_delSers  = flat::Button(m_hwnd, L"DELETE SERS\u2026", 0, 0, 10, 10, ID_DELSERS);      // phase 203.6
        m_collimate = flat::Button(m_hwnd, L"COLLIMATE\u2026", 0, 0, 10, 10, ID_COLLIMATE);     // phase 187.1
        m_rigModel  = flat::Button(m_hwnd, L"RIG MODEL\u2026", 0, 0, 10, 10, ID_RIGMODEL);       // phase 205.0
        m_out    = mk(L"EDIT", L"", WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE |
                      ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL, ID_OUT);
        SendMessageW(m_out, WM_SETFONT, (WPARAM)m_mono, TRUE);
        for (HWND h : {m_tool, m_file, m_opts, m_out, m_browse, m_run, m_selfTest, m_delSers, m_collimate, m_rigModel}) {
            flat::Prepare(h);
            SendMessageW(h, WM_SETFONT, (WPARAM)(h == m_out ? m_mono : ui), TRUE);
        }
        SendMessageW(m_tool, CB_SETCURSEL, 0, 0);
        SelectTool(0);
        m_tips.Create(m_hwnd);   // phase 181.2
        m_tips.Add(m_tool, "tools.tool");
        m_tips.Add(m_file, "tools.file");
        m_tips.Add(m_browse, "tools.browse");
        m_tips.Add(m_opts, "tools.options");
        m_tips.Add(m_run, "tools.run");
        m_tips.Add(m_out, "tools.output");
        m_tips.Add(m_selfTest, "tools.selftest");
        m_tips.Add(m_delSers, "tools.deletesers");
        m_tips.Add(m_collimate, "tools.collimate");
        m_tips.Add(m_rigModel, "tools.rigmodel");
        Layout();
    }

    void Layout() {
        RECT r; GetClientRect(m_hwnd, &r);
        const int W = r.right, H = r.bottom, m = 10, bw = 90, rowH = 24;
        int y = m;
        const int sw = 140;   // phase 195.0: SKY SELF-TEST beside the tool list
        MoveWindow(m_tool, m, y, W - 3 * m - sw, 200, TRUE);
        MoveWindow(m_selfTest, W - m - sw, y, sw, rowH, TRUE); y += rowH + 6;
        MoveWindow(m_hint, m, y, W - 3 * m - sw, 64, TRUE);
        MoveWindow(m_delSers, W - m - sw, y, sw, rowH, TRUE); y += rowH + 6;   // phase 203.6
        MoveWindow(m_collimate, W - m - sw, y, sw, rowH, TRUE); y += rowH + 6;   // phase 187.1
        MoveWindow(m_rigModel, W - m - sw, y, sw, rowH, TRUE); y += 38;       // phase 205.0
        MoveWindow(m_file, m, y, W - 3 * m - bw, rowH, TRUE);
        MoveWindow(m_browse, W - m - bw, y, bw, rowH, TRUE); y += rowH + 6;
        MoveWindow(m_opts, m, y, W - 3 * m - bw, rowH, TRUE);
        MoveWindow(m_run, W - m - bw, y, bw, rowH, TRUE); y += rowH + 8;
        MoveWindow(m_out, m, y, W - 2 * m, H - y - m, TRUE);
    }

    void SelectTool(int i) {
        m_cur = i;
        SetWindowTextW(m_hint, Def(i).hint);
        SetWindowTextW(m_opts, Def(i).opts);
        SetWindowTextW(m_file, Widen(m_default[i]).c_str());
    }

    void Browse() {
        wchar_t buf[MAX_PATH] = {};
        GetWindowTextW(m_file, buf, MAX_PATH);
        OPENFILENAMEW ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = m_hwnd;
        ofn.lpstrFilter = Def(m_cur).filter;
        ofn.lpstrFile = buf;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&ofn)) SetWindowTextW(m_file, buf);
    }

    // Splits the options like a command line: spaces separate, "quotes" group.
    static std::vector<std::string> Split(const std::string& s) {
        std::vector<std::string> v; std::string cur; bool q = false, any = false;
        for (char c : s) {
            if (c == '"') { q = !q; any = true; continue; }
            if (!q && (c == ' ' || c == '\t')) { if (any) v.push_back(cur); cur.clear(); any = false; continue; }
            cur += c; any = true;
        }
        if (any) v.push_back(cur);
        return v;
    }

    void Run() {
        if (m_busy) return;
        std::vector<std::string> args;
        const std::string file = Text(m_file);
        if (!file.empty()) args.push_back(file);
        for (auto& a : Split(Text(m_opts))) args.push_back(a);
        std::string cmd = Def(m_cur).name;
        for (auto& a : args) cmd += " " + a;
        m_busy = true;
        EnableWindow(m_run, FALSE);
        SetWindowTextW(m_out, (L"Running: " + Widen(cmd) + L"\r\n").c_str());
        const int tool = m_cur;
        HWND hwnd = m_hwnd;
        std::thread([hwnd, tool, args, cmd]() {
            raduk::core::tools::ToolOut o;
            int rc = 1;
            try { rc = Def(tool).run(args, o); }
            catch (...) { o.text += "the tool stopped on an unexpected error\n"; }
            auto* res = new std::string("> " + cmd + "\n" + o.text +
                                        "(exit " + std::to_string(rc) + ")\n");
            if (!PostMessageW(hwnd, WM_TOOL_DONE, 0, (LPARAM)res)) delete res;
        }).detach();
    }

    void Done(std::string* res) {
        m_busy = false;
        EnableWindow(m_run, TRUE);
        std::string shown;   // the edit control wants CRLF
        for (char c : *res) { if (c == '\n') shown += '\r'; shown += c; }
        SetWindowTextW(m_out, Widen(shown).c_str());
        if (m_onLog) m_onLog(*res);
        delete res;
    }

    static std::wstring Widen(const std::string& s) {
        if (s.empty()) return {};
        const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
        std::wstring w(n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
        return w;
    }
    static std::string Text(HWND h) {
        const int n = GetWindowTextLengthW(h);
        std::wstring w(n + 1, L'\0');
        GetWindowTextW(h, w.data(), n + 1);
        w.resize(n);
        if (w.empty()) return {};
        const int m = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string s(m, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), m, nullptr, nullptr);
        return s;
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        ToolsWindow* self = reinterpret_cast<ToolsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
        {   // Phase 178.3: buttons, fields and labels on the tokens.
            LRESULT r = 0;
            if (flat::HandleMessage(hwnd, msg, wp, lp, r)) return r;
        }
        switch (msg) {
        case WM_SIZE: if (self->m_out) self->Layout(); return 0;
        case WM_COMMAND:
            switch (LOWORD(wp)) {
            case ID_TOOL:
                if (HIWORD(wp) == CBN_SELCHANGE)
                    self->SelectTool((int)SendMessageW(self->m_tool, CB_GETCURSEL, 0, 0));
                return 0;
            case ID_BROWSE: self->Browse(); return 0;
            case ID_RUN:    self->Run();    return 0;
            case ID_SELFTEST: if (self->m_onSelfTest) self->m_onSelfTest(); return 0;
            case ID_DELSERS: if (self->m_onDeleteSers) self->m_onDeleteSers(); return 0;
            case ID_COLLIMATE: if (self->m_onCollimate) self->m_onCollimate(); return 0;
            case ID_RIGMODEL: if (self->m_onRigModel) self->m_onRigModel(); return 0;
            }
            break;
        case WM_TOOL_DONE: self->Done(reinterpret_cast<std::string*>(lp)); return 0;
        case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;   // kept, so a running tool can report
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    Tooltips m_tips;   // phase 181.2
    HWND  m_hwnd = nullptr, m_tool = nullptr, m_hint = nullptr, m_file = nullptr,
          m_browse = nullptr, m_opts = nullptr, m_run = nullptr, m_out = nullptr, m_selfTest = nullptr, m_delSers = nullptr, m_collimate = nullptr, m_rigModel = nullptr;
    HFONT m_mono = nullptr;
    int   m_cur = 0;
    bool  m_busy = false;
    std::string m_default[kTools];
    std::function<void(const std::string&)> m_onLog;
    std::function<void()> m_onSelfTest;
    std::function<void()> m_onDeleteSers;
    std::function<void()> m_onCollimate;
    std::function<void()> m_onRigModel;
};

} // namespace raduk::gui
