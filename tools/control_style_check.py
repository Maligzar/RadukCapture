#!/usr/bin/env python3
"""Phase 178.3: no new stock-drawn controls.

A stock BUTTON (not BS_OWNERDRAW) paints system grey whatever the panel
asks, and an EDIT, COMBOBOX or LISTBOX paints system white unless its
window answers WM_CTLCOLOREDIT / WM_CTLCOLORLISTBOX. Both are the "old
panel styles" the owner saw, and both survive night vision. The shared
fix is src/gui/FlatControls.h.

This counts, per source file under src/gui and src/main.cpp:
  stock buttons   BUTTON created without BS_OWNERDRAW (check boxes and
                  radio buttons count only when the file does not answer
                  WM_CTLCOLORSTATIC or WM_CTLCOLORBTN)
  bare fields     EDIT / COMBOBOX / LISTBOX created in a file that answers
                  neither WM_CTLCOLOREDIT nor uses FlatControls.h
and compares with docs/control_style_baseline.txt. It is a ratchet: a
count may fall, never rise, and a file not in the baseline must be zero.
178.3b sweeps the baseline to nothing.

  python tools/control_style_check.py              check (CI)
  python tools/control_style_check.py --baseline   rewrite the baseline from today
  python tools/control_style_check.py --self-test
"""
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
BASELINE = os.path.join(ROOT, "docs", "control_style_baseline.txt")
CREATE = re.compile(r'(?:L"(BUTTON|EDIT|COMBOBOX|LISTBOX)"|\b(WC_BUTTONW?|WC_EDITW?|WC_COMBOBOXW?|WC_LISTBOXW?)\b)',
                    re.IGNORECASE)
CHECKLIKE = re.compile(r"BS_(AUTO)?(CHECKBOX|RADIOBUTTON|3STATE)")


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return "\n".join(line.split("//", 1)[0] for line in text.splitlines())


def count(text):
    code = strip_comments(text)
    colours_static = "WM_CTLCOLORSTATIC" in code or "WM_CTLCOLORBTN" in code or "FlatControls.h" in text
    colours_edit = "WM_CTLCOLOREDIT" in code or "FlatControls.h" in text
    colours_list = "WM_CTLCOLORLISTBOX" in code or "FlatControls.h" in text
    buttons = fields = 0
    for m in CREATE.finditer(code):
        # Only a creation counts: the class name as an argument of a call that
        # makes a window (CreateWindow*, or a local maker such as mk/MakeBtn),
        # not a comparison or a table of class names.
        before = code[max(0, m.start() - 160): m.start()]
        if not re.search(r"(CreateWindow\w*|\bmk\w*|\b[Mm]ake\w*)\s*\([^;{}]*$", before):
            continue
        kind = (m.group(1) or m.group(2)).upper().replace("WC_", "").rstrip("W")
        stmt = code[m.end(): code.find(";", m.end()) if code.find(";", m.end()) > 0 else m.end() + 400]
        if kind == "BUTTON":
            if "BS_OWNERDRAW" in stmt or "BS_GROUPBOX" in stmt:
                continue
            if CHECKLIKE.search(stmt) and colours_static:
                continue
            buttons += 1
        elif kind == "LISTBOX" and not colours_list:
            fields += 1
        elif kind == "COMBOBOX" and not (colours_list or colours_edit):
            fields += 1
        elif kind == "EDIT" and not colours_edit:
        elif not colours_edit:
            fields += 1
    return buttons, fields


def scan(root=ROOT):
    out = {}
    paths = [os.path.join(root, "src", "main.cpp")]
    gui = os.path.join(root, "src", "gui")
    paths += [os.path.join(gui, f) for f in sorted(os.listdir(gui)) if f.endswith((".h", ".cpp"))]
    for p in paths:
        if not os.path.isfile(p) or os.path.basename(p) == "FlatControls.h":
            continue
        with open(p, encoding="utf-8", errors="replace") as f:
            b, e = count(f.read())
        if b or e:
            out[os.path.relpath(p, root).replace("\\", "/")] = (b, e)
    return out


