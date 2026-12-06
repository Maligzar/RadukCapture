#!/usr/bin/env python3
"""The app's version, counted from git the same way CMakeLists.txt counts it.

PATCH is master's first-parent commit count minus RADUK_PATCH_ZERO_COUNT in
src/Version.h, taken at the commit where HEAD meets origin/master. A build
past that commit gets a tag, "+<commits past>.<short hash>"; no git or a
shallow clone gives PATCH 0 and "+nogit" or "+shallow". See src/Version.h.

  python tools/app_version.py                  3.3.169 (or 3.3.169+2.ab12cd3)
  python tools/app_version.py --plain          3.3.169 (the number only)
  python tools/app_version.py --zero-count     the RADUK_PATCH_ZERO_COUNT for a MINOR cut now
  python tools/app_version.py --expect FILE    exit 1 unless FILE (CMake's RadukVersion.txt) agrees
  python tools/app_version.py --self-test
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def _git(root, *args):
    try:
        r = subprocess.run(["git", *args], cwd=root, capture_output=True, text=True)
    except OSError:
        return None
    return r.stdout.strip() if r.returncode == 0 else None


def header_parts(root):
    with open(os.path.join(root, "src", "Version.h"), encoding="utf-8") as fh:
        text = fh.read()
    out = {}
    for key in ("RADUK_VERSION_MAJOR", "RADUK_VERSION_MINOR", "RADUK_PATCH_ZERO_COUNT"):
        m = re.search(r"#define\s+%s\s+(\d+)" % key, text)
        if not m:
            raise SystemExit("app_version: %s not found in src/Version.h" % key)
        out[key] = int(m.group(1))
    return out


def compute(root=ROOT):
    """(number, tag, commit), the same as CMakeLists.txt's version block."""
    h = header_parts(root)
    major, minor, zero = h["RADUK_VERSION_MAJOR"], h["RADUK_VERSION_MINOR"], h["RADUK_PATCH_ZERO_COUNT"]
    patch, tag, commit = 0, "+nogit", "unknown"
    if os.path.exists(os.path.join(root, ".git")):
        commit = _git(root, "rev-parse", "--short=7", "HEAD")
        if not commit:
            commit = "unknown"
        elif _git(root, "rev-parse", "--is-shallow-repository") == "true":
            tag = "+shallow"
        else:
            base = _git(root, "merge-base", "HEAD", "origin/master") or "HEAD"
            count = _git(root, "rev-list", "--count", "--first-parent", base)
            ahead = _git(root, "rev-list", "--count", "--first-parent", base + "..HEAD")
            if count and count.isdigit() and int(count) >= zero:
                patch = int(count) - zero
                tag = "+%s.%s" % (ahead, commit) if ahead and ahead.isdigit() and int(ahead) > 0 else ""
            else:
                tag = "+nocount"
    return "%d.%d.%d" % (major, minor, patch), tag, commit


def zero_count(root=ROOT):
    ref = "origin/master" if _git(root, "rev-parse", "--verify", "-q", "origin/master") else "HEAD"
    return int(_git(root, "rev-list", "--count", "--first-parent", ref) or 0)


def self_test():
    fails = []

    def ok(cond, what):
        print(("  ok   " if cond else "  FAIL ") + what)
        if not cond:
            fails.append(what)

    d = tempfile.mkdtemp(prefix="appver_")
    try:
        g = lambda *a: subprocess.run(["git", *a], cwd=d, check=True, capture_output=True)
        g("init", "-q", "-b", "master")
        g("config", "user.email", "t@example.invalid")
        g("config", "user.name", "t")
        os.makedirs(os.path.join(d, "src"))
        with open(os.path.join(d, "src", "Version.h"), "w") as f:
            f.write("#define RADUK_VERSION_MAJOR 3\n#define RADUK_VERSION_MINOR 3\n"
                    "#define RADUK_PATCH_ZERO_COUNT 2\n")
        g("add", "-A")
        for i in range(5):
            g("commit", "-q", "--allow-empty", "-m", "m%d" % i)
        ok(compute(d)[:2] == ("3.3.3", ""), "no origin/master: HEAD's own count, 5 - 2 = 3, no tag")
        g("update-ref", "refs/remotes/origin/master", "HEAD")
        ok(compute(d)[:2] == ("3.3.3", ""), "at origin/master, no tag")
        g("checkout", "-q", "-b", "feature")
        g("commit", "-q", "--allow-empty", "-m", "f1")
        g("commit", "-q", "--allow-empty", "-m", "f2")
        n, tag, c = compute(d)
        ok(n == "3.3.3" and tag == "+2." + c, "branch two commits past master: 3.3.3+2.<hash>")
        g("checkout", "-q", "master")
        g("commit", "-q", "--allow-empty", "-m", "m5")
        g("update-ref", "refs/remotes/origin/master", "HEAD")
        g("checkout", "-q", "feature")
        n, tag, c = compute(d)
        ok(n == "3.3.3" and tag == "+2." + c, "master moved on: the branch keeps the number it left master at")
        g("checkout", "-q", "master")
        g("merge", "-q", "--no-ff", "-m", "merge feature", "feature")
        g("update-ref", "refs/remotes/origin/master", "HEAD")
        ok(compute(d)[:2] == ("3.3.5", ""), "a merge commit adds one, however many commits it brings")
        ok(zero_count(d) == 7, "zero count is origin/master's first-parent count")
        with open(os.path.join(d, "v.txt"), "w") as f:
            f.write(compute(d)[0] + compute(d)[1] + "\n")
        ok(main(["--expect", os.path.join(d, "v.txt")], d) == 0, "--expect agrees with itself")
        with open(os.path.join(d, "v.txt"), "w") as f:
            f.write("9.9.9\n")
        ok(main(["--expect", os.path.join(d, "v.txt")], d) == 1, "--expect catches a disagreement")
        shutil.rmtree(os.path.join(d, ".git"), onerror=lambda fn, p, e: (os.chmod(p, 0o700), fn(p)))
        ok(compute(d)[:2] == ("3.3.0", "+nogit"), "no git: PATCH 0, +nogit")
    finally:
        shutil.rmtree(d, ignore_errors=True)
    print("app_version self-test: %s" % ("PASS" if not fails else "%d FAILED" % len(fails)))
    return 1 if fails else 0


def main(argv, root=ROOT):
    if "--self-test" in argv:
        return self_test()
    if "--zero-count" in argv:
        print(zero_count(root))
        return 0
    number, tag, _ = compute(root)
    if "--expect" in argv:
        path = argv[argv.index("--expect") + 1]
        have = open(path, encoding="utf-8").read().strip()
        if have != number + tag:
            print("app_version: CMake says %s, tools/app_version.py says %s%s. "
                  "The two rules have drifted apart." % (have, number, tag))
            return 1
        print("app_version: CMake and tools/app_version.py agree on %s" % have)
        return 0
    print(number if "--plain" in argv else number + tag)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
