#!/usr/bin/env bash
# what: deletes what is left of .worktrees/zig-trim-test and .worktrees/worker-excl. The 12-08 pinned run of
#   patch-merged-worktrees-2026-12-08.sh had `git worktree remove` stop at a read-only test fixture
#   (tmp/driver-t3/s2/clean-locked-*/out/locked) after it had already dropped the worktree's registration and most
#   files. Their branches (fix/zig-trim-test-limit, chore/worker-excl) are untouched; rerun the pinned script with -e
#   afterwards to delete them.
# Checks per dir: not a registered worktree; no .git entry; nothing but CLAUDE.md, NOTICE.md, src/ and tmp/ left.
# usage: bash scripts/cleanup/half-removed-worktrees-2026-12-08.sh [--execute|-e]   (dry run by default)
set -euo pipefail
exec_=0
case "${1:-}" in -e|--execute) exec_=1 ;; '') ;; *) printf 'unknown flag: %s\n' "$1"; exit 2 ;; esac
top=$(git rev-parse --path-format=absolute --git-common-dir)
top=${top%/.git}
for name in zig-trim-test worker-excl; do
  d="$top/.worktrees/$name"
  [ -d "$d" ] || { printf 'gone:  %s\n' "$d"; continue; }
  if git worktree list --porcelain | grep -qx "worktree $d"; then printf 'keep:  %s (still a registered worktree)\n' "$d"; continue; fi
  [ -e "$d/.git" ] && { printf 'keep:  %s (has .git)\n' "$d"; continue; }
  extra=$(ls -A "$d" | grep -vx -e CLAUDE.md -e NOTICE.md -e src -e tmp || true)
  [ -n "$extra" ] && { printf 'keep:  %s (unexpected entries: %s)\n' "$d" "$(printf '%s ' $extra)"; continue; }
  if [ "$exec_" -eq 1 ]; then
    chmod -R u+rwx "$d" || { printf 'keep:  %s (chmod failed)\n' "$d"; continue; }
    rm -rf "$d" && printf 'removed: %s\n' "$d"
  else
    printf 'would remove: %s (%s)\n' "$d" "$(du -sh "$d" | cut -f1)"
  fi
done
