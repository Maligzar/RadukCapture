#!/usr/bin/env python3
"""One UI for both builds (the owner, 2026-12-12).

"I think that there is a UI gap between the Emulator and the Hardware build.
The panels in the emulator look more current." An audit found no gap in the
code: the two configurations compile the same panels, and every
RADUK_EMULATOR region swaps a device, a test scenario or a log line, never a
panel. The gap was a hardware exe that nothing rebuilt after a pull (see
src/core/BuildFreshness.h and launch_hardware.bat).

This check keeps it that way. It reads every `#if`/`#ifdef`/`#ifndef` that
names RADUK_EMULATOR under src/ and the table in docs/Build-Parity.md, and
fails when:

  - a file's count of RADUK_EMULATOR regions differs from the table (a new
    region must be added to the table with the reason it is not UI);
  - a region contains UI code (a window, a control, a panel, drawing, a
    notice) and is not one the table's "Allowed to draw" list names;
  - a launcher (launch_emulator.bat, launch_hardware.bat) is missing, or
    can start its exe without building it first.

Usage:
  python tools/build_parity_check.py            # check the repository
  python tools/build_parity_check.py --self-test
"""
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
DOC = os.path.join(ROOT, "docs", "Build-Parity.md")
SRC = os.path.join(ROOT, "src")
LAUNCHERS = {
    "launch_emulator.bat": "build_emulator.bat",
    "launch_hardware.bat": "--build build ",
}

OPEN_RE = re.compile(r"^\s*#\s*if(n?def)?\b")
END_RE = re.compile(r"^\s*#\s*endif\b")
# Calls that make or change something on screen. Deliberately broad: a
# false hit costs one line in the table, a miss costs a panel that exists
# in one build only.
UI_RE = re.compile(
    r"CreateWindow|ShowWindow|SetWindowPos|MoveWindow|SetWindowText|"
    r"\bAdd(Button|Tab|Row|Toggle|Control|Section)\b|"
    r"\b\w*Panel\w*\s*[.(]|\b\w*(Window|Dialog)\s*\.\s*(Create|Show|Open)\(|"
    r"\b(notifBar|statusBar|toolbar|controlPanel|window)\s*\.|"
    r"Draw[A-Z]\w*\(|Fill[A-Z]\w*\(|SetTextColor|MessageBox"
)


def strip_comment(line):
    i = line.find("//")
    return line if i < 0 else line[:i]


def regions(text):
    """[(first_line, last_line, body_lines)] for each RADUK_EMULATOR region,
    outermost regions only (a nested #if inside one belongs to it)."""
    out, stack = [], []
    lines = text.split("\n")
    for i, raw in enumerate(lines):
        if OPEN_RE.match(raw):
            stack.append((i, "RADUK_EMULATOR" in raw))
        elif END_RE.match(raw) and stack:
            start, emu = stack.pop()
            if emu and not any(e for _, e in stack):
                out.append((start + 1, i + 1, lines[start:i + 1]))
    return out


def ui_lines(body):
    return [b.strip() for b in body if UI_RE.search(strip_comment(b))]


def read_table(doc_text):
    """({path: count}, [allowed markers]) from docs/Build-Parity.md."""
    counts, allowed = {}, []
    if "## Regions" not in doc_text or "## Allowed to draw" not in doc_text:
        raise ValueError("docs/Build-Parity.md needs '## Regions' and '## Allowed to draw'")
    regions_part = doc_text.split("## Regions", 1)[1].split("\n## ", 1)[0]
    for line in regions_part.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if not line.strip().startswith("|") or len(cells) < 3:
            continue
        path, n = cells[0].strip("`"), cells[1]
        if path in ("file", "") or set(path) <= set("-: "):
            continue
        if not n.isdigit():
            raise ValueError("count for %s is not a number: %r" % (path, n))
        counts[path] = int(n)
    allowed_part = doc_text.split("## Allowed to draw", 1)[1].split("\n## ", 1)[0]
    allowed = re.findall(r"^\s*-\s*`([^`]+)`", allowed_part, re.M)
    return counts, allowed


def scan(files):
    """files: {relpath: text} -> {relpath: [regions]} for files with any."""
    found = {}
    for rel, text in files.items():
        r = regions(text)
        if r:
            found[rel] = r
    return found


def check(files, doc_text, launchers):
    problems = []
    counts, allowed = read_table(doc_text)
    found = scan(files)
    for rel in sorted(set(found) | set(counts)):
        have, want = len(found.get(rel, [])), counts.get(rel, 0)
        if have != want:
            where = ", ".join("line %d" % a for a, _, _ in found.get(rel, []))
            problems.append(
                "%s has %d RADUK_EMULATOR region(s), docs/Build-Parity.md says %d%s. "
                "A region may swap a device, a scenario or a log line, never a panel: "
                "add it to the table with its reason." % (rel, have, want, " (" + where + ")" if where else ""))
    for rel, regs in sorted(found.items()):
        for a, b, body in regs:
            ui = ui_lines(body)
            if not ui:
                continue
            text = "\n".join(body)
            if any(m in text for m in allowed):
                continue
            problems.append(
                "%s:%d-%d is compiled into one build only and draws UI (%s). Both builds "
                "must show the same panels: move the difference behind the device layer, "
                "or list the region under 'Allowed to draw' with why." % (rel, a, b, ui[0][:80]))
    for name, build_mark in LAUNCHERS.items():
        text = launchers.get(name)
        if text is None:
            problems.append("%s is missing: every build needs a launcher that builds before it starts" % name)
            continue
        low = text.lower()
        s, m = low.find("start \"\""), low.find(build_mark.lower())
        if s < 0:
            problems.append("%s never starts the exe" % name)
        elif m < 0 or m > s:
            problems.append("%s starts the exe without building it first (%r before start)" % (name, build_mark))
    return problems, found


