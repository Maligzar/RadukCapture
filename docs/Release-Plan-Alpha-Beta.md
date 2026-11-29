# Release plan: Alpha now, Beta later

Status: PLANNED 2026-11-28. The owner's decisions are recorded here.
Nothing on GitHub has been deleted or created yet. Each GitHub step below
waits for the owner's explicit go, because it is visible to anyone who
looks and cannot be undone.

## The owner's decisions (2026-11-28)

1. **This is an Alpha.** Only the owner runs it, and not every feature
   has been tested on the sky. The clear-night checklist and
   `docs/UNVERIFIED.md` list what has not.
2. **The old releases go.** v1.1.2 ("First public release", a
   pre-release), v2.0 and v3.0 advertise features as working that still
   need testing before they can be signed off. Anyone may have the code;
   no one should be misled about its state.
3. **Beta is when it opens to testers.** That means a post on a social
   page, an official call for testers, and GitHub set up to take their
   feedback first.
4. **Only the owner and Claude write the code.** It is the owner's
   experiment. Testers report problems; they do not send code.

## What exists today (checked 2026-11-28)

| Release | Tag | Published | Marked |
|---|---|---|---|
| First public release | v1.1.2 | 2026-07-11 | pre-release |
| v2.0 | v2.0 | 2026-10-12 | release |
| RadukCapture 3.0 | v3.0 | 2026-11-02 | release |

- **Collaborators:** one, the owner (admin).
- **Releases:** all three were source releases, with no installer or
  binaries (`Plan-Installer-And-Release-PARKED.md`).
- **Who has the code:** "no one has pulled it" is what the owner sees. It
  is checked in step A0 before anything is deleted.

## Alpha

**A0: dropped (the owner, 2026-11-28).** "It's fine if someone pulls the
release; I just do not want to mislead them." The problem is the claim, not
the copies. The releases advertise features as working that have not been
signed off on the sky. So there is nothing to check first, and A1 is what
fixes it.

**A1: remove the old releases and tags (Claude, on the owner's go).**
- **What goes:** the three releases, then the three tags `v1.1.2`, `v2.0`
  and `v3.0`.
- **What does not go:** the commits stay in master's history. Deleting a
  tag removes the label, not the code. Removing the history too is the
  Beta step B1.
- **Docs:** they say "v3.0 went out as a source release" in a few places.
  Those lines become "an early tag, withdrawn 2026-11-28 when the project
  was relabelled Alpha", so the record stays true.

**A2: the version says Alpha (size S). Done 3.3.121.**
- **The stage, kept apart from the number.** A new `RADUK_STAGE` in
  `src/Version.h`, set to `"alpha"`. The title bar, the log's first line
  and the REPORT bundle all show it ("RadukCapture 3.3.106 alpha"), so
  every screenshot and every report says what it came from.
- **The number keeps its rules.** PATCH per PR, MINOR per milestone (3.4
  reliability, and so on), and only ever upward, which CI enforces.
- **Not adopted: restarting at 0.1.** It would signal "unfinished" to a
  stranger, but:
  - every Help history row, log, plan and checklist line names a 3.x
    version;
  - versioned profiles (149.0b) record the version that wrote them;
  - CI's "only upward" rule would need a one-off exception.
  The stage label says the same thing at none of that cost.
- **Confidence:** medium-high. What would flip it: if Beta wants a
  conventional public number, 4.0.0-beta.1 is the place to reset the
  meaning, not now.

**A3: tag the Alpha (Claude, on the owner's go). Go given 2026-11-29: `v3.3.125-alpha.1` on master's 24212da (3.3.125, CI green), notes in [`releases/v3.3.125-alpha.1.md`](releases/v3.3.125-alpha.1.md). The cloud session cannot push tags, so the owner publishes the pre-release from GitHub's Releases page, which creates the tag.**
- **The tag:** `v3.3.N-alpha.1` on master, once #248 to #251 have merged,
  published as a GitHub pre-release with no binaries.
- **The release notes are the honest state:**
  - what works on the sky;
  - what is written but unverified (the checklist's open items);
  - what is known broken;
  - that it is not open to testers.
- **Later tags:** each new Alpha tag is the owner's call, for example
  before a sky session worth comparing against.

**A4: code from the owner and Claude only (settings, the owner's hands).**
- **Already true:** the owner is the only collaborator. Nobody else can
  push.
- **Branch protection on master:**
  - changes arrive by pull request with the Windows check green;
  - no force-push;
  - no deletion.
  This also guards against an accident from this side.
- **Pull requests from strangers.** Anyone can open one on a public
  repository.
  - `CONTRIBUTING.md` says plainly that code contributions are not
    accepted, and that reports are welcome at Beta.
  - Any such PR is closed with that link.
  - GitHub's interaction limits (Settings → Moderation) can restrict
    comments, issues and PRs to collaborators for up to six months at a
    time. Recalled, not checked against today's GitHub settings.
- **Forks.** A public repository can always be forked. The PolyForm
  Noncommercial licence governs what a fork may do, not whether it
  exists.
  - **The stronger option:** make the repository private for the Alpha,
    which also ends any cloning. It goes public at Beta, after B1's
    history clean-up.
  - **Recommended: yes, private until Beta.** Nothing in the Alpha needs
    it public, and the 2026-07-11 security review already asked for a
    clean history before it was advertised.
  - **The owner's call.**
- **Commits say who wrote them.** The account that pushes is the owner's.
  Claude's commits carry a `Co-Authored-By` line, so the history marks
  which commits are joint. That is the clear mark the owner asked about:
  it is visible, and it does not depend on anyone's word.

## Beta prerequisites (later; each its own phase when the time comes)

- **B1: a clean history.** The 2026-07-11 security review's
  recommendation: one fresh initial commit before the repository is
  advertised, with no site, tokens or `rig.ini` anywhere in the history.
  The position scan already runs before every push, but history from
  before it existed is not covered.
- **B2: GitHub takes feedback.**
  - Issue forms for a bug report (version and stage, what happened, the
    REPORT bundle attached) and for a feature request.
  - Labels (`bug`, `sky-test`, `hardware`, `docs`).
  - Discussions for questions.
  - `SECURITY.md` for anything that controls hardware.
  - The REPORT button gains a "file it on GitHub" path beside "send to
    Claude", with the bundle scrubbed of site and tokens.
- **B3: something a tester can run.** The parked installer plan, or at
  least a zip built by CI that never comes from the build folder (whose
  `rig.ini` holds the real site and the WebSocket token).
- **B4: tester docs.** What hardware is supported, how to install, how to
  report, and what Beta does and does not promise.
- **B5: the checklist mostly green.** The Alpha's open clear-night items
  run down far enough that testers find new problems, not known ones.
  The owner decides how far is far enough.
- **B6: the announcement.** The social page, the tag `v4.0.0-beta.1` (or
  whatever B-time decides), and the repository made public.

## Order

A1 → A2 → A3, with A4's settings any time. A1 and A3 run on the
owner's go. The Beta list waits until the owner calls it.
