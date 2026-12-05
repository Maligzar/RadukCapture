#!/usr/bin/env python3
"""The Phase History's new rows: one file per pull request, folded in later.

Every pull request used to add its row at the top of the Phase History table
in RadukCapture-Help.md, with the version it had bumped to. Two open PRs
then always conflicted there (and on src/Version.h), and each merge sent the
rest back through the two-hour Windows CI. Now:

  * A pull request adds ONE file, docs/phase-history/<phase>-<slug>.md,
    holding one table row with `next` for the version:

        | next | 197.1 | What the user gets, in the Help's words. |

    No two PRs touch the same file, so nothing conflicts. It does not edit
    the Phase History table or the version (src/Version.h counts PATCH from
    git; see there).

  * Now and then (any time, any number of rows at once) someone runs
    `python tools/phase_history.py --fold` on an up-to-date master checkout
    and opens a docs-only PR with the result. For each file on origin/master
    it finds the merge that brought the file in, reads the version that
    merge became (the same count tools/app_version.py makes), writes the row
    into the table with that number and deletes the file. A fold conflicts
    with nothing, because no other PR edits the table.

  python tools/phase_history.py --check            files well formed, table holds no `next`
  python tools/phase_history.py --fold [--ref R]   fold files that are on R (default origin/master)
  python tools/phase_history.py --pr-guard BASE    CI on a PR: no versioned row added to the
                                                   table (except by a fold), no literal version
                                                   put back in src/Version.h
  python tools/phase_history.py --self-test
"""
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HELP = "RadukCapture-Help.md"
DIR = os.path.join("docs", "phase-history")
ROW = re.compile(r"^\|\s*next\s*\|\s*([^|]+?)\s*\|(.+)\|\s*$")
VER_ROW = re.compile(r"^\|\s*(\d+)\.(\d+)\.(\d+)\s*\|")