def repo_files():
    files = {}
    for dp, _, fs in os.walk(SRC):
        for f in fs:
            if f.endswith((".h", ".hpp", ".cpp", ".cc", ".inl")):
                p = os.path.join(dp, f)
                with open(p, encoding="utf-8", errors="replace") as fh:
                    files[os.path.relpath(p, ROOT).replace(os.sep, "/")] = fh.read()
    return files


def repo_launchers():
    out = {}
    for name in LAUNCHERS:
        p = os.path.join(ROOT, name)
        if os.path.exists(p):
            with open(p, encoding="utf-8", errors="replace") as fh:
                out[name] = fh.read()
    return out


def self_test():
    fails = []

    def expect(cond, what):
        print("  [%s] %s" % ("PASS" if cond else "FAIL", what))
        if not cond:
            fails.append(what)

    doc = ("# x\n\n## Regions\n\n| file | regions | why |\n|---|---|---|\n"
           "| `src/a.cpp` | 1 | device |\n\n## Allowed to draw\n\n- `ShowStartupDialog` hardware scan\n")
    good_l = {"launch_emulator.bat": 'call "%~dp0build_emulator.bat"\nstart "" x',
              "launch_hardware.bat": 'cmake --build build --config Release\nstart "" x'}
    dev = "int a;\n#ifdef RADUK_EMULATOR\nCameraEmulator cam;\n#else\nASICamera cam;\n#endif\n"
    p, _ = check({"src/a.cpp": dev}, doc, good_l)
    expect(p == [], "a device swap listed in the table passes")
    p, _ = check({"src/a.cpp": dev + dev}, doc, good_l)
    expect(any("2 RADUK_EMULATOR region" in x for x in p), "an unlisted second region fails")
    nested = "#ifdef RADUK_EMULATOR\n#if X\n#endif\n#ifdef RADUK_EMULATOR\n#endif\n#endif\n"
    p, _ = check({"src/a.cpp": nested}, doc, good_l)
    expect(p == [], "nested #if inside a region counts once")
    panel = "#ifndef RADUK_EMULATOR\n    usbPanel.Create(hwnd);\n#endif\n"
    p, _ = check({"src/a.cpp": panel}, doc, good_l)
    expect(any("draws UI" in x for x in p), "a panel in one build only fails")
    p, _ = check({"src/a.cpp": "#ifdef RADUK_EMULATOR\n  notifBar.NotifyWarn(L\"x\");\n#endif\n"}, doc, good_l)
    expect(any("draws UI" in x for x in p), "a notice in one build only fails")
    dlg = "#ifndef RADUK_EMULATOR\nstatic bool ShowStartupDialog() { CreateWindowExW(0); }\n#endif\n"
    p, _ = check({"src/a.cpp": dlg}, doc, good_l)
    expect(p == [], "a region on the 'Allowed to draw' list passes")
    p, _ = check({"src/a.cpp": "#ifdef RADUK_EMULATOR\n  // window.Show() in a comment\n  Log(\"x\");\n#endif\n"}, doc, good_l)
    expect(p == [], "UI words in a comment are not UI")
    p, _ = check({"src/a.cpp": dev}, doc, {"launch_emulator.bat": good_l["launch_emulator.bat"]})
    expect(any("launch_hardware.bat is missing" in x for x in p), "a missing launcher fails")
    p, _ = check({"src/a.cpp": dev}, doc, {"launch_emulator.bat": good_l["launch_emulator.bat"],
                                          "launch_hardware.bat": 'start "" x\ncmake --build build '})
    expect(any("without building" in x for x in p), "a launcher that starts before it builds fails")
    p, _ = check({}, doc, good_l)
    expect(any("says 1" in x for x in p), "a table row for a region that is gone fails")
    try:
        read_table("no sections")
        expect(False, "a doc without its sections is refused")
    except ValueError:
        expect(True, "a doc without its sections is refused")
    return 1 if fails else 0


def main():
    if "--self-test" in sys.argv:
        return self_test()
    with open(DOC, encoding="utf-8") as fh:
        doc = fh.read()
    problems, found = check(repo_files(), doc, repo_launchers())
    total = sum(len(v) for v in found.values())
    if "--list" in sys.argv:
        for rel, regs in sorted(found.items()):
            for a, b, body in regs:
                print("%s:%d-%d%s" % (rel, a, b, "  UI" if ui_lines(body) else ""))
    if problems:
        print("Build parity: %d problem(s)" % len(problems))
        for p in problems:
            print("  - " + p)
        return 1
    print("Build parity: %d RADUK_EMULATOR regions in %d files, none draws a panel; "
          "both launchers build first." % (total, len(found)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
