#!/usr/bin/env python3
"""The wiki's own checks, its generated Screenshots page, and its publish stamp.

The wiki (wiki/*.md) describes the code, so it drifts from it. These checks
catch the drift that a script can see:

  - every link between wiki pages resolves, anchors included, and every
    image it shows exists;
  - every link to a file in this repository names a file that exists, and
    a line number (#L123) is inside that file;
  - every rig.ini key in Configuration-Reference's rig.ini section is a key
    the code reads or writes;
  - the remote command tables on Security-and-Privacy list exactly the
    commands src/main.cpp accepts;
  - Screenshots.md is what --write makes from wiki/images/.

Publishing (wiki/publish-wiki.bat and .sh) calls --stage on its working
copy: links to `master` are pinned to the commit being published, and the
footer says which commit and which app version, so a published line number
points at the code it was written against.

Usage:
  python tools/wiki_check.py --check            # CI: fail on any problem
  python tools/wiki_check.py --write            # regenerate Screenshots.md
  python tools/wiki_check.py --stage DIR        # publish: pin links, stamp footer
  python tools/wiki_check.py --self-test
"""
import datetime as dt
import os
import re
import subprocess
import sys
from urllib.parse import unquote

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
WIKI = os.path.join(ROOT, "wiki")
IMAGES = os.path.join(WIKI, "images")
REPO = "RadukIRL/RadukCapture"
# The repository's earlier name; GitHub redirects it, the pages still use it in places.
REPO_LINK_RE = re.compile(
    r"https://github\.com/(?:RadukIRL|Maligzar)/Raduk-?Capture/(blob|tree)/master/([^)\s#>`]+)(?:#L(\d+)(?:-L(\d+))?)?")
LINK_RE = re.compile(r"(!?)\[([^\]]*)\]\(([^)\s]+)\)")
CMD_RE = re.compile(r'rc\.cmd\s*==\s*"([A-Za-z0-9_]+)"')


# ── Pages and anchors ──────────────────────────────────────────────────

def strip_code(text):
    """Text with fenced code blocks blanked, so a '# comment' in a code
    block is not a heading and a link inside one is not checked."""
    out, fence = [], False
    for line in text.splitlines():
        if line.lstrip().startswith("```"):
            fence = not fence
            out.append("")
            continue
        out.append("" if fence else line)
    return "\n".join(out)


def slug(heading):
    """GitHub's heading anchor: lower case, punctuation dropped, spaces to '-'."""
    s = heading.strip().lower()
    s = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", s)    # a link keeps its text
    s = re.sub(r"[^\w\s-]", "", s, flags=re.UNICODE)
    return re.sub(r"\s", "-", s)


def anchors(text):
    seen, out = {}, set()
    for h in re.findall(r"^#{1,6}\s+(.+?)\s*#*\s*$", strip_code(text), re.M):
        base = slug(h)
        n = seen.get(base, 0)
        out.add(base if n == 0 else "%s-%d" % (base, n))
        seen[base] = n + 1
    return out


def load_pages(wiki_dir):
    pages = {}
    for f in sorted(os.listdir(wiki_dir)):
        if f.endswith(".md") and f != "README.md":
            with open(os.path.join(wiki_dir, f), encoding="utf-8") as fh:
                pages[f[:-3]] = fh.read()
    return pages


def check_internal_links(pages, image_dir):
    problems = []
    anc = {p: anchors(t) for p, t in pages.items()}
    for page, text in pages.items():
        for m in LINK_RE.finditer(strip_code(text)):
            bang, target = m.group(1), m.group(3)
            if target.startswith(("http://", "https://", "mailto:")):
                continue
            if bang:
                if target.startswith("images/") and not os.path.isfile(os.path.join(image_dir, target[7:])):
                    problems.append("%s: image %s does not exist" % (page, target))
                continue
            name, _, a = target.partition("#")
            if name and name not in pages:
                problems.append("%s: link to missing page %s" % (page, target))
            elif a and a.lower() not in anc.get(name or page, set()):
                problems.append("%s: link to missing anchor %s" % (page, target))
    return problems


# ── Links into the repository ──────────────────────────────────────────

def check_repo_links(pages, root):
    problems, lines_cache = [], {}
    for page, text in pages.items():
        for m in REPO_LINK_RE.finditer(text):
            kind, path = m.group(1), unquote(m.group(2).rstrip(".,;"))
            full = os.path.join(root, *path.split("/"))
            if kind == "tree" or path.endswith("/"):
                if not os.path.isdir(full):
                    problems.append("%s: links to folder %s, which does not exist" % (page, path))
                continue
            if not os.path.isfile(full):
                problems.append("%s: links to %s, which does not exist" % (page, path))
                continue
            last = m.group(4) or m.group(3)
            if last:
                if full not in lines_cache:
                    with open(full, encoding="utf-8", errors="replace") as fh:
                        lines_cache[full] = sum(1 for _ in fh)
                if int(last) > lines_cache[full]:
                    problems.append("%s: %s#L%s is past the end of the file (%d lines)"
                                    % (page, path, last, lines_cache[full]))
    return problems


