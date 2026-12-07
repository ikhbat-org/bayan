#!/usr/bin/env bash
# what: removes what the 2026-12-07 unattended session (laws rework, 027 wave 3 + shield merges, dev review fixes,
#   prune fix) left behind.
#   1. worktrees and branches merged into dev (laws-1207, worker-laws-rework, fix-rtc-sd-pam, review-1207, rv2-build,
#      docs-session-1207 once merged): runs scripts/cleanup/merged-worktree-backlog.sh; it computes targets at run time.
#      Worktrees merged only into feat/027-effects (027-w2b-merge, 027-wave3-merge, 027-shield-merge) go the same way
#      once 027 reaches dev.
#   2. ship/* branches: tips bundled to wp1 for remote test runs; each tip is in the branch it was cut from.
#   3. test/027-w1d-break-f: a break-test branch, never meant to merge. Needs --delete-break-test-branch.
# Kept on purpose: 027-w3b (ccc work in flight), 027-dev-sync (dev → 027 sync in progress), tmp/laws-review and
#   tmp/027 (logs the decisions file cites).
# usage: bash scripts/cleanup/unattended-2026-12-07.sh [--execute|-e] [--delete-worktree-scratch]
#   [--delete-break-test-branch]   Dry run by default.
set -euo pipefail

execute=0; breaktest=0; pass=()
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1; pass+=("$a") ;;
    --delete-worktree-scratch) pass+=("$a") ;;
    --delete-break-test-branch) breaktest=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
if [ "$(git branch --show-current)" != "dev" ]; then
  printf 'refuse: run from a checkout on dev (here: %s).\n' "$(git branch --show-current)"; exit 1
fi
failed=0

# 1. merged worktrees and branches
bash "$(dirname "${BASH_SOURCE[0]}")/merged-worktree-backlog.sh" ${pass[@]+"${pass[@]}"} || failed=1

# 2. ship/* bundle branches
for b in $(git for-each-ref --format='%(refname:short)' refs/heads/ship/); do
  holder=$(git branch --contains "$b" --format='%(refname:short)' | grep -v '^ship/' | head -n 1 || true)
  if [ -z "$holder" ]; then printf 'keep:  %s (no other branch holds its tip)\n' "$b"; continue; fi
  if [ $execute = 1 ]; then git branch -D "$b" >/dev/null && printf 'deleted %s (held by %s)\n' "$b" "$holder"
  else printf 'would delete %s (held by %s)\n' "$b" "$holder"; fi
done

# 3. break-test branch
b=test/027-w1d-break-f
if git rev-parse --verify -q "refs/heads/$b" >/dev/null; then
  if [ $execute = 1 ] && [ $breaktest = 1 ]; then git branch -D "$b" >/dev/null && printf 'deleted %s\n' "$b"
  elif [ $execute = 1 ]; then printf 'keep:  %s (add --delete-break-test-branch)\n' "$b"
  else printf 'would delete %s with --delete-break-test-branch\n' "$b"; fi
else printf 'skip:  %s gone\n' "$b"; fi
exit $failed
