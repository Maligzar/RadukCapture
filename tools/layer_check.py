#!/usr/bin/env python3
"""Architecture stage 0, A0.4 (backlog 1.9): no new upward includes.

docs/ARCHITECTURE-PLAN.md section 4.1: a layer includes only the layers
below it. The capture engine and the devices include nothing from gui/,
net/ or app/. Directories stay where they are, so the layers are read from
the top directory under src/:

  rank 3  composition  wiring/   (architecture A1.2: RunApp's feature
                                  blocks, built on AppShell)
  rank 2  surfaces     gui/  net/
  rank 1  controllers  app/
  rank 0  services, capture engine and devices
                       core/  sky/  gpu/  profiles/

An include is upward when the file it names sits in a higher rank than the
file that includes it (core/ including net/, app/ including gui/). Files at
the top of src/ (main.cpp, Version.h, AppShell.h) are the composition root
and are not checked; wiring/ is its extension, so it may include any layer
and no other layer may include it. Only quoted includes that resolve to a file under src/ count;
system and SDK headers (<...>) never do.

It is a ratchet, like docs/control_style_baseline.txt: today's upward
includes are listed in docs/layer_baseline.txt and pass. A new one fails.
One that is gone fails too, until the baseline is rewritten, so the list
only ever shrinks.

  python tools/layer_check.py              check (CI)
  python tools/layer_check.py --baseline   rewrite the baseline from today
  python tools/layer_check.py --self-test
"""
import os
import re
import shutil
import sys
import tempfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
BASELINE_REL = os.path.join("docs", "layer_baseline.txt")

RANK = {
    "core": 0, "sky": 0, "gpu": 0, "profiles": 0,
    "app": 1,
    "gui": 2, "net": 2,
    "wiring": 3,
}
LAYER_NAME = {0: "services/engine/devices", 1: "controllers", 2: "surfaces", 3: "composition root"}
SOURCE_EXT = (".h", ".hpp", ".cpp", ".c", ".inl")
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"]+)"', re.M)

HEADER = (
    "# Architecture stage 0 (A0.4): today's upward includes, one per line.\n"
    "# tools/layer_check.py fails on a new one, and on a line here that is gone\n"
    "# (rewrite with --baseline). The list only shrinks.\n"
)


def strip_block_comments(text):
    # Keep line breaks so nothing shifts; a #include inside /* */ is not real.
    return re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)


def top_dir(rel):
    parts = rel.split("/")
    return parts[1] if len(parts) > 2 and parts[0] == "src" else None


def upward_includes(root):
    """Every upward include under root/src, as sorted 'from -> to' strings."""
    src = os.path.join(root, "src")
    found = set()
    for dirpath, _, files in os.walk(src):
        for name in files:
            if not name.endswith(SOURCE_EXT):
                continue
            path = os.path.join(dirpath, name)
            rel = os.path.relpath(path, root).replace("\\", "/")
            here = top_dir(rel)
            if here not in RANK:
                continue
            with open(path, encoding="utf-8", errors="replace") as f:
                text = strip_block_comments(f.read())
            for m in INCLUDE.finditer(text):
                inc = m.group(1)
                target = None
                for base in (dirpath, src):
                    cand = os.path.normpath(os.path.join(base, inc))
                    if os.path.isfile(cand):
                        target = cand
                        break
                if target is None:
                    continue
                trel = os.path.relpath(target, root).replace("\\", "/")
                there = top_dir(trel)
                if there in RANK and RANK[there] > RANK[here]:
                    found.add(f"{rel} -> {trel}")
    return sorted(found)


def read_baseline(root):
    path = os.path.join(root, BASELINE_REL)
    if not os.path.exists(path):
        return []
    with open(path, encoding="utf-8") as f:
        return sorted(line.strip() for line in f
                      if line.strip() and not line.lstrip().startswith("#"))


def write_baseline(root, entries):
    with open(os.path.join(root, BASELINE_REL), "w", encoding="utf-8", newline="\n") as f:
        f.write(HEADER)
        for e in entries:
            f.write(e + "\n")


def explain(entry):
    a, b = entry.split(" -> ")
    ra, rb = RANK[top_dir(a)], RANK[top_dir(b)]
    return f"{entry}   ({LAYER_NAME[ra]} including {LAYER_NAME[rb]})"