# ── rig.ini keys ───────────────────────────────────────────────────────

def documented_rig_keys(config_text):
    """Keys named in Configuration-Reference's rig.ini section: the first
    cell of each table row there, and KEY= lines in its ini blocks."""
    start = config_text.find("## `rig.ini`")
    end = config_text.find("\n## ", start + 1)
    if start < 0:
        raise ValueError("Configuration-Reference has no '## `rig.ini`' section")
    sect = config_text[start:end if end > 0 else len(config_text)]
    keys = set()
    for line in sect.splitlines():
        if line.startswith("|"):
            first = line.strip("|").split("|")[0]
            keys.update(re.findall(r"`([A-Z][A-Za-z0-9_]*)`", first))
        m = re.match(r"^([A-Z][A-Za-z0-9_]*)=", line)
        if m:
            keys.add(m.group(1))
    return keys


def source_strings(root):
    found = set()
    for d in ("src",):
        for dirpath, _, files in os.walk(os.path.join(root, d)):
            for f in files:
                if f.endswith((".h", ".cpp")):
                    with open(os.path.join(dirpath, f), encoding="utf-8", errors="replace") as fh:
                        found.update(re.findall(r'"([A-Za-z][A-Za-z0-9_]*)"', fh.read()))
    return found


def check_rig_keys(config_text, strings):
    return ["Configuration-Reference: rig.ini key %s is not in the code" % k
            for k in sorted(documented_rig_keys(config_text)) if k not in strings]


# ── Remote commands ────────────────────────────────────────────────────

def documented_commands(security_text):
    start = security_text.find("## Remote commands")
    if start < 0:
        raise ValueError("Security-and-Privacy has no '## Remote commands' section")
    end = security_text.find("\n## ", start + 1)
    sect = security_text[start:end if end > 0 else len(security_text)]
    cmds = []
    for line in sect.splitlines():
        if line.startswith("|"):
            m = re.match(r"\|\s*`([a-z0-9_]+)`\s*\|", line)
            if m:
                cmds.append(m.group(1))
    return cmds


def check_commands(security_text, main_text):
    doc = documented_commands(security_text)
    code = set(CMD_RE.findall(main_text))
    problems = []
    for c in sorted(code - set(doc)):
        problems.append("Security-and-Privacy: remote command %s is accepted by src/main.cpp but not listed" % c)
    for c in sorted(set(doc) - code):
        problems.append("Security-and-Privacy: lists remote command %s, which src/main.cpp does not accept" % c)
    for c in sorted({c for c in doc if doc.count(c) > 1}):
        problems.append("Security-and-Privacy: lists remote command %s more than once" % c)
    return problems


# ── Screenshots page ───────────────────────────────────────────────────

# ui-tour stage -> (title, caption). tests/ui-tour.ps1 -Wiki writes
# wiki/images/<stage>.png; the page shows the ones that exist, in this order.
SHOTS = [
    ("tabcamera", "Main window, CAMERA tab",
     "The live preview with the control panel: exposure, gain, gamma, region of interest and bit depth."),
    ("tabfocus", "FOCUS tab",
     "The focuser: position, temperature, manual moves, autofocus and calibration."),
    ("tabmount", "MOUNT tab, with Mount Control",
     "The mount's state, the D-pad, GoTo and PLANET LOCK."),
    ("taboutput", "OUTPUT tab",
     "Where recordings go, the format (SER or FITS), limits and the quality gate."),
    ("goto", "GoTo",
     "Pick a target; its profile loads and the mount slews. GOTO + RUNS ends the session on a rule."),
    ("map", "Sky map",
     "The polar sky map: planets, Moon, catalogue objects, satellites and the field of view."),
    ("moonmap", "Moon map",
     "The Moon by quadrant and section, with what has been captured over many nights."),
    ("tools", "Tools", "Utilities and checks that are not part of a night's routine."),
    ("skyrun", "SKY RUN", "An unattended live-sky test run, with its plan and progress."),
    ("weather", "Weather", "Current conditions and the seeing forecast for the site."),
    ("helpai", "Help and the assistant", "The built-in help and the local Ollama assistant."),
    ("night", "Night vision", "The same window in night vision, which keeps dark adaptation."),
    ("nightmap", "Sky map in night vision", ""),
]
SCREENSHOTS_HEAD = """# Screenshots

What RadukCapture looks like. *Generated by `tools/wiki_check.py --write` from
`wiki/images/`. Do not edit by hand.*

**Every picture here is from the emulator build**, taken by the UI tour
(`tests/scenarios/ui-tour.scn`), which opens every window and tab in day mode
and again in night vision. The planet on screen is the emulator's rendering,
not a capture from the sky. To refresh them, on the capture PC:

```
.\\tests\\ui-tour.ps1 -Wiki
python tools\\wiki_check.py --write
```
"""


