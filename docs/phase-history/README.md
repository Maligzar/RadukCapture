# Phase History rows waiting to be folded

One file per pull request, so two pull requests never edit the same line.
Each file holds exactly one table row, with `next` where the version goes:

```
| next | 197.1 | What the user gets, in the Help's words. |
```

Name it `<phase>-<slug>.md` (for work outside a phase, any short slug).
Do not edit the Phase History table in `RadukCapture-Help.md` or the version
in `src/Version.h`: PATCH is counted from git when the app is built, and CI
refuses a pull request that writes either.

Now and then, on an up-to-date `master` checkout:

```
git fetch origin master
python tools/phase_history.py --fold
```

writes each row into the table with the version its merge became, deletes
its file, and goes in as a docs-only pull request. `--check` (run by CI)
says whether every file here is well formed.
