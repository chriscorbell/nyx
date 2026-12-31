#!/usr/bin/env bash
# Merge the latest anomalyco/hex `blood` into the current branch.
#
# The `upstream-orphic` branch holds upstream's tree with scripts/rebrand.py and scripts/drop_tests.py
# applied and nothing else, so tests we dropped stay gone even when upstream edits them.
# Each sync adds one commit to it, whose parents are the previous sync and the upstream commit, then
# merges it here. Our own changes only conflict where upstream really touched the same lines.
#
# Usage: bash scripts/sync-upstream.sh [--ref COMMIT] [--no-merge]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

UPSTREAM_URL="https://github.com/anomalyco/hex"
SYNC_BRANCH="upstream-orphic"
REF=""
MERGE=1
while [[ $# -gt 0 ]]; do
  case "$1" in
    --ref) REF="${2:?--ref requires a commit}"; shift 2 ;;
    --no-merge) MERGE=0; shift ;;
    *) echo "usage: scripts/sync-upstream.sh [--ref COMMIT] [--no-merge]" >&2; exit 2 ;;
  esac
done
if [[ -n "$(git status --porcelain)" ]]; then
  echo "sync-upstream.sh: commit or stash your changes first" >&2
  exit 1
fi

git fetch -q --no-tags "$UPSTREAM_URL" "+refs/heads/blood:refs/remotes/upstream/blood"
UP="$(git rev-parse "${REF:-refs/remotes/upstream/blood}^{commit}")"
PREV="$(git rev-parse -q --verify "refs/heads/$SYNC_BRANCH" || git rev-parse -q --verify "refs/remotes/origin/$SYNC_BRANCH" || true)"

WORK="$(mktemp -d)"
cleanup() {
  git worktree remove --force "$WORK/tree" >/dev/null 2>&1 || true
  rm -rf "$WORK"
}
trap cleanup EXIT
git worktree add -q --detach "$WORK/tree" "${PREV:-$UP}"

# If the drop list grew since the last sync, drop those tests from that sync too, and record it as
# merged, since our tree already lacks them. Without this, a test upstream adds beside a dropped one
# conflicts.
if [[ -n "$PREV" ]]; then
  python3 "$ROOT/scripts/drop_tests.py" "$WORK/tree"
  git -C "$WORK/tree" add -A
  TREE="$(git -C "$WORK/tree" write-tree)"
  if [[ "$(git rev-parse "$PREV^{tree}")" != "$TREE" ]]; then
    PREV="$(git commit-tree "$TREE" -p "$PREV" -m "Drop tests from the last upstream sync")"
    git update-ref "refs/heads/$SYNC_BRANCH" "$PREV"
    [[ "$MERGE" -eq 0 ]] || git merge -q -s ours --no-edit "$SYNC_BRANCH"
  fi
fi

git -C "$WORK/tree" checkout -qf --detach "$UP"
python3 "$ROOT/scripts/rebrand.py" "$WORK/tree"
python3 "$ROOT/scripts/drop_tests.py" "$WORK/tree"
git -C "$WORK/tree" add -A
TREE="$(git -C "$WORK/tree" write-tree)"

if [[ -n "$PREV" && "$(git rev-parse "$PREV^{tree}")" == "$TREE" ]]; then
  echo "sync-upstream.sh: already up to date with ${UP:0:9}"
  NEW="$PREV"
else
  PARENTS=()
  [[ -n "$PREV" ]] && PARENTS+=(-p "$PREV")
  PARENTS+=(-p "$UP")
  NEW="$(printf 'Sync upstream %s, renamed to Orphic\n\n%s/commit/%s\n' "${UP:0:9}" "$UPSTREAM_URL" "$UP" | git commit-tree "$TREE" "${PARENTS[@]}")"
fi
git update-ref "refs/heads/$SYNC_BRANCH" "$NEW"
echo "sync-upstream.sh: $SYNC_BRANCH is at ${NEW:0:9}"
if [[ "$MERGE" -eq 1 ]]; then
  git merge --no-edit "$SYNC_BRANCH"
fi
