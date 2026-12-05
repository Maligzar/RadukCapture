# Wiki source

The GitHub wiki for this repository, kept here under version control.

31 pages. `Home.md` is the landing page; `_Sidebar.md` and
`_Footer.md` are GitHub wiki special pages that render on every page.

## Publishing

A GitHub wiki is a separate git repository (`<repo>.wiki.git`) with **no
REST API**, so publishing is a clone-copy-commit-push.

**Windows** (`cmd.exe` or PowerShell) — this is the one to use on the
capture PC:

```bat
wiki\publish-wiki.bat --dry-run   :: show what would change
wiki\publish-wiki.bat             :: publish
wiki\publish-wiki.bat --no-prompt :: publish from Claude Code: never ask, fail instead
```

Neither script ever waits on the keyboard: git's pager and terminal
password prompt are off, so a push without stored credentials fails with a
message instead of hanging. Sign in once from a normal window (Git
Credential Manager opens a browser) or with `gh auth login` and
`gh auth setup-git`.

**bash** (Git Bash, WSL, Linux, macOS):

```bash
./wiki/publish-wiki.sh --dry-run
./wiki/publish-wiki.sh
```

The two scripts do the same thing and must stay in step. Both remove pages
the wiki has that `wiki/` no longer defines, so a rename here does not leave
an orphan page behind, and both skip `README.md` — it documents this
directory and is not a wiki page.

**The wiki must already exist.** If it has never been initialised, create
one page through the web UI first:
<https://github.com/Maligzar/RadukCapture/wiki>

Override the target with `WIKI_REPO` or `WIKI_URL` if needed.

## Editing

Pages are plain GitHub-flavoured Markdown. Conventions:

- **Links between pages** use the page name without `.md`:
  `[Capture Pipeline](Capture-Pipeline)`. Anchors use the GitHub slug:
  `[…](Image-Analysis#sharpness)`.
- **Source references** link to the file on `master`:
  `` [`src/core/RingBuffer.h`](https://github.com/Maligzar/RadukCapture/blob/master/src/core/RingBuffer.h) ``
  Line-numbered references use `#L106`. Publishing rewrites `blob/master/`
  to the commit being published and stamps the footer with that commit and
  the app version, so a published line number stays true to its code.
- **Blockquote callouts** carry design rationale, usually lifted from the
  source comments. That reasoning is the most valuable content in the wiki;
  keep it when editing around it.
- **Mermaid diagrams** render on GitHub wikis.

Adding a page means adding it to `Home.md` **and** `_Sidebar.md`.

**Pictures** live in `wiki/images/` and are published with the pages.
`Screenshots.md` is generated from them (`python tools/wiki_check.py --write`);
`tests\ui-tour.ps1 -Wiki` refreshes them from the emulator's UI tour.

## Checking before publishing

```bash
python tools/wiki_check.py --check
```

CI runs it on every pull request, and both publish scripts run it first and
refuse to publish on a problem. It checks that every link between pages
resolves (anchors included), every picture exists, every linked repository
file exists and every `#L` line number is inside its file, the `rig.ini` keys
in Configuration Reference are keys the code reads, the remote command tables
in Security and Privacy match `src/main.cpp` exactly, and `Screenshots.md` is
current. It cannot tell whether a line number still points at the *right*
line; the publish-time pin is what keeps that true.

## Sources

The wiki is derived from the source tree plus:

- [`RadukCapture-Architecture.md`](../RadukCapture-Architecture.md)
- [`RadukCapture-Help.md`](../RadukCapture-Help.md)
- [`docs/`](../docs) — code reviews, security review, tracking findings, phase plans

Where those documents and the code disagree, the wiki follows the code and
says so. Known divergences are noted in
`Roadmap-and-Phase-History.md` (where the version is declared) and
`Architecture-Overview.md` (the `PulseGuide` fire-and-forget claim).
