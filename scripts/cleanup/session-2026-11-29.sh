#!/usr/bin/env bash
# Written 2026-11-29 (session: release 0.4.2 dry-run fixes, spec 026 T8-T12 + dev merge, spec 020 T1 measurements,
# review fix 2026-11-29-3).
# Removes this session's scratch: tmp/w026 (026 run logs, criteria, review diffs), the 020 T1 bundles in tmp/w020,
# the fix-review worktree's tmp/dbg-lock, /tmp/gate026.LTW4 (a gate scratch dir made outside the repo), and the
# stray bayan worktree /Users/sy/.claude/.worktrees/feat-worker-repo-policy (wrong location; clean, branch
# feat/worker-repo-policy already in dev; the branch itself is kept). With --remove-remote also: the wp1 WSL clones
# ~/bayan-t1-<sha> and C:/home/code/extrode.com/bayan/tmp/<sha>.bundle for each sha below, tmp/t1-remote.sh there,
# and on wlt1 the 020 T1 timing files (tmp/unit-times.{sh,tsv,tsv.last}, tmp/unit-times-redo.tsv, tmp/units.tsv,
# tmp/units-now.tsv). tmp/w020 notes (t1-figures.md, replay*.tsv, weights) are kept for 020 T2.
# Also removes finished worktrees (section 1c, branches kept): this session's merged ones, which
# merged-worktree-backlog.sh keeps for 24 h, and the 026 writer worktrees once feat/026 is in dev. Older merged
# worktrees holding scratch are merged-worktree-backlog.sh --execute --delete-worktree-scratch (51 on 2026-11-29; that
# script also deletes their merged branches with git branch -d). worker-f026-fix-a holds 7526b37ac, a duplicate LSP fix
# left out of feat/026 on purpose; it is not removed here.
# Each local target is checked for git tracking at run time and refused if tracked.
# usage: bash scripts/cleanup/session-2026-11-29.sh [--execute|-e] [--remove-remote]   (dry run by default)
set -euo pipefail

execute=0; remote=0; failed=0
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1 ;;
    --remove-remote) remote=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
repo=$(git rev-parse --path-format=absolute --git-common-dir); repo=${repo%/.git}
shas="0680c3aba 4994c5944 5d4609844 b80c2c443"
stray=/Users/sy/.claude/.worktrees/feat-worker-repo-policy

# 1. local scratch (paths relative to the main checkout)
rels="tmp/w026 .worktrees/fix-review-2026-11-29-2/tmp/dbg-lock"
for s in $shas; do rels="$rels tmp/w020/$s.bundle"; done
for rel in $rels; do
  p="$repo/$rel"
  if [ ! -e "$p" ]; then printf 'skip:  %s is gone\n' "$rel"; continue; fi
  if git -C "$(dirname "$p")" ls-files --error-unmatch -- "$(basename "$p")" >/dev/null 2>&1; then
    printf 'refuse: %s is tracked by git. Propose it as a commit instead. Left alone.\n' "$rel"; failed=1; continue
  fi
  if [ $execute = 1 ]; then
    rm -rf -- "$p" && printf 'removed %s\n' "$rel" || { printf 'failed: %s\n' "$rel"; failed=1; }
  else
    printf 'would remove %s (%s)\n' "$rel" "$(du -sh "$p" | cut -f1)"
  fi
done

# 1b. gate scratch outside the repo
if [ -e /tmp/gate026.LTW4 ]; then
  if [ $execute = 1 ]; then rm -rf -- /tmp/gate026.LTW4 && echo "removed /tmp/gate026.LTW4" || failed=1
  else printf 'would remove /tmp/gate026.LTW4 (%s)\n' "$(du -sh /tmp/gate026.LTW4 | cut -f1)"; fi
fi