def read_baseline(path=BASELINE):
    base = {}
    if os.path.isfile(path):
        for line in open(path, encoding="utf-8"):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            name, b, e = line.split()
            base[name] = (int(b), int(e))
    return base


def write_baseline(found, path=BASELINE):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# Phase 178.3: stock controls still to sweep, per file: stock-buttons bare-fields.\n"
                "# tools/control_style_check.py fails if a count rises or a new file appears.\n")
        for name in sorted(found):
            f.write(f"{name} {found[name][0]} {found[name][1]}\n")


def check(found, base):
    bad = []
    for name, (b, e) in sorted(found.items()):
        bb, be = base.get(name, (0, 0))
        if b > bb or e > be:
            bad.append(f"{name}: {b} stock button(s), {e} bare field(s); allowed {bb} and {be}. "
                       "Use gui/FlatControls.h (flat::Button, flat::Prepare, flat::HandleMessage).")
    return bad


def self_test():
    fails = []
    ok = lambda c, w: (print(("  ok    " if c else "  FAIL  ") + w), c or fails.append(w))
    ok(count('mk(L"BUTTON", L"RUN", BS_PUSHBUTTON | WS_TABSTOP, 3);') == (1, 0), "a stock push button counts")
    ok(count('mk(L"BUTTON", L"RUN", BS_OWNERDRAW, 3);') == (0, 0), "an owner-drawn button does not")
    ok(count('mk(L"BUTTON", L"x", BS_AUTOCHECKBOX, 3);') == (1, 0), "a check box with no colouring counts")
    ok(count('case WM_CTLCOLORSTATIC: mk(L"BUTTON", L"x", BS_AUTOCHECKBOX, 3);') == (0, 0),
       "a check box in a window that colours statics does not")
    ok(count('mk(L"EDIT", L"", ES_MULTILINE, 4);') == (0, 1), "an edit with no WM_CTLCOLOREDIT counts")
    ok(count('#include "FlatControls.h"\nmk(L"EDIT", L"", 0, 4);') == (0, 0), "an edit beside FlatControls does not")
    ok(count('case WM_CTLCOLORLISTBOX: mk(L"LISTBOX", L"", 0, 4);') == (0, 0), "a list in a window that colours lists does not")
    ok(count('case WM_CTLCOLORLISTBOX: mk(L"EDIT", L"", 0, 4);') == (0, 1), "an edit needs WM_CTLCOLOREDIT, not the list colour")
    ok(count('// mk(L"BUTTON", L"x", BS_PUSHBUTTON, 1);') == (0, 0), "comments are ignored")
    ok(count('if (_wcsicmp(cls, L"Button") == 0) return;') == (0, 0), "a class-name comparison is not a creation")
    ok(count('static const T k[] = {{L"EDIT", 1}, {L"BUTTON", 2}};') == (0, 0), "a table of class names is not a creation")
    ok(count('HWND b = CreateWindowExW(0, L"BUTTON", L"x", WS_CHILD | BS_PUSHBUTTON, 0,0,1,1, p, 0, 0, 0);') == (1, 0),
       "CreateWindowExW with a stock button counts")
    ok(check({"a.h": (2, 0)}, {"a.h": (1, 0)}) and not check({"a.h": (1, 0)}, {"a.h": (2, 0)}),
       "a rise fails, a fall passes")
    ok(bool(check({"new.h": (1, 0)}, {})), "a new file with a stock control fails")
    print("SELF-TEST " + ("PASSED" if not fails else "FAILED"))
    return 1 if fails else 0


if __name__ == "__main__":
    if "--self-test" in sys.argv:
        sys.exit(self_test())
    found = scan()
    if "--baseline" in sys.argv:
        write_baseline(found)
        print(f"Baseline written: {len(found)} file(s), {sum(b for b, _ in found.values())} stock button(s), "
              f"{sum(e for _, e in found.values())} bare field(s)")
        sys.exit(0)
    bad = check(found, read_baseline())
    for b in bad:
        print("::error::" + b)
    print(f"{len(found)} file(s) still to sweep; " + ("FAILED" if bad else "no new stock controls"))
    sys.exit(1 if bad else 0)
