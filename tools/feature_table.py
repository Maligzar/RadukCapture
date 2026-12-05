#!/usr/bin/env python3
"""The feature status table, generated from the evidence (2026-11-28).

The owner: a reader must be able to tell something coded and tested only in
the emulator from something tested under a sky. So nobody writes a feature's
status by hand. This builds it from what the repository already records:

  docs/PHASE-STATUS.md       the only file that asserts a phase's status, in
                             a fixed vocabulary (BUILT, GATED (bench),
                             MEASURED (sky), ...)
  docs/sky_confirmations.jsonl
                             one line per feature the owner confirmed or saw
                             fail at the scope (REPORT's checklist writes
                             these, through tools/report_confirm.py)
  docs/sky_confirmations.d/*.jsonl
                             the same lines, one file per sky self-test run
                             (phase 195), so two runs' pull requests never
                             edit the same file
  docs/sky_sessions.json     the build used on each sky night, so a phase
                             merged since the last one is marked NEW
  docs/sky_sessions.d/*.json the same, one row per self-test run (195)
  RadukCapture-Help.md       its history table, version by phase

Labels, strongest first:
  Sky-proven          confirmed under the sky (MEASURED (sky), or a REPORT pass
                      marked complete), nothing written-only left in the row
  Partly sky-proven   some of it confirmed under the sky, some not yet
  Failed on the sky   the latest confirmation is a failure
  Rig-tested          measured on the real hardware, not under a sky
  Emulator-tested     a bench test or emulator scenario gates it
  Written, untested   the code exists; nothing but the compiler has run it
  Planned             a plan only
Each phase is labelled by its evidence; when its stages are mixed, the
Evidence column says so (e.g. "gated 3, written 2").

  python tools/feature_table.py            rewrite README.md's table, wiki/Feature-Status.md and
                                           src/core/FeatureStatusData.h (REPORT's checklist)
  python tools/feature_table.py --check    exit 1 if either is out of date (CI)
  python tools/feature_table.py --json     the table as JSON (the app's REPORT checklist reads it)
  python tools/feature_table.py --self-test

Standard library only, no network.
"""
import glob
import json
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
START, END = "<!-- feature-table:start -->", "<!-- feature-table:end -->"
ORDER = ["Sky-proven", "Partly sky-proven", "Failed on the sky", "Rig-tested",
         "Emulator-tested", "Written, untested", "Planned"]
TOKEN = re.compile(r"`(PLANNED|OUTLINED|BUILT|WRITTEN|WIRED|GATED|MEASURED|PARTIAL|DONE|BACKLOGGED|DROPPED)"
                   r"(?:\s*\((bench|rig|sky)\))?")


def ver_tuple(v):
    if v == "next":                 # a docs/phase-history/ row not folded yet: newer than anything
        return (10 ** 9,)
    try:
        return tuple(int(x) for x in v.split("."))
    except ValueError:
        return (0,)


def parse_phase_status(text):
    """[(phase, title, tokens)] for every table row whose first cell is a phase number."""
    rows = []
    for line in text.splitlines():
        m = re.match(r"^\|\s*(\d+[A-Za-z]?)\s*\|\s*([^|]+?)\s*\|(.*)\|\s*$", line)
        if not m:
            continue
        toks = [(t, (q or "")) for t, q in TOKEN.findall(m.group(3))]
        rows.append((m.group(1), m.group(2), toks))
    return rows


def parse_help_history(text):
    """{phase number: newest version that touched it}."""
    out = {}
    for line in text.splitlines():
        m = re.match(r"^\|\s*(\d+\.\d+\.\d+|next)\s*\|\s*([^|]*)\|", line)
        if not m:
            continue
        for p in re.findall(r"\b(\d{1,3})(?:\.\d+[a-z]?|[a-z])?\b", m.group(2)):
            if ver_tuple(m.group(1)) > ver_tuple(out.get(p, "0")):
                out[p] = m.group(1)
    return out


def confirmation_files(path):
    """The JSON-lines file and, beside it, every file in sky_confirmations.d/ (phase 195)."""
    files = [path] if os.path.isfile(path) else []
    d = os.path.join(os.path.dirname(path), "sky_confirmations.d")
    if os.path.isdir(d):
        files += [os.path.join(d, n) for n in sorted(os.listdir(d)) if n.endswith(".jsonl")]
    return files


