#!/usr/bin/env bash
# what: Mac leftovers of the 2026-12-14 session (0.5.5 release work, specs 033/034 docs). Written 2026-12-14.
#   1. installed releases in ~/.local/opt/bayan-*-macos-arm64 other than the ones ~/.local/bin/bayan and
#      ~/.local/bin/bayan-lsp link into (computed at run time; run after installing 0.5.5 to keep only 0.5.5);
#   2. this session's branches, with `git branch -d` from the dev checkout (git refuses any branch dev does not
#      hold; land/batch-1213b and fix/l043-seed-202651 are refused until chore/release-0.5.5 merges back into dev);
#   3. the gate scratch directory /tmp/gate-fasan.* left by a sanitizer gate run.
# Worktrees are not handled here: scripts/cleanup/merged-worktree-backlog.sh removes merged ones.
# usage: bash scripts/cleanup/session-2026-12-14.sh [--execute|-e]
#   Dry run by default. Exit 1 when --execute was passed and a step was refused.
set -euo pipefail

execute=0
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
failed=0
repo="$(cd "$(dirname "$0")/../.." && pwd -P)"

echo "== 1. old installs"
opt="$HOME/.local/opt"
live=$(readlink "$HOME/.local/bin/bayan" || true); live=${live%/bayan}
lsp=$(readlink "$HOME/.local/bin/bayan-lsp" || true); lsp=${lsp%/bayan-lsp}
if [ -z "$live" ] || [ ! -d "$live" ]; then
  printf 'refuse: ~/.local/bin/bayan does not link into an installed release; installs left alone.\n'; failed=1
else
  for p in "$opt"/bayan-*-macos-arm64; do
    [ -d "$p" ] || { printf 'skip:  no installs in %s\n' "$opt"; break; }
    if [ "$p" = "$live" ] || [ "$p" = "$lsp" ]; then printf 'keep:  %s (linked from ~/.local/bin)\n' "$p"; continue; fi
    if [ $execute = 1 ]; then rm -rf -- "$p"; printf 'removed %s\n' "$p"
    else printf 'would remove %s (%s)\n' "$p" "$(du -sh "$p" | cut -f1)"; fi
  done
fi

echo "== 2. session branches (git branch -d from the dev checkout)"
devwt=$(git -C "$repo" worktree list --porcelain | awk '/^worktree /{w=$2} /^branch refs\/heads\/dev$/{print w}')
if [ -z "$devwt" ]; then
  printf 'refuse: no worktree has dev checked out; branches left alone.\n'; failed=1
else
  for b in land/list-remove fix/lsan-ide-streams-row fix/styleenv-test-tempdir fix/nightly-modes-case-env \
           docs/session-2026-12-14 docs/session-2026-12-14-c docs/session-2026-12-14-d docs/session-2026-12-14-e \
           docs/session-2026-12-14-f docs/session-2026-12-14-g docs/session-2026-12-14-h \
           land/batch-1213b fix/l043-seed-202651; do
    if ! git -C "$devwt" rev-parse --verify --quiet "refs/heads/$b" >/dev/null; then
      printf 'skip:  branch %s no longer exists\n' "$b"; continue
    fi
    if ! git -C "$devwt" merge-base --is-ancestor "$b" dev; then
      printf 'keep:  %s (dev does not hold it yet)\n' "$b"; continue
    fi
    if [ $execute = 1 ]; then
      git -C "$devwt" branch -d "$b" || { printf '  refused. Left alone.\n'; failed=1; }
    else printf 'would delete branch %s\n' "$b"; fi
  done
fi

echo "== 3. /tmp gate scratch"
found=0
for p in /tmp/gate-fasan.*; do
  [ -d "$p" ] || continue
  found=1
  if lsof +D "$p" >/dev/null 2>&1; then printf 'keep:  %s (in use)\n' "$p"; continue; fi
  if [ $execute = 1 ]; then rm -rf -- "$p"; printf 'removed %s\n' "$p"
  else printf 'would remove %s (%s)\n' "$p" "$(du -sh "$p" | cut -f1)"; fi
done
[ $found = 1 ] || printf 'skip:  no /tmp/gate-fasan.* left\n'

echo "== remaining"
ls -d "$opt"/bayan-*-macos-arm64 2>/dev/null || true
if [ $execute = 1 ] && [ $failed = 1 ]; then exit 1; fi
exit 0