def screenshots_page(image_names):
    have = set(image_names)
    out = [SCREENSHOTS_HEAD]
    shown = [(s, t, c) for s, t, c in SHOTS if s + ".png" in have]
    if not shown:
        out.append("\n**No pictures have been added yet.** Run the two commands above "
                   "and commit `wiki/images/`. Until then the windows are described on "
                   "[Rendering and UI](Rendering-and-UI) and the "
                   "[Operations Guide](Operations-Guide).\n")
    for s, t, c in shown:
        out.append("\n## %s\n\n![%s](images/%s.png)\n" % (t, t, s))
        if c:
            out.append("\n%s\n" % c)
    out.append("\n---\n\n**Next:** [Hardware Compatibility](Hardware-Compatibility) · "
               "[Operations Guide](Operations-Guide) · [Feature Status](Feature-Status)\n")
    return "".join(out)


def current_images(image_dir):
    if not os.path.isdir(image_dir):
        return []
    return sorted(f for f in os.listdir(image_dir) if f.lower().endswith(".png"))


# ── Publishing ─────────────────────────────────────────────────────────

def git(*args):
    try:
        return subprocess.run(["git", "-C", ROOT] + list(args), capture_output=True,
                              text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return ""


def app_version(root):
    """The version counted from git, as the build counts it (tools/app_version.py)."""
    sys.path.insert(0, os.path.join(root, "tools"))
    try:
        import app_version as av
        number, tag, _ = av.compute(root)
        return number + tag
    except (ImportError, OSError, SystemExit):
        return "unknown"
    finally:
        sys.path.pop(0)


def pin_links(text, ref):
    """Links to a file on master, under either repository name, now name
    ref. Folder links (tree/master, such as the footer's "edit here") and
    links to the repository itself keep the current name and stay on master."""
    text = re.sub(r"https://github\.com/(?:RadukIRL|Maligzar)/Raduk-?Capture/blob/master/",
                  "https://github.com/%s/blob/%s/" % (REPO, ref), text)
    return re.sub(r"https://github\.com/(?:RadukIRL|Maligzar)/Raduk-Capture\b", "https://github.com/" + REPO, text)


def stamp_line(version, sha, pinned, today):
    if pinned:
        src = "commit [`%s`](https://github.com/%s/tree/%s)" % (sha[:7], REPO, sha)
    else:
        src = "`master` (the commit was not on GitHub when published, so links follow master)"
    return ("\n\n*Published %s from %s, app version %s. Source links point at that %s.*\n"
            % (today, src, version, "commit" if pinned else "branch"))


def stage(target_dir):
    sha = git("rev-parse", "HEAD")
    on_remote = bool(sha) and bool(git("branch", "-r", "--contains", sha))
    dirty = bool(git("status", "--porcelain", "--", "wiki", "src"))
    if not sha:
        print("wiki_check: not a git checkout; links stay on master")
    elif not on_remote:
        print("wiki_check: WARNING: %s is not on GitHub yet; links stay on master" % sha[:7])
    if dirty:
        print("wiki_check: WARNING: wiki/ or src/ has uncommitted changes; the stamp names the last commit")
    ref = sha if on_remote else "master"
    n = 0
    for f in os.listdir(target_dir):
        if not f.endswith(".md"):
            continue
        p = os.path.join(target_dir, f)
        with open(p, encoding="utf-8") as fh:
            text = fh.read()
        new = pin_links(text, ref)
        if f == "_Footer.md":
            new = new.rstrip("\n") + stamp_line(app_version(ROOT), sha, on_remote,
                                                dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%d"))
        if new != text:
            with open(p, "w", encoding="utf-8", newline="\n") as fh:
                fh.write(new)
            n += 1
    print("wiki_check: staged %d pages at %s, version %s" % (n, ref[:7] if on_remote else ref, app_version(ROOT)))
    return 0


# ── Entry points ───────────────────────────────────────────────────────

def run_checks(root=ROOT, wiki=WIKI, images=IMAGES):
    pages = load_pages(wiki)
    problems = []
    problems += check_internal_links(pages, images)
    problems += check_repo_links(pages, root)
    problems += check_rig_keys(pages.get("Configuration-Reference", ""), source_strings(root))
    with open(os.path.join(root, "src", "main.cpp"), encoding="utf-8", errors="replace") as fh:
        problems += check_commands(pages.get("Security-and-Privacy", ""), fh.read())
    want = screenshots_page(current_images(images))
    if pages.get("Screenshots") != want:
        problems.append("Screenshots.md is not current: run python tools/wiki_check.py --write")
    return problems


def self_test():
    fails = []

    def expect(cond, what):
        if not cond:
            fails.append(what)

    expect(slug("The home network without a token (`WsLanOpen`, 2026-10-25)")
           == "the-home-network-without-a-token-wslanopen-2026-10-25", "slug punctuation")
    expect(slug("Loopback by default — and why") == "loopback-by-default--and-why", "slug dash")
    expect(anchors("# A\n## A\n```\n# not\n```\n") == {"a", "a-1"}, "duplicate anchors, code skipped")

    pages = {"Home": "[x](Other#there) [y](Missing) [z](#here)\n## Here\n![p](images/none.png)",
             "Other": "## There\n"}
    got = check_internal_links(pages, "/nonexistent")
    expect(len(got) == 2 and "Missing" in got[0] and "none.png" in got[1], "internal links: %r" % got)

    root = os.path.dirname(os.path.abspath(__file__))
    me = os.path.basename(__file__)
    pages = {"P": "[a](https://github.com/RadukIRL/Raduk-Capture/blob/master/tools/%s#L3) "
                  "[b](https://github.com/RadukIRL/RadukCapture/blob/master/tools/nope.py) "
                  "[d](https://github.com/RadukIRL/RadukCapture/blob/master/tools/wiki%%5Fcheck.py) "
                  "[c](https://github.com/RadukIRL/RadukCapture/blob/master/tools/%s#L999999)" % (me, me)}
    got = check_repo_links(pages, os.path.dirname(root))
    expect(len(got) == 2 and "nope.py" in got[0] and "past the end" in got[1], "repo links: %r" % got)

    cfg = "## `rig.ini`\n| `SiteLatDeg` / `SiteLonDeg` | x |\n```ini\nGhostKey=1\n```\n## Target profiles\n| `NotRig` |\n"
    expect(documented_rig_keys(cfg) == {"SiteLatDeg", "SiteLonDeg", "GhostKey"}, "rig keys")
    expect(check_rig_keys(cfg, {"SiteLatDeg", "SiteLonDeg"}) ==
           ["Configuration-Reference: rig.ini key GhostKey is not in the code"], "rig key missing")

    sec = "## Remote commands\n| `jog` | x |\n| `park` | y |\n| `park` | z |\n## Next\n| `ignored` |\n"
    main = 'if (rc.cmd == "jog") {} else if (rc.cmd == "stop") {}'
    got = check_commands(sec, main)
    expect(any("stop" in g and "not listed" in g for g in got), "command missing")
    expect(any("park" in g and "does not accept" in g for g in got), "command stale")
    expect(any("more than once" in g for g in got), "command duplicate")

    page = screenshots_page([])
    expect("No pictures have been added yet" in page and "![" not in page, "empty screenshots page")
    page = screenshots_page(["goto.png", "stray.png"])
    expect("images/goto.png" in page and "stray" not in page and "No pictures" not in page, "screenshots page")

    t = ("[a](https://github.com/RadukIRL/Raduk-Capture/blob/master/src/x.h#L4) "
         "[b](https://github.com/RadukIRL/RadukCapture/tree/master/wiki)")
    pinned = pin_links(t, "abc123")
    expect("RadukCapture/blob/abc123/src/x.h#L4" in pinned and "RadukCapture/tree/master/wiki" in pinned
           and "Raduk-Capture" not in pinned, "pin links: %s" % pinned)
    expect("abc1234" in stamp_line("3.3.1", "abc1234def", True, "2026-12-05"), "stamp pinned")
    expect("`master`" in stamp_line("3.3.1", "", False, "2026-12-05"), "stamp unpinned")

    for f in fails:
        print("FAIL:", f)
    print("wiki_check self-test: %s" % ("FAILED" if fails else "ok"))
    return 1 if fails else 0


def main(argv):
    if "--self-test" in argv:
        return self_test()
    if "--stage" in argv:
        i = argv.index("--stage")
        if i + 1 >= len(argv):
            print("--stage needs a directory")
            return 2
        return stage(argv[i + 1])
    if "--write" in argv:
        with open(os.path.join(WIKI, "Screenshots.md"), "w", encoding="utf-8", newline="\n") as fh:
            fh.write(screenshots_page(current_images(IMAGES)))
        print("wiki_check: wrote wiki/Screenshots.md (%d pictures)" % len(
            [s for s, _, _ in SHOTS if s + ".png" in set(current_images(IMAGES))]))
        if "--check" not in argv:
            return 0
    problems = run_checks()
    for p in problems:
        print("::error::" + p if os.environ.get("GITHUB_ACTIONS") else p)
    print("wiki_check: %d problem(s)" % len(problems))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