def load_sessions(root):
    """docs/sky_sessions.json's rows, and one per file in docs/sky_sessions.d/ (phase 195)."""
    out = []
    p = os.path.join(root, "docs", "sky_sessions.json")
    if os.path.isfile(p):
        out += json.loads(open(p, encoding="utf-8").read())
    d = os.path.join(root, "docs", "sky_sessions.d")
    if os.path.isdir(d):
        for n in sorted(os.listdir(d)):
            if not n.endswith(".json"):
                continue
            try:
                v = json.loads(open(os.path.join(d, n), encoding="utf-8").read())
            except ValueError:
                continue
            out += v if isinstance(v, list) else [v]
    return out


def load_confirmations(path):
    """{phase: latest confirmation} from the JSON-lines files; bad lines skipped."""
    out = {}
    for fp in confirmation_files(path):
        out.update(_load_one(fp, out))
    return out


def _load_one(path, out):
    out = dict(out)
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            try:
                c = json.loads(line)
            except ValueError:
                continue
            p = str(c.get("phase", ""))
            if p and (p not in out or c.get("date", "") >= out[p].get("date", "")):
                out[p] = c
    return out


def classify(tokens, confirmation=None):
    kinds = {}
    for t, q in tokens:
        key = {"MEASURED": "measured " + (q or "bench"), "GATED": "gated", "WIRED": "wired",
               "BUILT": "written", "WRITTEN": "written", "DONE": "written", "PARTIAL": "partial",
               "PLANNED": "planned", "OUTLINED": "planned", "BACKLOGGED": "backlogged",
               "DROPPED": "dropped"}[t]
        kinds[key] = kinds.get(key, 0) + 1
    evidence = ", ".join(f"{k} {n}" for k, n in sorted(kinds.items(), key=lambda kv: kv[0])
                         if k not in ("planned", "partial"))
    built = {k for k in kinds if k not in ("planned", "backlogged", "dropped", "partial")}
    if not built and ("dropped" in kinds or "backlogged" in kinds):
        return None, evidence
    if confirmation:
        res = confirmation.get("result")
        when = confirmation.get("date", "")
        if res == "fail":
            return "Failed on the sky", (evidence + "; " if evidence else "") + f"failed at the scope {when}"
        if res == "pass":
            full = confirmation.get("complete") and "written" not in kinds and "partial" not in kinds
            return ("Sky-proven" if full else "Partly sky-proven"), \
                   (evidence + "; " if evidence else "") + f"confirmed at the scope {when}"
    if "measured sky" in kinds:
        mixed = "written" in kinds or "partial" in kinds
        return ("Partly sky-proven" if mixed else "Sky-proven"), evidence
    if "measured rig" in kinds:
        return "Rig-tested", evidence
    if kinds.keys() & {"gated", "wired", "measured bench"}:
        return "Emulator-tested", evidence
    if "written" in kinds or "partial" in kinds:
        return "Written, untested", evidence
    return "Planned", evidence


def build(root=ROOT):
    rd = lambda p: open(os.path.join(root, p), encoding="utf-8").read()
    rows = parse_phase_status(rd("docs/PHASE-STATUS.md"))
    # The Help's table, plus the rows still waiting in docs/phase-history/ (tools/phase_history.py).
    pending = "".join("\n" + open(p, encoding="utf-8").read()
                      for p in sorted(glob.glob(os.path.join(root, "docs", "phase-history", "*.md")))
                      if os.path.basename(p).lower() != "readme.md")
    hist = parse_help_history(rd("RadukCapture-Help.md") + pending)
    conf = load_confirmations(os.path.join(root, "docs", "sky_confirmations.jsonl"))
    sessions = load_sessions(root)
    last = max((s.get("version", "0") for s in sessions), key=ver_tuple, default="0")
    seen, table = set(), []
    for phase, title, toks in rows:
        if phase in seen:          # the first row for a phase is its row
            continue
        seen.add(phase)
        label, ev = classify(toks, conf.get(phase))
        if label is None:
            continue
        num = re.match(r"\d+", phase).group(0)
        new = ver_tuple(hist.get(num, "0")) > ver_tuple(last) and label not in ("Planned",)
        table.append({"phase": phase, "title": title, "status": label, "evidence": ev,
                      "new": bool(new), "version": hist.get(num, "")})
    table.sort(key=lambda r: (ORDER.index(r["status"]), -int(re.match(r"\d+", r["phase"]).group(0))))
    return table, last


