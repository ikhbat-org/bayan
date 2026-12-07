#!/usr/bin/env bash
# what: removes 17 worktrees (and their branches) that merged-worktree-backlog.sh keeps because their commits are not
#   ancestors of dev or feat/027-effects, although every commit's patch is already there under another sha
#   (cherry-picked, rebased or squashed in). Triage of 2026-12-08: `git cherry` shows 0 '+' commits against dev or
#   against feat/027-effects for each branch below.
# Rechecked at run time, per branch: still 0 unique patches against dev or feat/027-effects, no modified or untracked
#   files, no file in the worktree changed in the last 24h, worktree not locked. Any miss keeps the pair and says why.
# usage: bash scripts/cleanup/patch-merged-worktrees-2026-12-08.sh [--execute|-e]
#   Dry run by default. Run from any checkout of the repo.
set -euo pipefail

exec_=0
for a in "$@"; do
  case "$a" in
    --execute|-e) exec_=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done

branches=(
  chore/worker-bench-opus chore/worker-bench-sonnet chore/worker-bench2-opus chore/worker-bench2-sonnet
  chore/worker-byn026-t2t4 chore/worker-fiber-csharp chore/worker-fiber-probe-a chore/worker-fiber-probe-b
  chore/worker-p027-t17 chore/worker-p029-gate chore/worker-rev1203b chore/worker-p020-t31 trial/027-wlt1
  chore/worker-laws-rework chore/worker-rv1207-span-cycle2 chore/worker-w1c-fix3 chore/worker-w1c-fix4
)

wt_of() {
  git worktree list --porcelain | awk -v b="refs/heads/$1" '
    /^worktree /{w=substr($0,10)} /^locked/{l[w]=1} $0=="branch " b {print w (l[w] ? "\tlocked" : "")}'
}

removed=0; kept=0
for br in "${branches[@]}"; do
  if ! git show-ref --verify --quiet "refs/heads/$br"; then printf 'gone: %s\n' "$br"; continue; fi
  a=$(git cherry dev "$br" | grep -c '^+' || true)
  b=$(git cherry feat/027-effects "$br" | grep -c '^+' || true)
  if [ "$a" -ne 0 ] && [ "$b" -ne 0 ]; then
    printf 'keep:  %s (%s patches not in dev, %s not in feat/027-effects)\n' "$br" "$a" "$b"; kept=$((kept+1)); continue
  fi
  line=$(wt_of "$br"); wt=${line%%$'\t'*}
  if [ -n "$wt" ]; then
    case "$line" in *$'\t'locked) printf 'keep:  %s (worktree locked)\n' "$wt"; kept=$((kept+1)); continue ;; esac
    if [ -n "$(git -C "$wt" status --porcelain 2>/dev/null)" ]; then
      printf 'keep:  %s (modified or untracked files)\n' "$wt"; kept=$((kept+1)); continue
    fi
    if [ -n "$(find "$wt" -path "$wt/.git" -prune -o -type f -mmin -1440 -print -quit 2>/dev/null)" ]; then
      printf 'keep:  %s (moved in the last 24h)\n' "$wt"; kept=$((kept+1)); continue
    fi
  fi
  if [ "$exec_" -eq 1 ]; then
    [ -n "$wt" ] && git worktree remove "$wt"
    git branch -D "$br"
  else
    printf 'would remove: %s %s\n' "$br" "${wt:-(no worktree)}"
  fi
  removed=$((removed+1))
done
printf '%s %d, kept %d\n' "$([ "$exec_" -eq 1 ] && echo removed || echo 'would remove')" "$removed" "$kept"
