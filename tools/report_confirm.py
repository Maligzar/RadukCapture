#!/usr/bin/env python3
"""Phase 180.1: fold REPORT's feature marks into the sky confirmations.

REPORT's checklist writes confirmations.json into each report folder, and
the report reaches GitHub on its own branch, report/<stamp>
(tools/sky_handoff.py). This reads those files and appends one line per
marked feature to docs/sky_confirmations.jsonl, then regenerates the
feature table, so the README says what the owner saw at the scope.

  python tools/report_confirm.py <report folder or confirmations.json> [...]
  python tools/report_confirm.py --branches    every origin/report/* branch not yet folded in
  python tools/report_confirm.py --self-test

A report already folded in (same stamp and phase) is skipped, so running it
twice changes nothing. Standard library only; --branches needs git.
"""
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, ".."))
sys.path.insert(0, HERE)
import feature_table  # noqa: E402


def existing_keys(jsonl):
    """(stamp, phase) already folded in: the file, and sky_confirmations.d/ (phase 195),
    so a self-test run whose pull request already carried it is not added twice."""
    keys = set()
    for path in feature_table.confirmation_files(jsonl):
        with open(path, encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                if not line or line.startswith("#"):
                    continue
                try:
                    c = json.loads(line)
                except ValueError:
                    continue
                keys.add((c.get("stamp", ""), str(c.get("phase", ""))))
    return keys


def lines_from(conf):
    """The jsonl lines for one confirmations.json object."""
    out = []
    for c in conf.get("confirmations", []):
        if c.get("result") not in ("pass", "fail"):
            continue
        out.append({"phase": str(c.get("phase", "")), "result": c["result"],
                    "complete": bool(c.get("complete")), "date": conf.get("date", ""),
                    "version": conf.get("version", ""), "stamp": conf.get("stamp", ""),
                    "note": c.get("title", "")})
    return out


def fold(objs, jsonl):
    """Append what is new; returns how many lines were added."""
    have = existing_keys(jsonl)
    add = [l for o in objs for l in lines_from(o) if (l["stamp"], l["phase"]) not in have and l["phase"]]
    if add:
        with open(jsonl, "a", encoding="utf-8", newline="\n") as f:
            for l in add:
                f.write(json.dumps(l) + "\n")
    return len(add)


def from_paths(paths):
    objs = []
    for p in paths:
        f = os.path.join(p, "confirmations.json") if os.path.isdir(p) else p
        if os.path.isfile(f):
            with open(f, encoding="utf-8") as h:
                objs.append(json.load(h))
    return objs


def from_branches(root=ROOT):
    """confirmations.json from every origin/report/* branch (read with git show, no checkout)."""
    subprocess.run(["git", "-C", root, "fetch", "-q", "origin", "+refs/heads/report/*:refs/remotes/origin/report/*"],
                   check=False)
    refs = subprocess.run(["git", "-C", root, "for-each-ref", "--format=%(refname:short)", "refs/remotes/origin/report"],
                          capture_output=True, text=True).stdout.split()
    objs = []
    for ref in refs:
        stamp = ref.rsplit("/", 1)[-1]
        r = subprocess.run(["git", "-C", root, "show", f"{ref}:field-results/reports/{stamp}/confirmations.json"],
                           capture_output=True, text=True)
        if r.returncode == 0:
            try:
                objs.append(json.loads(r.stdout))
            except ValueError:
                pass
    return objs


def self_test():
    fails = []
    ok = lambda c, w: (print(("  ok    " if c else "  FAIL  ") + w), c or fails.append(w))
    d = tempfile.mkdtemp()
    jl = os.path.join(d, "c.jsonl")
    with open(jl, "w") as f:
        f.write("# header\n")
    conf = {"stamp": "20261129_220000", "version": "3.3.107", "date": "2026-11-29", "confirmations": [
        {"phase": "176", "title": "pointing", "result": "pass", "complete": False},
        {"phase": "178", "title": "ui", "result": "fail", "complete": False},
        {"phase": "10", "title": "x", "result": "maybe"}]}
    ok(fold([conf], jl) == 2, "two marked rows added, the unknown result left out")
    ok(fold([conf], jl) == 0, "folding the same report again adds nothing")
    rows = feature_table.load_confirmations(jl)
    ok(rows.get("176", {}).get("result") == "pass" and rows.get("178", {}).get("result") == "fail",
       "the feature table reads them back")
    ok(feature_table.classify([("WRITTEN", "")], rows["178"])[0] == "Failed on the sky",
       "a failure relabels the phase")
    rd = os.path.join(d, "rep")
    os.makedirs(rd)
    with open(os.path.join(rd, "confirmations.json"), "w") as f:
        json.dump(dict(conf, stamp="20261130_010000"), f)
    ok(fold(from_paths([rd]), jl) == 2, "a report folder is read")
    print("SELF-TEST " + ("PASSED" if not fails else "FAILED"))
    return 1 if fails else 0


def main(argv):
    if "--self-test" in argv:
        return self_test()
    jsonl = os.path.join(ROOT, "docs", "sky_confirmations.jsonl")
    objs = from_branches() if "--branches" in argv else from_paths([a for a in argv if not a.startswith("--")])
    n = fold(objs, jsonl)
    print(f"{n} confirmation(s) added from {len(objs)} report(s)")
    if n:
        return feature_table.write_or_check(False)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