def markdown(table, last):
    counts = {k: sum(1 for r in table if r["status"] == k) for k in ORDER}
    out = [START,
           "*Generated by `tools/feature_table.py` from `docs/PHASE-STATUS.md`, the owner's "
           "sky confirmations and the Help history. Do not edit by hand.*", "",
           "| Status | Phases |", "|---|---|"]
    out += [f"| {k} | {counts[k]} |" for k in ORDER if counts[k]]
    out += ["", f"**NEW** means changed since the last sky night's build ({last}).", "",
            "| Phase | Feature | Status | New | Evidence |", "|---|---|---|---|---|"]
    for r in table:
        out.append(f"| {r['phase']} | {r['title']} | {r['status']} | {'NEW' if r['new'] else ''} | "
                   f"{r['evidence'] or '-'} |")
    out.append(END)
    return "\n".join(out) + "\n"


def splice(text, block):
    if START in text and END in text:
        i, j = text.index(START), text.index(END) + len(END)
        return text[:i] + block.rstrip("\n") + text[j:]
    return None


def cpp_header(table, last):
    """src/core/FeatureStatusData.h: the table, compiled into the app for REPORT's checklist."""
    esc = lambda t: t.replace("\\", "\\\\").replace('"', '\\"')
    out = ["#pragma once",
           "// GENERATED by tools/feature_table.py -- do not edit. The feature status table,",
           "// compiled in so REPORT can offer the features still waiting on the sky with no",
           "// network and no Python on the rig (core/FeatureConfirm.h).",
           '#include "FeatureConfirm.h"',
           "namespace raduk::core::features {",
           f'inline constexpr const char* kLastSkyVersion = "{last}";',
           "inline constexpr Row kRows[] = {"]
    for r in table:
        out.append(f'    {{"{r["phase"]}", "{esc(r["title"])}", "{r["status"]}", {"true" if r["new"] else "false"}}},')
    out += ["};", "inline constexpr int kRowCount = (int)(sizeof(kRows) / sizeof(kRows[0]));",
            "}  // namespace raduk::core::features", ""]
    return "\n".join(out)


def write_or_check(check, root=ROOT):
    table, last = build(root)
    block = markdown(table, last)
    stale = []
    readme_p = os.path.join(root, "README.md")
    readme = open(readme_p, encoding="utf-8").read()
    new_readme = splice(readme, block)
    if new_readme is None:
        print("README.md has no feature-table markers"); return 1
    wiki_p = os.path.join(root, "wiki", "Feature-Status.md")   # wiki/ is what publish-wiki copies
    wiki = ("# Feature status\n\nWhat has been proven under a real sky, what only in the emulator, "
            "and what is written but untested. Phase numbers link to docs/PHASE-STATUS.md in the "
            "repository, which holds each phase's evidence and what it still owes.\n\n" + block)
    hdr_p = os.path.join(root, "src", "core", "FeatureStatusData.h")
    for path, want in ((readme_p, new_readme), (wiki_p, wiki), (hdr_p, cpp_header(table, last))):
        have = open(path, encoding="utf-8").read() if os.path.isfile(path) else ""
        if have != want:
            stale.append(os.path.relpath(path, root))
            if not check:
                os.makedirs(os.path.dirname(path), exist_ok=True)
                with open(path, "w", encoding="utf-8", newline="\n") as f:
                    f.write(want)
    if check and stale:
        print("Out of date: " + ", ".join(stale) + ". Run python tools/feature_table.py and commit.")
        return 1
    print(("Up to date" if check else "Wrote " + (", ".join(stale) or "nothing new")) +
          f": {len(table)} phases")
    return 0


