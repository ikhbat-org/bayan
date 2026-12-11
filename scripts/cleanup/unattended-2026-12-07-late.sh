#!/usr/bin/env bash
# what: second pass after unattended-2026-12-07.sh. Removes worktrees (and their branches) whose work is held by dev or
#   by feat/027-effects, the branch that collects 027 task branches before 027 reaches dev (027-w2b-merge,
#   027-wave3-merge, 027-shield-merge, 027-t32, worker-027-dev-sync, the ccc branches already merged there, and stray
#   ones under tmp/). Runs scripts/cleanup/merged-worktree-backlog.sh --into feat/027-effects; it computes targets at
#   run time and keeps anything unmerged, moved in the last 24h, locked, or with modified/untracked files. Every kept
#   worktree is listed with its reason, so the dry run is also the list of work held nowhere else.
# Kept on purpose: feat/027-effects itself and its worktree (a --into target is never removed).
# usage: bash scripts/cleanup/unattended-2026-12-07-late.sh [--execute|-e] [--delete-worktree-scratch]
#   Dry run by default. Run from a checkout on dev.
set -euo pipefail

pass=()
for a in "$@"; do
  case "$a" in
    --execute|-e|--delete-worktree-scratch) pass+=("$a") ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
if [ "$(git branch --show-current)" != "dev" ]; then
  printf 'refuse: run from a checkout on dev (here: %s).\n' "$(git branch --show-current)"; exit 1
fi
exec bash "$(dirname "${BASH_SOURCE[0]}")/merged-worktree-backlog.sh" --into feat/027-effects ${pass[@]+"${pass[@]}"}
