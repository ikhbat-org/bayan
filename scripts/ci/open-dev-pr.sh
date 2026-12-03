#!/usr/bin/env bash
# Sends the local dev batch to origin as a pull request into dev, after the push checks pass on its tip.
#   scripts/ci/open-dev-pr.sh [--dry-run]
# Run from a checkout on dev. dev reaches origin only this way (owner, 2026-11-30): ci.yml runs on the pull request and not
# on a push to dev, so the batch is tested once. The owner merges it on GitHub with "Create a merge commit" (never squash or
# rebase: the --no-ff history stays as it is), then the local dev fast-forwards: git merge --ff-only origin/dev.
# Steps: fetch origin; refuse when origin/dev is not an ancestor of dev (fast-forward first) or dev is not ahead; run the push
# checks on the tip (OPEN_DEV_PR_CHECK, default bash scripts/ci/pre-push.sh <sha>); push the tip to the open batch pull
# request's branch when there is one (a fast-forward), else to a new chore/dev-batch-<date>[-n] and open a pull request with gh.
# --dry-run prints what it would push and open, and runs no check.
# Exit 0 done (or nothing to send), 1 refused or failed, 2 usage.
set -uo pipefail
dry=0
case "${1:-}" in
  ("") ;;
  (--dry-run|-n) dry=1 ;;
  (*) echo "usage: scripts/ci/open-dev-pr.sh [--dry-run]" >&2; exit 2 ;;
esac
[ $# -le 1 ] || { echo "usage: scripts/ci/open-dev-pr.sh [--dry-run]" >&2; exit 2; }
top="$(git rev-parse --show-toplevel 2> /dev/null)" || { echo "open-dev-pr: not in a git repo" >&2; exit 2; }
cd "$top" || exit 2
[ "$(git symbolic-ref --quiet --short HEAD)" = dev ] || { echo "open-dev-pr: run from a checkout on dev" >&2; exit 1; }
git fetch -q origin || { echo "open-dev-pr: git fetch origin failed" >&2; exit 1; }
sha="$(git rev-parse HEAD)"
git merge-base --is-ancestor origin/dev "$sha" ||
  { echo "open-dev-pr: origin/dev is not in dev; fast-forward first: git merge --ff-only origin/dev" >&2; exit 1; }
n="$(git rev-list --count "origin/dev..$sha")"
[ "$n" -gt 0 ] || { echo "open-dev-pr: dev is at origin/dev, nothing to send"; exit 0; }
merges="$(git rev-list --count --first-parent --merges "origin/dev..$sha")"

# the open batch pull request, if any: its branch gets the new tip
open="$(gh pr list --base dev --state open --json number,headRefName --jq '.[] | select(.headRefName | startswith("chore/dev-batch-")) | "\(.number) \(.headRefName)"' | head -n 1)" ||
  { echo "open-dev-pr: gh pr list failed" >&2; exit 1; }
if [ -n "$open" ]; then
  number="${open%% *}"; name="${open#* }"
  git fetch -q origin "$name" && git merge-base --is-ancestor FETCH_HEAD "$sha" ||
    { echo "open-dev-pr: $name (pull request #$number) is not in dev; it would not fast-forward" >&2; exit 1; }
else
  name="chore/dev-batch-$(date +%Y-%m-%d)"; base="$name"; i=1
  while git ls-remote --exit-code --heads origin "$name" > /dev/null 2>&1; do i=$((i + 1)); name="$base-$i"; done
fi

if [ $dry = 1 ]; then
  echo "open-dev-pr: would check ${sha:0:10} and push it to $name ($n commits, $merges merges past origin/dev)"
  if [ -n "$open" ]; then echo "  updating pull request #$number"; else echo "  opening a pull request $name -> dev"; fi
  exit 0
fi
check="${OPEN_DEV_PR_CHECK:-bash scripts/ci/pre-push.sh}"
$check "$sha" || { echo "open-dev-pr: the push checks failed on ${sha:0:10}; nothing pushed" >&2; exit 1; }
git push -q origin "$sha:refs/heads/$name" || { echo "open-dev-pr: git push to $name failed" >&2; exit 1; }
if [ -n "$open" ]; then
  echo "open-dev-pr: pushed ${sha:0:10} to $name; pull request #$number updated"
  exit 0
fi
body="$(
  printf '%s commits, %s merges past origin/dev (%s), checked by scripts/ci/pre-push.sh.\n\n' "$n" "$merges" "$(git rev-parse --short origin/dev)"
  printf 'Merge with **Create a merge commit** (not squash or rebase). Then in the dev checkout: `git merge --ff-only origin/dev`.\n\n'
  git log --first-parent --format='- %s' "origin/dev..$sha"
)"
gh pr create --base dev --head "$name" --title "dev batch $(date +%Y-%m-%d): $merges merges" --body "$body" ||
  { echo "open-dev-pr: gh pr create failed; the branch $name is pushed" >&2; exit 1; }
