#!/usr/bin/env bash
# Publish wiki/*.md to the GitHub wiki for Maligzar/RadukCapture.
#
# The GitHub wiki is a separate git repository (<repo>.wiki.git) with no
# REST API, so publishing is a clone, copy, commit, push.
#
# On Windows use publish-wiki.bat instead -- cmd.exe cannot run this file.
# The two do the same thing and must stay in step.
#
# Prerequisites:
#   - The wiki must exist. If it does not, create one page once via the
#     web UI: https://github.com/Maligzar/RadukCapture/wiki
#   - Push access to the wiki repo (git credentials or gh auth).
#
# Usage:
#   ./wiki/publish-wiki.sh            # publish
#   ./wiki/publish-wiki.sh --dry-run  # show what would change

set -euo pipefail
# Never wait on the keyboard: no terminal credential prompt, no pager.
export GIT_TERMINAL_PROMPT=0

REPO_SLUG="${WIKI_REPO:-Maligzar/RadukCapture}"
WIKI_URL="${WIKI_URL:-https://github.com/${REPO_SLUG}.wiki.git}"
SRC_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DRY_RUN=0
[[ "${1:-}" == "--dry-run" ]] && DRY_RUN=1

PY="$(command -v python3 || command -v python || true)"
if [[ -z "$PY" ]]; then
  echo "ERROR: Python is needed to check the wiki and pin its links (tools/wiki_check.py)." >&2
  exit 1
fi

# The same checks CI runs. A broken link or a stale page is not published.
echo "==> Checking the wiki source"
"$PY" "$SRC_DIR/../tools/wiki_check.py" --check

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

echo "==> Cloning $WIKI_URL"
if ! git clone --quiet "$WIKI_URL" "$WORK/wiki" 2>/dev/null; then
  echo "ERROR: could not clone the wiki repository." >&2
  echo "       If the wiki has never been initialised, create one page here first:" >&2
  echo "       https://github.com/${REPO_SLUG}/wiki" >&2
  exit 1
fi

echo "==> Copying pages"
# Remove pages the wiki has that the source no longer defines, so a rename
# in wiki/ does not leave an orphan page behind.
for existing in "$WORK/wiki"/*.md; do
  [[ -e "$existing" ]] || continue
  base="$(basename "$existing")"
  if [[ ! -f "$SRC_DIR/$base" ]]; then
    echo "    - removing stale page: $base"
    git -C "$WORK/wiki" rm --quiet -- "$base"
  fi
done

for page in "$SRC_DIR"/*.md; do
  base="$(basename "$page")"
  [[ "$base" == "README.md" ]] && continue
  cp "$page" "$WORK/wiki/$base"
done

# Pictures for the Screenshots page, with the same stale-file rule.
for existing in "$WORK/wiki/images"/*.png; do
  [[ -e "$existing" ]] || continue
  base="$(basename "$existing")"
  if [[ ! -f "$SRC_DIR/images/$base" ]]; then
    echo "    - removing stale picture: images/$base"
    git -C "$WORK/wiki" rm --quiet -- "images/$base"
  fi
done
if compgen -G "$SRC_DIR/images/*.png" > /dev/null; then
  mkdir -p "$WORK/wiki/images"
  cp "$SRC_DIR"/images/*.png "$WORK/wiki/images/"
fi

# Pin source links to the commit being published and stamp the footer.
"$PY" "$SRC_DIR/../tools/wiki_check.py" --stage "$WORK/wiki"

git -C "$WORK/wiki" add -A

if git --no-pager -C "$WORK/wiki" diff --cached --quiet; then
  echo "==> No changes; wiki is already up to date."
  exit 0
fi

echo "==> Changes to publish:"
git --no-pager -C "$WORK/wiki" diff --cached --stat

if (( DRY_RUN )); then
  echo "==> Dry run; nothing pushed."
  exit 0
fi

# No timestamp in the message -- git records the commit date, and a
# locale-dependent date string would be one more thing the .bat has to
# reproduce exactly to keep the two scripts equivalent.
git -C "$WORK/wiki" -c user.name="${GIT_AUTHOR_NAME:-wiki-publish}" \
    -c user.email="${GIT_AUTHOR_EMAIL:-wiki-publish@localhost}" \
    commit --quiet -m "Publish wiki from wiki/"

echo "==> Pushing"
git -C "$WORK/wiki" push --quiet origin HEAD
echo "==> Done: https://github.com/${REPO_SLUG}/wiki"
