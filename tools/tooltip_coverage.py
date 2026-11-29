#!/usr/bin/env python3
"""Phase 181.4: no new control without a tooltip.

Counts, per source file under src/gui and src/main.cpp, the interactive
controls it creates (buttons, edit boxes, combo and list boxes, sliders,
list views, tabs; created directly or through the usual makers) and the
tips it registers with gui/Tooltips.h (Add(..., "key"), a { ID, "key" }
row, TipKey("key")). A file's untipped count is the first less the
second, never below zero. Compared with docs/tooltip_baseline.txt, it is
a ratchet like tools/control_style_check.py: a count may fall, never rise,
and a file not in the baseline must be zero. A per-file count, so a tip
added in one place cannot hide a missing one in another file.

  python tools/tooltip_coverage.py              check (CI)
  python tools/tooltip_coverage.py --baseline   rewrite the baseline from today
  python tools/tooltip_coverage.py --self-test
"""
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
BASELINE = os.path.join(ROOT, "docs", "tooltip_baseline.txt")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from help_tips import USE, USE_ROW, USE_KEY, strip_comments  # noqa: E402

CLASSES = r'L"(?:BUTTON|EDIT|COMBOBOX|LISTBOX)"|\bWC_(?:BUTTON|EDIT|COMBOBOX|LISTBOX|LISTVIEW|TABCONTROL)W?\b|\bTRACKBAR_CLASSW?\b'
CREATE = re.compile(r'(?:CreateWindow\w*|\bmk\w*|\b[Mm]ake\w*)\s*\([^;{}]*?(?:' + CLASSES + ')', re.S)
MAKERS = re.compile(r'(?<![\w:])(?:flat::(?:Button|Edit)|Make(?:Btn|Button|Slider|EditBox|ComboBox|CameraEdit)|Button|Edit)\s*\(\s*(?:m_hwnd\s*,\s*)?L?"', re.S)
NOT_INTERACTIVE = re.compile(r'BS_GROUPBOX|ES_READONLY')


def count(text):
    code = strip_comments(text)
    made = 0
    for m in CREATE.finditer(code):
        stmt = code[m.start(): code.find(";", m.end()) if code.find(";", m.end()) > 0 else m.end() + 300]
        if not NOT_INTERACTIVE.search(stmt):
            made += 1
    made += len(MAKERS.findall(code))
    tipped = len(USE.findall(code)) + len(USE_ROW.findall(code)) + len(USE_KEY.findall(code))
    return max(0, made - tipped)


def scan(root=ROOT):
    out = {}
    paths = [os.path.join(root, "src", "main.cpp")]
    gui = os.path.join(root, "src", "gui")
    paths += [os.path.join(gui, f) for f in sorted(os.listdir(gui)) if f.endswith((".h", ".cpp"))]
    for p in paths:
        name = os.path.basename(p)
        if not os.path.isfile(p) or name in ("Tooltips.h", "FlatControls.h", "FlatButton.h"):
            continue
        n = count(open(p, encoding="utf-8", errors="replace").read())
        if n:
            out[os.path.relpath(p, root).replace("\\", "/")] = n
    return out


def read_baseline(path=BASELINE):
    base = {}
    if os.path.isfile(path):
        for line in open(path, encoding="utf-8"):
            line = line.strip()
            if line and not line.startswith("#"):
                name, n = line.split()
                base[name] = int(n)
    return base


def check(found, base):
    return [f"{name}: {n} control(s) without a tooltip; allowed {base.get(name, 0)}. Register each with "
            "gui/Tooltips.h and write its line in the Help's \"Every control, in one line\"."
            for name, n in sorted(found.items()) if n > base.get(name, 0)]


def self_test():
    fails = []
    ok = lambda c, w: (print(("  ok    " if c else "  FAIL  ") + w), c or fails.append(w))
    ok(count('HWND b = flat::Button(m_hwnd, L"RUN", 0, 0, 1, 1, ID_RUN);') == 1, "a button with no tip counts")
    ok(count('HWND b = flat::Button(m_hwnd, L"RUN", 0, 0, 1, 1, ID_RUN);\nm_tips.Add(b, "tools.run");') == 0,
       "a tipped button does not")
    ok(count('m_e = mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY, 4);') == 0, "a read-only edit is not interactive")
    ok(count('CreateWindowExW(0, L"BUTTON", L"g", WS_CHILD | BS_GROUPBOX, 0,0,1,1, p, 0, 0, 0);') == 0,
       "a group box is not interactive")
    ok(count('m_s = MakeSlider(x, y, w, h, 0, 9, 1, ID_S);\nstatic const Tooltips::ById k[] = {{ID_S, "panel.s"}};') == 0,
       "a slider tipped by an id table does not count")
    ok(count('// flat::Button(m_hwnd, L"X", 0,0,1,1, 1);') == 0, "comments are ignored")
    ok(bool(check({"a.h": 2}, {"a.h": 1})) and not check({"a.h": 1}, {"a.h": 2}), "a rise fails, a fall passes")
    ok(bool(check({"new.h": 1}, {})), "a new file with an untipped control fails")
    print("SELF-TEST " + ("PASSED" if not fails else "FAILED"))
    return 1 if fails else 0


if __name__ == "__main__":
    if "--self-test" in sys.argv:
        sys.exit(self_test())
    found = scan()
    if "--baseline" in sys.argv:
        with open(BASELINE, "w", encoding="utf-8", newline="\n") as f:
            f.write("# Phase 181.4: controls still without a tooltip, per file.\n"
                    "# tools/tooltip_coverage.py fails if a count rises or a new file appears.\n")
            for name in sorted(found):
                f.write(f"{name} {found[name]}\n")
        print(f"Baseline written: {len(found)} file(s), {sum(found.values())} untipped control(s)")
        sys.exit(0)
    bad = check(found, read_baseline())
    for b in bad:
        print("::error::" + b)
    print(f"{sum(found.values())} untipped control(s) in {len(found)} file(s); " + ("FAILED" if bad else "none new"))
    sys.exit(1 if bad else 0)
