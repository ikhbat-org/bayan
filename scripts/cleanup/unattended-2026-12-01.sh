#!/usr/bin/env bash
# Written 2026-12-01 by the unattended session on spec 020 (T12 review fixes onward) and Neon's agent-side items.
# Worktrees and branches merged into dev go to scripts/cleanup/merged-worktree-backlog.sh, which computes its targets
# at run time; this script runs it (same flags), then:
#   stale review branches fix/review-2026-11-10-5, fix/review-2026-11-11-3, fix/review-2026-11-11-4 (Neon, owner
#     2026-12-01): every patch on them is already on dev (checked 2026-12-01 with `git cherry dev <b>`: no `+` line).
#     Re-checked at run time; a branch with a `+` patch is listed and kept. Needs --execute --delete-stale-review-branches.
#     Their remote copies, if any, are listed for the owner (git push origin --delete <b>), never deleted here.
#   worker scratch outside the repo: /tmp/t15sh.mflj, /tmp/rr1201b-* (section 3, --execute).
# Kept on purpose: tmp/w020 (criteria and dispatch scripts the progress log cites).
# Dry run by default. --execute / -e acts.
set -euo pipefail

execute=0; branches=0; pass=()
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1; pass+=("$a") ;;
    --delete-worktree-scratch) pass+=("$a") ;;
    --delete-stale-review-branches) branches=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
if [ "$(git branch --show-current)" != "dev" ]; then
  printf 'refuse: run from a checkout on dev (here: %s).\n' "$(git branch --show-current)"; exit 1
fi
failed=0

# 1. merged worktrees and branches
bash "$(dirname "${BASH_SOURCE[0]}")/merged-worktree-backlog.sh" ${pass[@]+"${pass[@]}"} || failed=1

# 2. stale review branches whose every patch is on dev
for b in fix/review-2026-11-10-5 fix/review-2026-11-11-3 fix/review-2026-11-11-4; do
  git rev-parse -q --verify "refs/heads/$b" >/dev/null || { printf 'skip:  %s gone\n' "$b"; continue; }
  if git cherry dev "$b" | grep -q '^+'; then
    printf 'keep:  %s (a patch on it is not on dev; compare by hand)\n' "$b"; continue
  fi
  if [ $execute = 1 ] && [ $branches = 1 ]; then git branch -D "$b" >/dev/null; printf 'deleted %s\n' "$b"
  else printf 'would delete %s (every patch on dev; needs --execute --delete-stale-review-branches)\n' "$b"; fi
  if git ls-remote --exit-code --heads origin "$b" >/dev/null 2>&1; then
    printf 'owner: git push origin --delete %s\n' "$b"
  fi
done

# 3. scratch that workers left outside the repo's tmp/ (the guard blocked their own removal):
#    /tmp/t15sh.mflj (T15 writer), /tmp/rr1201b-* (review gate break-test copy, ~770 MB). Needs --execute.
for p in /tmp/t15sh.mflj /tmp/rr1201b-break.wiojl9 /tmp/rr1201b-rc.orig /tmp/rr1201b-before.txt; do
  [ -e "$p" ] || { printf 'skip:  %s gone\n' "$p"; continue; }
  if [ $execute = 1 ]; then rm -rf -- "$p"; printf 'removed %s\n' "$p"
  else printf 'would remove %s (%s)\n' "$p" "$(du -sh "$p" | cut -f1)"; fi
done

if [ $failed = 1 ]; then exit 1; fi
exit 0
