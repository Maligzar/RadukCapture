#!/usr/bin/env python3
"""Architecture stage 1, A1.2 onward (backlog 1.11): a moved block is unchanged.

docs/ARCHITECTURE-PLAN.md section 7: each feature block leaves RunApp for
its own file under src/wiring/ as `WireX(AppShell& s)`, with its body
unchanged. This check proves it, on the text, for every block a pull
request adds or changes:

  * The block sits between two marker lines in a src/wiring/ file:

        // move_check: moved from RunApp
        ...the lines that were in RunApp...
        // move_check: end

  * Every line between the function's opening brace and the first marker
    binds one of the shell's members under its old name, and nothing else:

        WebSocketServer& wsServer = s.wsServer.get();

    so the body reads exactly as it did in RunApp (the "but for `s.`" of
    the plan, done once, at the top).

  * The block's lines appear, in order and contiguous, in the base
    commit's src/main.cpp, and no longer appear in this commit's: it was
    moved, not copied, and not edited on the way. Indentation is ignored,
    nothing else is: comments and blank lines count.

A block already on the base commit's src/wiring/ (word for word) was
checked when it moved and is skipped, so the check runs on master too.

  python tools/move_check.py --base REF    check against REF (CI: HEAD^1)
  python tools/move_check.py --self-test
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
MAIN_REL = "src/main.cpp"
WIRING_REL = "src/wiring"
BEGIN = "// move_check: moved from RunApp"
END = "// move_check: end"
FUNC = re.compile(r"^(?:static\s+)?(?:inline\s+)?void\s+(Wire\w+)\s*\(\s*(?:raduk::)?AppShell\s*&\s*s\s*\)\s*\{\s*$")
BIND = re.compile(r"^[\w:<>,\s*]*?&\s*(\w+)\s*=\s*s\.(\w+)\.get\(\)\s*;\s*$")


def norm(lines):
    return [l.strip() for l in lines]


def blocks_in(text, where):
    """[(function name, block lines)] in one wiring file; problems as a list."""
    lines = text.splitlines()
    out, problems = [], []
    i = 0
    while i < len(lines):
        m = FUNC.match(lines[i].strip())
        if not m:
            if lines[i].strip() == BEGIN:
                problems.append("%s:%d: marker outside a Wire function's opening binds" % (where, i + 1))
            i += 1
            continue
        name = m.group(1)
        j = i + 1
        while j < len(lines) and lines[j].strip() != BEGIN:
            if FUNC.match(lines[j].strip()) or lines[j].strip() == END:
                break
            j += 1
        if j >= len(lines) or lines[j].strip() != BEGIN:
            problems.append("%s:%d: %s has no `%s` line" % (where, i + 1, name, BEGIN))
            i = max(j, i + 1)
            continue
        for n in range(i + 1, j):
            s = lines[n].strip()
            if s and not s.startswith("//"):
                b = BIND.match(s)
                if not b or b.group(1) != b.group(2):
                    problems.append("%s:%d: %s: only `T& name = s.name.get();` may come before the "
                                    "moved block: %s" % (where, n + 1, name, s))
        k = j + 1
        while k < len(lines) and lines[k].strip() != END:
            if lines[k].strip() == BEGIN:
                break
            k += 1
        if k >= len(lines) or lines[k].strip() != END:
            problems.append("%s:%d: %s's block has no `%s` line" % (where, j + 1, name, END))
            i = k
            continue
        block = lines[j + 1:k]
        if not any(l.strip() for l in block):
            problems.append("%s:%d: %s's block is empty" % (where, j + 1, name))
        else:
            out.append((name, block))
        i = k + 1
    return out, problems


def contains(haystack, needle):
    """True when needle's lines appear contiguous in haystack (both normalized)."""
    n = len(needle)
    if n == 0:
        return False
    first = needle[0]
    for i in range(len(haystack) - n + 1):
        if haystack[i] == first and haystack[i:i + n] == needle:
            return True
    return False


