#!/usr/bin/env bash
# what: removes what the 2026-12-05 unattended session (020 review fix, 0.4.4 prep, dev process docs) left behind.
#   1. worktrees and branches merged into dev (fix/review-2026-12-05-4, docs/dev-process-review once merged): runs
#      scripts/cleanup/merged-worktree-backlog.sh with the same flags; it computes its targets at run time.
#   2. scratch the rv-020-scratch writer left: /tmp/xs and tmp/xs in its worktree (.worktrees/worker-rv-020-scratch).
# Kept on purpose: tmp/review-020 in dev-land (criteria, dispatch scripts and logs the progress log cites),
#   tmp/visuals (sources of docs/assets/dev-process/).
# usage: bash scripts/cleanup/unattended-2026-12-05.sh [--execute|-e] [--delete-worktree-scratch]
#   Dry run by default.
set -euo pipefail

execute=0; pass=()
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1; pass+=("$a") ;;
    --delete-worktree-scratch) pass+=("$a") ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
if [ "$(git branch --show-current)" != "dev" ]; then
  printf 'refuse: run from a checkout on dev (here: %s).\n' "$(git branch --show-current)"; exit 1
fi
failed=0
top=$(git rev-parse --path-format=absolute --git-common-dir); top=${top%/.git}

# 1. merged worktrees and branches
bash "$(dirname "${BASH_SOURCE[0]}")/merged-worktree-backlog.sh" ${pass[@]+"${pass[@]}"} || failed=1

# 2. writer scratch
for p in /tmp/xs "$top/.worktrees/worker-rv-020-scratch/tmp/xs"; do
  [ -e "$p" ] || { printf 'skip:  %s gone\n' "$p"; continue; }
  if [ $execute = 1 ]; then rm -rf -- "$p"; printf 'removed %s\n' "$p"
  else printf 'would remove %s (%s)\n' "$p" "$(du -sh "$p" | cut -f1)"; fi
done
exit $failed