def self_test():
    fails = []
    ok = lambda c, w: (print(("  ok    " if c else "  FAIL  ") + w), c or fails.append(w))
    T = lambda s: [(t, q or "") for t, q in TOKEN.findall(s)]
    ok(classify(T("`MEASURED (sky) 2026`"))[0] == "Sky-proven", "sky only -> Sky-proven")
    ok(classify(T("`MEASURED (sky)` ; 2.1 `WRITTEN`"))[0] == "Partly sky-proven", "sky + written -> Partly")
    ok(classify(T("`MEASURED (rig) 2026`"))[0] == "Rig-tested", "rig -> Rig-tested")
    ok(classify(T("`GATED (bench) 2026`; 3 `WRITTEN`"))[0] == "Emulator-tested", "gated -> Emulator-tested")
    ok(classify(T("`PARTIAL`: 155.1 `WRITTEN`"))[0] == "Written, untested", "written -> Written, untested")
    ok(classify(T("`PLANNED` 2026"))[0] == "Planned", "planned -> Planned")
    ok(classify(T("`DROPPED`"))[0] is None, "dropped rows are left out")
    ok(classify(T("`GATED (bench)`"), {"result": "fail", "date": "2026-11-29"})[0] == "Failed on the sky",
       "a failure at the scope wins")
    ok(classify(T("`GATED (bench)`"), {"result": "pass", "date": "2026-11-29"})[0] == "Partly sky-proven",
       "a pass not marked complete -> Partly")
    ok(classify(T("`GATED (bench)`"), {"result": "pass", "complete": True, "date": "d"})[0] == "Sky-proven",
       "a complete pass -> Sky-proven")
    ok(classify(T("`GATED (bench)`; `WRITTEN`"), {"result": "pass", "complete": True, "date": "d"})[0]
       == "Partly sky-proven", "complete pass but written-only stages left -> Partly")
    h = parse_help_history("| 3.3.99 | 176.4 | x |\n| 3.3.98 | 176.2 | y |\n| 3.3.101 | — | z |\n| 3.3.3 | 146.0, 146.1 | w |")
    ok(h.get("176") == "3.3.99" and h.get("146") == "3.3.3", "help history -> newest version per phase")
    h = parse_help_history("| 3.3.99 | 176.4 | x |\n| next | 176.5 | not folded |")
    ok(h.get("176") == "next" and ver_tuple("next") > ver_tuple("3.3.999"), "a pending row is the newest")
    rows = parse_phase_status("| 175 | Meridian | `PLANNED` x; **175.0 `WRITTEN`** |\n| 77 | AS | `MEASURED (rig) 2026` |")
    ok(len(rows) == 2 and rows[1][2] == [("MEASURED", "rig")], "phase rows parsed")
    ok(splice("a\n" + START + "\nold\n" + END + "\nb", START + "\nnew\n" + END) == "a\n" + START + "\nnew\n" + END + "\nb",
       "splice replaces between markers only")
    # Phase 195: a self-test run's files beside the single ones.
    import tempfile
    d = tempfile.mkdtemp()
    os.makedirs(os.path.join(d, "docs", "sky_confirmations.d"))
    os.makedirs(os.path.join(d, "docs", "sky_sessions.d"))
    with open(os.path.join(d, "docs", "sky_confirmations.jsonl"), "w", encoding="utf-8") as f:
        f.write("# header\n" + json.dumps({"phase": "77", "result": "pass", "date": "2026-11-24"}) + "\n")
    with open(os.path.join(d, "docs", "sky_confirmations.d", "20261205-021500.jsonl"), "w", encoding="utf-8") as f:
        f.write(json.dumps({"phase": "77", "result": "fail", "date": "2026-12-05", "source": "selftest"}) + "\n" +
                json.dumps({"phase": "146", "result": "pass", "date": "2026-12-05"}) + "\nnot json\n")
    with open(os.path.join(d, "docs", "sky_sessions.json"), "w", encoding="utf-8") as f:
        f.write('[{"date": "2026-11-24", "version": "3.3.86"}]')
    with open(os.path.join(d, "docs", "sky_sessions.d", "20261205-021500.json"), "w", encoding="utf-8") as f:
        f.write('{"date": "2026-12-05", "version": "3.3.133"}')
    c = load_confirmations(os.path.join(d, "docs", "sky_confirmations.jsonl"))
    ok(c.get("77", {}).get("result") == "fail" and c.get("146", {}).get("result") == "pass",
       "confirmations from sky_confirmations.d/ count, newest date wins")
    ok(max((x.get("version", "0") for x in load_sessions(d)), key=ver_tuple) == "3.3.133",
       "sessions from sky_sessions.d/ count")
    print("SELF-TEST " + ("PASSED" if not fails else "FAILED"))
    return 1 if fails else 0


if __name__ == "__main__":
    a = sys.argv[1:]
    if "--self-test" in a:
        sys.exit(self_test())
    if "--json" in a:
        t, last = build()
        print(json.dumps({"last_sky_version": last, "features": t}, indent=1))
        sys.exit(0)
    sys.exit(write_or_check("--check" in a))