def _git(root, *args):
    r = subprocess.run(["git", *args], cwd=root, capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else None


def fragments(root):
    """[(relative path, row text)] for every fragment file, sorted by name."""
    out = []
    for p in sorted(glob.glob(os.path.join(root, DIR, "*.md"))):
        if os.path.basename(p).lower() == "readme.md":
            continue
        with open(p, encoding="utf-8") as fh:
            out.append((os.path.relpath(p, root).replace("\\", "/"), fh.read()))
    return out


def fragment_row(text):
    """The one `| next | ... |` row in a fragment, or None if it is not exactly one."""
    rows = [l for l in text.splitlines() if l.strip()]
    if len(rows) != 1 or not ROW.match(rows[0]):
        return None
    return rows[0].strip()


def check(root=ROOT):
    bad = []
    for path, text in fragments(root):
        if fragment_row(text) is None:
            bad.append("%s: must hold exactly one row, `| next | <phase> | <what changed> |`" % path)
    with open(os.path.join(root, HELP), encoding="utf-8") as fh:
        for n, line in enumerate(fh, 1):
            if re.match(r"^\|\s*next\s*\|", line):
                bad.append("%s:%d: a `next` row belongs in %s/, not in the table" % (HELP, n, DIR))
    for b in bad:
        print("phase_history: " + b)
    if not bad:
        print("phase_history: %d row(s) waiting to be folded, table clean" % len(fragments(root)))
    return 1 if bad else 0


def version_of_commit(root, commit):
    """The version a master commit got: its first-parent count minus that commit's zero count."""
    vh = _git(root, "show", "%s:src/Version.h" % commit) or ""
    parts = {}
    for key in ("RADUK_VERSION_MAJOR", "RADUK_VERSION_MINOR", "RADUK_PATCH_ZERO_COUNT"):
        m = re.search(r"#define\s+%s\s+(\d+)" % key, vh)
        if not m:
            return None
        parts[key] = int(m.group(1))
    count = int(_git(root, "rev-list", "--count", "--first-parent", commit) or 0)
    return "%d.%d.%d" % (parts["RADUK_VERSION_MAJOR"], parts["RADUK_VERSION_MINOR"],
                         count - parts["RADUK_PATCH_ZERO_COUNT"])


def vkey(v):
    return tuple(int(x) for x in v.split("."))


def fold(root=ROOT, ref="origin/master"):
    if _git(root, "rev-parse", "--verify", "-q", ref) is None:
        print("phase_history: %s not found; run `git fetch origin master` first" % ref)
        return 1
    if _git(root, "rev-parse", "--is-shallow-repository") == "true":
        print("phase_history: this clone is shallow; run `git fetch --unshallow` first")
        return 1
    rows, skipped = [], []
    for path, text in fragments(root):
        row = fragment_row(text)
        if row is None:
            print("phase_history: %s is malformed; run --check" % path)
            return 1
        # The merge on ref's first-parent line that brought the file in (the newest add).
        adds = _git(root, "log", "--first-parent", "--diff-filter=A", "--format=%H", ref, "--", path)
        commit = adds.splitlines()[0] if adds else None
        version = version_of_commit(root, commit) if commit else None
        if not version:
            skipped.append(path)
            continue
        m = ROW.match(row)
        rows.append((version, "| %s | %s |%s|" % (version, m.group(1), m.group(2)), path))
    if not rows:
        print("phase_history: nothing to fold" + (" (%d not on %s yet)" % (len(skipped), ref) if skipped else ""))
        return 0
    help_p = os.path.join(root, HELP)
    with open(help_p, encoding="utf-8") as fh:
        lines = fh.read().split("\n")
    start = next(i for i, l in enumerate(lines) if l.startswith("## Phase History"))
    # The table's newest row: new rows go just above it, newest first.
    best, at = None, None
    for i in range(start, len(lines)):
        m = VER_ROW.match(lines[i])
        if m:
            v = (int(m.group(1)), int(m.group(2)), int(m.group(3)))
            if best is None or v > best:
                best, at = v, i
        elif at is not None and lines[i].strip() == "" and lines[i - 1].startswith("|"):
            break                                     # end of the table
    if at is None:
        print("phase_history: no versioned row found in the Phase History table")
        return 1
    rows.sort(key=lambda r: vkey(r[0]), reverse=True)
    lines[at:at] = [r[1] for r in rows]
    with open(help_p, "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(lines))
    for _, _, path in rows:
        os.remove(os.path.join(root, path))
    print("phase_history: folded %d row(s): %s" % (len(rows), ", ".join(r[0] for r in rows)))
    if skipped:
        print("phase_history: left %d not yet on %s: %s" % (len(skipped), ref, ", ".join(skipped)))
    return 0


def pr_guard(root, base):
    """Fail a PR that edits versions the old way. A fold (it deletes fragment files) may add rows."""
    diff = _git(root, "diff", "--unified=0", base, "HEAD", "--", HELP, "src/Version.h")
    if diff is None:
        print("phase_history: could not diff against %s" % base)
        return 1
    deleted = _git(root, "diff", "--name-only", "--diff-filter=D", base, "HEAD", "--", DIR) or ""
    is_fold = bool(deleted.strip())
    bad, current = [], None
    for line in diff.splitlines():
        if line.startswith("+++ "):
            current = line[6:] if line.startswith("+++ b/") else None
            continue
        if not line.startswith("+") or line.startswith("+++"):
            continue
        body = line[1:]
        if current == HELP and VER_ROW.match(body) and not is_fold:
            bad.append("%s: a Phase History row with a version. Add docs/phase-history/<phase>-<slug>.md "
                       "holding `| next | <phase> | <text> |` instead; the version is filled in when it is "
                       "folded. Row: %s" % (HELP, body[:80]))
        if current == "src/Version.h" and re.match(r'\s*#define\s+RADUK_VERSION_[AW]\s+L?"\d', body):
            bad.append("src/Version.h: a literal version is back (%s). PATCH is counted from git now; "
                       "keep master's src/Version.h." % body.strip())
    # The switch from hand-written versions (PR 297): the first counted
    # number must be above the last literal one, or versions run backwards.
    base_vh = _git(root, "show", "%s:src/Version.h" % base) or ""
    lit = re.search(r'#define\s+RADUK_VERSION_A\s+"(\d+\.\d+\.\d+)"', base_vh)
    if lit and "RADUK_PATCH_ZERO_COUNT" in (_git(root, "show", "HEAD:src/Version.h") or ""):
        mine = version_of_commit(root, "HEAD")
        if mine and vkey(mine) <= vkey(lit.group(1)):
            bad.append("src/Version.h: merged now this builds as %s, not above %s on the base. Lower "
                       "RADUK_PATCH_ZERO_COUNT so the count starts above it." % (mine, lit.group(1)))
    for b in bad:
        print("::error::" + b)
    if not bad:
        print("phase_history: no hand-written versions in this PR" + (" (a fold)" if is_fold else ""))
    return 1 if bad else 0


def self_test():
    fails = []

    def ok(cond, what):
        print(("  ok   " if cond else "  FAIL ") + what)
        if not cond:
            fails.append(what)

    ok(fragment_row("| next | 197.1 | text |\n") == "| next | 197.1 | text |", "one next row is a fragment")
    ok(fragment_row("| next | 1 | a |\n| next | 2 | b |\n") is None, "two rows are refused")
    ok(fragment_row("| 3.3.1 | 1 | a |\n") is None, "a versioned row is refused")

    d = tempfile.mkdtemp(prefix="phist_")
    try:
        g = lambda *a: subprocess.run(["git", *a], cwd=d, check=True, capture_output=True)
        g("init", "-q", "-b", "master")
        g("config", "user.email", "t@example.invalid")
        g("config", "user.name", "t")
        os.makedirs(os.path.join(d, "src"))
        os.makedirs(os.path.join(d, DIR))
        def w(p, t):
            os.makedirs(os.path.dirname(os.path.join(d, p)), exist_ok=True)
            with open(os.path.join(d, p), "w", encoding="utf-8", newline="\n") as fh:
                fh.write(t)
        w("src/Version.h", "#define RADUK_VERSION_MAJOR 3\n#define RADUK_VERSION_MINOR 3\n"
                           "#define RADUK_PATCH_ZERO_COUNT 0\n")
        w(HELP, "# Help\n\n## Phase History\n\nintro\n\n| Version | Phase | Feature |\n|---|---|---|\n"
                "| v0.9 | 1 | old |\n| 3.3.1 | 10 | first |\n| 3.3.3 | 12 | third |\n| 3.3.2 | 11 | second |\n"
                "\n---\nfooter\n")
        g("add", "-A")
        g("commit", "-q", "-m", "base")                    # count 1
        g("commit", "-q", "--allow-empty", "-m", "two")    # count 2
        g("commit", "-q", "--allow-empty", "-m", "three")  # count 3
        ok(check(d) == 0, "clean table, no fragments: --check passes")
        w(DIR + "/197.0-usb.md", "| next | 197.0 | USB panel |\n")
        g("add", "-A")
        g("commit", "-q", "-m", "pr 197.0")                # count 4 -> 3.3.4
        g("checkout", "-q", "-b", "side", "HEAD~1")
        w(DIR + "/183.7-mover.md", "| next | 183.7 | mover |\n")
        g("add", "-A")
        g("commit", "-q", "-m", "mover")
        g("checkout", "-q", "master")
        g("merge", "-q", "--no-ff", "-m", "merge mover", "side")   # count 5 -> 3.3.5
        g("update-ref", "refs/remotes/origin/master", "HEAD")
        ok(pr_guard(d, "HEAD~1") == 0, "a PR that adds a fragment passes the guard")
        w(DIR + "/199.0-later.md", "| next | 199.0 | not merged yet |\n")   # local only
        ok(check(d) == 0, "three fragments are well formed")
        ok(fold(d) == 0, "fold runs")
        text = open(os.path.join(d, HELP), encoding="utf-8").read()
        order = [l.split("|")[1].strip() for l in text.splitlines() if VER_ROW.match(l)]
        ok(order == ["3.3.1", "3.3.5", "3.3.4", "3.3.3", "3.3.2"],
           "rows numbered by their merge and placed above the newest, newest first: %s" % order)
        ok("| 3.3.5 | 183.7 | mover |" in text, "a merge commit's row takes the merge's number")
        ok(not os.path.exists(os.path.join(d, DIR, "197.0-usb.md")), "folded files are deleted")
        ok(os.path.exists(os.path.join(d, DIR, "199.0-later.md")), "a file not on master yet is left")
        ok(text.endswith("\n---\nfooter\n"), "the rest of the file is untouched")
        os.remove(os.path.join(d, DIR, "199.0-later.md"))
        g("add", "-A")
        g("commit", "-q", "-m", "fold")
        ok(pr_guard(d, "HEAD~1") == 0, "a fold may add versioned rows")
        w(HELP, open(os.path.join(d, HELP), encoding="utf-8").read().replace(
            "| 3.3.5 |", "| 3.3.9 | 200 | old habit |\n| 3.3.5 |"))
        g("add", "-A")
        g("commit", "-q", "-m", "old habit")
        ok(pr_guard(d, "HEAD~1") == 1, "a hand-numbered row in a PR is refused")
        w("src/Version.h", open(os.path.join(d, "src/Version.h")).read() + '#define RADUK_VERSION_A "3.3.9"\n')
        g("add", "-A")
        g("commit", "-q", "-m", "literal")
        ok(pr_guard(d, "HEAD~1") == 1, "a literal version back in Version.h is refused")
        w(HELP, open(os.path.join(d, HELP), encoding="utf-8").read() + "| next | 1 | x |\n")
        ok(check(d) == 1, "a next row in the table fails --check")
    finally:
        shutil.rmtree(d, ignore_errors=True)
    print("phase_history self-test: %s" % ("PASS" if not fails else "%d FAILED" % len(fails)))
    return 1 if fails else 0


def main(argv):
    if "--self-test" in argv:
        return self_test()
    if "--fold" in argv:
        ref = argv[argv.index("--ref") + 1] if "--ref" in argv else "origin/master"
        return fold(ROOT, ref)
    if "--pr-guard" in argv:
        return pr_guard(ROOT, argv[argv.index("--pr-guard") + 1])
    return check(ROOT)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
