#pragma once
// Phase 178.1: does a control's text fit the control?
//
// The owner, 2026-11-28: "Mount Control has truncated details." Nothing
// checked that text fits, so clipping was found by eye at the scope, one
// window at a time. gui/TextFitCheck.h measures every label, button and
// check box in every visible window in its own font; this decides, from
// those numbers alone, whether it is clipped and by how much.
//
// Pure: no Windows. tests/text_fit.cpp.

#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core::textfit {

struct Item {
    std::string window;     // the top-level window's title
    int         id = 0;     // the control's id
    std::string kind;       // "static", "button", "checkbox", "owner-drawn"
    std::string text;       // what it says (UTF-8)
    bool        wraps = false;   // the control wraps its text over lines
    int textW = 0, textH = 0;    // measured: single-line width and line height,
                                 // or, when it wraps, the wrapped block's height
    int boxW = 0, boxH = 0;      // the control's client size, less its insets
};

struct Verdict {
    bool clipped = false;
    int  overW = 0, overH = 0;   // pixels over, on each axis
};

// One pixel of slack: ClearType and rounding put text a pixel either side
// of the measure, and a pixel is not what the owner sees as truncated.
inline Verdict Judge(const Item& it, int slack = 1) {
    Verdict v;
    if (it.text.empty() || it.boxW <= 0 || it.boxH <= 0) return v;
    if (it.wraps) {
        v.overH = it.textH - it.boxH;   // a wrapping control only fails downwards
    } else {
        v.overW = it.textW - it.boxW;
        v.overH = it.textH - it.boxH;
    }
    if (v.overW < 0) v.overW = 0;
    if (v.overH < 0) v.overH = 0;
    v.clipped = v.overW > slack || v.overH > slack;
    return v;
}

// How a control's text is inset from its edges, by kind: a push button's
// face and focus rectangle, a check box's box, a label's nothing.
inline int InsetW(const std::string& kind) {
    if (kind == "button") return 12;
    if (kind == "checkbox") return 20;
    return 0;
}

inline std::string Line(const Item& it, const Verdict& v) {
    char b[512];
    std::string t = it.text.size() > 60 ? it.text.substr(0, 57) + "..." : it.text;
    for (char& c : t) if (c == '\n' || c == '\r') c = ' ';
    std::snprintf(b, sizeof b, "[FIT] clipped: %s | %s %d | \"%s\" | %s%dx%d in %dx%d (over %d px wide, %d px high)",
                  it.window.c_str(), it.kind.c_str(), it.id, t.c_str(), it.wraps ? "wrapped " : "",
                  it.textW, it.textH, it.boxW, it.boxH, v.overW, v.overH);
    return b;
}

struct Summary { int checked = 0, clipped = 0; std::vector<std::string> lines; };

inline Summary Check(const std::vector<Item>& items, int slack = 1) {
    Summary s;
    for (const auto& it : items) {
        if (it.text.empty()) continue;
        ++s.checked;
        const Verdict v = Judge(it, slack);
        if (v.clipped) { ++s.clipped; s.lines.push_back(Line(it, v)); }
    }
    return s;
}

} // namespace raduk::core::textfit