def check(head_main, head_wiring, base_main, base_wiring):
    """head_wiring / base_wiring: {relative path: text}. Returns (problems, checked)."""
    problems, checked = [], []
    base_blocks = set()
    for rel, text in base_wiring.items():
        for _, block in blocks_in(text, rel)[0]:
            base_blocks.add(tuple(norm(block)))
    hm, bm = norm(head_main.splitlines()), norm(base_main.splitlines())
    for rel in sorted(head_wiring):
        found, bad = blocks_in(head_wiring[rel], rel)
        problems += bad
        for name, block in found:
            nb = norm(block)
            if tuple(nb) in base_blocks:
                continue
            checked.append("%s %s (%d lines)" % (rel, name, len(block)))
            if not contains(bm, nb):
                problems.append("%s: %s: the block is not, word for word, in the base's %s "
                                "(edited on the way, or never there)" % (rel, name, MAIN_REL))
            elif contains(hm, nb):
                problems.append("%s: %s: the block is still in %s (copied, not moved)"
                                % (rel, name, MAIN_REL))
    return problems, checked


def _git(root, *args):
    r = subprocess.run(["git", *args], cwd=root, capture_output=True, text=True,
                       encoding="utf-8", errors="replace")
    return r.returncode, r.stdout


def read_tree(root, ref):
    """(main text, {wiring rel: text}) at ref, or None when ref is unknown."""
    rc, main = _git(root, "show", "%s:%s" % (ref, MAIN_REL))
    if rc != 0:
        return None
    rc, names = _git(root, "ls-tree", "-r", "--name-only", ref, "--", WIRING_REL)
    wiring = {}
    for n in names.splitlines():
        if n.endswith((".h", ".cpp", ".inl")):
            rc2, t = _git(root, "show", "%s:%s" % (ref, n))
            if rc2 == 0:
                wiring[n] = t
    return main, wiring


def read_work(root):
    with open(os.path.join(root, MAIN_REL), encoding="utf-8", errors="replace") as fh:
        main = fh.read()
    wiring = {}
    d = os.path.join(root, WIRING_REL)
    if os.path.isdir(d):
        for dirpath, _, files in os.walk(d):
            for f in files:
                if f.endswith((".h", ".cpp", ".inl")):
                    p = os.path.join(dirpath, f)
                    with open(p, encoding="utf-8", errors="replace") as fh:
                        wiring[os.path.relpath(p, root).replace("\\", "/")] = fh.read()
    return main, wiring


def run(root, base, out=sys.stdout):
    got = read_tree(root, base)
    if got is None:
        print("move_check: cannot read %s at %s" % (MAIN_REL, base), file=out)
        return 2
    base_main, base_wiring = got
    head_main, head_wiring = read_work(root)
    problems, checked = check(head_main, head_wiring, base_main, base_wiring)
    for c in checked:
        print("move_check: checked %s" % c, file=out)
    if problems:
        for p in problems:
            print("move_check: " + p, file=out)
        print("move_check: FAILED (%d problem(s)). A block moves out of RunApp unchanged; "
              "see docs/ARCHITECTURE-PLAN.md section 7, A1.2." % len(problems), file=out)
        return 1
    print("move_check: OK (%d new or changed block(s) against %s)" % (len(checked), base), file=out)
    return 0