# 1c. finished worktrees: the stray one, this session's merged branches (merged-worktree-backlog.sh keeps them for 24 h),
#     and the 026 writers once feat/026 is in dev. Each only when its branch tip is in dev and it has no modified or
#     untracked files; its ignored scratch (tmp/, out/) goes with it. Branches are kept.
w=$repo/.worktrees
for t in "$stray" $w/chore-ci-preflight $w/chore-golden-split $w/chore-laws-tidy $w/fix-review-2026-11-29-2 \
         $w/fix-review-2026-11-29-3 $w/fix-script-tests-env $w/worker-byn026-t2t4 $w/worker-byn026-t2t4b \
         $w/worker-byn026-t5t7 $w/worker-byn026-t8t9 $w/worker-f026-fix-c; do
  [ -e "$t" ] || { printf 'skip:  %s is gone\n' "$t"; continue; }
  br=$(git -C "$t" branch --show-current 2>/dev/null) || { echo "keep:  $t is not a git worktree"; continue; }
  if [ -n "$(git -C "$t" status --porcelain)" ]; then
    echo "keep:  $t has modified or untracked files"
  elif ! git -C "$repo" merge-base --is-ancestor "$br" dev; then
    echo "keep:  $t ($br not in dev yet)"
  elif [ $execute = 1 ]; then
    git -C "$repo" worktree remove --force "$t" && echo "removed worktree $t (branch $br kept)" || failed=1
  else
    echo "would remove worktree $t (branch $br kept)"
  fi
done

# 2. remote: wp1 WSL clones and the Windows-side bundles and script
if [ $execute = 1 ] && [ $remote = 1 ]; then
  for s in $shas; do
    ssh wp1 "wsl -d Debian -- rm -rf /home/sy/bayan-t1-$s /mnt/c/home/code/extrode.com/bayan/tmp/$s.bundle" 2>&1 | grep -v 'post-quantum\|store now\|pq.html' || true
  done
  ssh wp1 "wsl -d Debian -- rm -f /mnt/c/home/code/extrode.com/bayan/tmp/t1-remote.sh" 2>&1 | grep -v 'post-quantum\|store now\|pq.html' || true
  left=$(ssh wp1 "wsl -d Debian -- bash -c 'ls -d /home/sy/bayan-t1-* 2>/dev/null'" 2>/dev/null || true)
  [ -z "$left" ] && echo "removed wp1 WSL clones and bundles" || { echo "wp1: still present: $left"; failed=1; }
else
  printf 'would remove on wp1: ~/bayan-t1-{%s} (WSL), tmp/<sha>.bundle each, tmp/t1-remote.sh\n' "${shas// /,}"
fi

# 2b. remote: wlt1 unit-timing files
if [ $execute = 1 ] && [ $remote = 1 ]; then
  t='C:\home\code\extrode.com\bayan\tmp\'
  ssh wlt1 "Remove-Item -Force -ErrorAction SilentlyContinue ${t}unit-times.sh,${t}unit-times.tsv,${t}unit-times.tsv.last,${t}unit-times-redo.tsv,${t}units.tsv,${t}units-now.tsv" 2>&1 | grep -v "post-quantum\|store now\|pq.html" || true
  left=$(ssh wlt1 "(Get-ChildItem -ErrorAction SilentlyContinue ${t}unit-times*,${t}units.tsv,${t}units-now.tsv).Count" 2>/dev/null | tr -d "\r" || echo unreachable)
  [ "$left" = 0 ] && echo "removed wlt1 unit-timing files" || { echo "wlt1: still present or unreachable: $left"; failed=1; }
else
  echo "would remove on wlt1: tmp/unit-times.sh, tmp/unit-times.tsv(.last), tmp/unit-times-redo.tsv, tmp/units.tsv, tmp/units-now.tsv"
fi

# 3. remaining state
git -C "$repo" worktree list | grep -c 'worker-byn026\|worker-f026' | sed 's/^/026 worker worktrees left (merged-worktree-backlog.sh): /' || true
[ $execute = 1 ] || echo "dry run; pass --execute (and --remove-remote for wp1/wlt1) to remove"
[ $execute = 1 ] && exit $failed || exit 0