def check(root, out=sys.stdout):
    now = set(upward_includes(root))
    base = set(read_baseline(root))
    new = sorted(now - base)
    gone = sorted(base - now)
    for e in new:
        print("layer_check: new upward include: " + explain(e), file=out)
    for e in gone:
        print("layer_check: no longer in the code, remove from the baseline: " + e, file=out)
    if new:
        print("layer_check: a layer includes only the layers below it "
              "(docs/ARCHITECTURE-PLAN.md 4.1). Move the shared piece down, or pass it in "
              "from main.cpp, rather than adding to docs/layer_baseline.txt.", file=out)
    if gone and not new:
        print("layer_check: run python tools/layer_check.py --baseline to record the fix.", file=out)
    if not new and not gone:
        print(f"layer_check: ok, {len(now)} upward includes, all in the baseline", file=out)
    return 0 if not new and not gone else 1


def self_test():
    import io
    failures = []

    def expect(cond, what):
        if not cond:
            failures.append(what)

    tmp = tempfile.mkdtemp(prefix="layer_check_")
    try:
        def put(rel, text):
            p = os.path.join(tmp, rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "w", encoding="utf-8") as f:
                f.write(text)

        os.makedirs(os.path.join(tmp, "docs"))
        put("src/core/Engine.h", '#include "Util.h"\n#include "../sky/Eph.h"\n#include <windows.h>\n')
        put("src/core/Util.h", "\n")
        put("src/sky/Eph.h", '#include "../core/Util.h"\n')
        put("src/app/Ctl.h", '#include "../core/Engine.h"\n')
        put("src/gui/Win.h", '#include "../app/Ctl.h"\n#include "../core/Util.h"\n')
        put("src/net/Feed.h", '#include "../core/Util.h"\n')
        put("src/main.cpp", '#include "gui/Win.h"\n')

        expect(upward_includes(tmp) == [], "downward and sideways includes are not upward")
        expect(check(tmp, io.StringIO()) == 0, "a clean tree passes with no baseline")

        put("src/core/Bad.h", '#include "../gui/Win.h"\n/* #include "../net/Feed.h" */\n// #include "../app/Ctl.h"\n')
        ups = upward_includes(tmp)
        expect(ups == ["src/core/Bad.h -> src/gui/Win.h"],
               f"core including gui is upward; block comments do not count, got {ups}")
        put("src/core/Bad.h", '#include "../gui/Win.h"\n/* #include "../net/Feed.h" */\n')
        expect(check(tmp, io.StringIO()) == 1, "a new upward include fails")

        write_baseline(tmp, upward_includes(tmp))
        expect(check(tmp, io.StringIO()) == 0, "a baselined include passes")

        put("src/app/Ctl2.h", '#include "../net/Feed.h"\n')
        buf = io.StringIO()
        expect(check(tmp, buf) == 1 and "src/app/Ctl2.h -> src/net/Feed.h" in buf.getvalue(),
               "app including net fails beside a baseline")
        os.remove(os.path.join(tmp, "src", "app", "Ctl2.h"))

        put("src/core/Bad.h", "\n")
        buf = io.StringIO()
        expect(check(tmp, buf) == 1 and "remove from the baseline" in buf.getvalue(),
               "a fixed include fails until the baseline shrinks")
        write_baseline(tmp, upward_includes(tmp))
        expect(read_baseline(tmp) == [] and check(tmp, io.StringIO()) == 0,
               "the rewritten baseline is empty and passes")

        put("src/gui/Lookup.h", '#include "core/Util.h"\n')
        expect(upward_includes(tmp) == [], "an include resolved from src/ is found and is downward")
        put("src/core/Root.h", '#include "app/Ctl.h"\n')
        expect(upward_includes(tmp) == ["src/core/Root.h -> src/app/Ctl.h"],
               "an upward include resolved from src/ is caught")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    for f in failures:
        print("layer_check self-test FAILED: " + f)
    if not failures:
        print("layer_check self-test: all passed")
    return 1 if failures else 0


def main(argv):
    if "--self-test" in argv:
        return self_test()
    if "--baseline" in argv:
        entries = upward_includes(ROOT)
        write_baseline(ROOT, entries)
        print(f"layer_check: wrote {len(entries)} entries to {BASELINE_REL}")
        return 0
    return check(ROOT)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