def self_test():
    fails = []

    def expect(cond, what):
        if not cond:
            fails.append(what)

    base_main = ("int main() {\n"
                 "    int a = 0;\n"
                 "    // the block\n"
                 "    {\n"
                 "        x.Start(1);\n"
                 "\n"
                 "    }\n"
                 "    return a;\n"
                 "}\n")
    head_main = ("int main() {\n"
                 "    int a = 0;\n"
                 "    WireX(shell);\n"
                 "    return a;\n"
                 "}\n")
    good = ("static void WireX(raduk::AppShell& s) {\n"
            "    Thing& x = s.x.get();\n"
            "    // move_check: moved from RunApp\n"
            "    // the block\n"
            "    {\n"
            "        x.Start(1);\n"
            "\n"
            "    }\n"
            "    // move_check: end\n"
            "}\n")
    p, c = check(head_main, {"src/wiring/WireX.h": good}, base_main, {})
    expect(not p and len(c) == 1, "a clean move passes: %r" % p)

    p, c = check(head_main, {"src/wiring/WireX.h": good.replace("Start(1)", "Start(2)")}, base_main, {})
    expect(len(p) == 1 and "word for word" in p[0], "an edit fails: %r" % p)

    p, c = check(base_main, {"src/wiring/WireX.h": good}, base_main, {})
    expect(len(p) == 1 and "copied" in p[0], "a copy fails: %r" % p)

    p, c = check(head_main, {"src/wiring/WireX.h": good.replace("s.x.get()", "s.y.get()")}, base_main, {})
    expect(len(p) == 1 and "only" in p[0], "a bind under another name fails: %r" % p)

    extra = good.replace("    Thing& x = s.x.get();\n", "    Thing& x = s.x.get();\n    x.Reset();\n")
    p, c = check(head_main, {"src/wiring/WireX.h": extra}, base_main, {})
    expect(len(p) == 1 and "only" in p[0], "code before the block fails: %r" % p)

    p, c = check(head_main, {"src/wiring/WireX.h": good.replace("    // move_check: end\n", "")}, base_main, {})
    expect(len(p) == 1 and "no `// move_check: end`" in p[0], "a missing end fails: %r" % p)

    p, c = check(head_main, {"src/wiring/WireX.h": good.replace("    // move_check: moved from RunApp\n", "")},
                 base_main, {})
    expect(p and "no `// move_check: moved" in p[0], "a missing begin fails: %r" % p)

    p, c = check(head_main, {"src/wiring/WireX.h": good.replace("\n        x.Start", "\n    x.Start")},
                 base_main, {})
    expect(not p, "indentation is ignored: %r" % p)

    # Already moved (on master): skipped, though main.cpp no longer has it.
    p, c = check(head_main, {"src/wiring/WireX.h": good}, head_main, {"src/wiring/WireX.h": good})
    expect(not p and not c, "a block already on the base is skipped: %r %r" % (p, c))

    # Through git, end to end.
    tmp = tempfile.mkdtemp(prefix="move_check_")
    try:
        def w(rel, text):
            path = os.path.join(tmp, rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w", encoding="utf-8", newline="\n") as fh:
                fh.write(text)
        g = lambda *a: subprocess.run(["git", *a], cwd=tmp, capture_output=True, text=True)
        g("init", "-q")
        g("config", "user.email", "t@example.invalid")
        g("config", "user.name", "t")
        w(MAIN_REL, base_main)
        g("add", "-A")
        g("commit", "-q", "-m", "base")
        w(MAIN_REL, head_main)
        w("src/wiring/WireX.h", good)
        r = run(tmp, "HEAD", out=open(os.devnull, "w"))
        expect(r == 0, "git: a clean move passes (%d)" % r)
        w("src/wiring/WireX.h", good.replace("Start(1)", "Start(9)"))
        r = run(tmp, "HEAD", out=open(os.devnull, "w"))
        expect(r == 1, "git: an edit fails (%d)" % r)
        r = run(tmp, "no-such-ref", out=open(os.devnull, "w"))
        expect(r == 2, "git: an unknown base is an error (%d)" % r)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    for f in fails:
        print("move_check self-test FAILED: " + f)
    if not fails:
        print("move_check self-test: OK")
    return 1 if fails else 0


def main(argv):
    if "--self-test" in argv:
        return self_test()
    if "--base" in argv:
        i = argv.index("--base")
        if i + 1 >= len(argv):
            print(__doc__)
            return 2
        return run(ROOT, argv[i + 1])
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
