#!/usr/bin/env bash
# what: removes 17 worktrees (and their branches) that merged-worktree-backlog.sh keeps because their commits are not
#   ancestors of dev or feat/027-effects, although every commit's patch is already there under another sha
#   (cherry-picked, rebased or squashed in). Triage of 2026-12-08: `git cherry` shows 0 '+' commits against dev or
#   against feat/027-effects for each branch below. Limit: `git cherry` compares patches only; a later revert upstream or
#   an edit made inside a merge commit on the branch is not seen. The list was triaged by hand for that reason.
# Rechecked at run time, per branch: both upstreams resolve and `git cherry` succeeds; still 0 unique patches against
#   dev or feat/027-effects; worktree not locked; no modified or untracked files; branch, HEAD and files not moved in
#   the last 24h; ignored files beyond build output held unless --delete-worktree-scratch. Any miss keeps the pair.
# usage: bash scripts/cleanup/patch-merged-worktrees-2026-12-08.sh [--execute|-e] [--delete-worktree-scratch]
#   Dry run by default. Run from any checkout of the repo.
set -euo pipefail

exec_=0; scratch=0
for a in "$@"; do
  case "$a" in
    --execute|-e) exec_=1 ;;
    --delete-worktree-scratch) scratch=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
for up in dev feat/027-effects; do
  git rev-parse -q --verify "refs/heads/$up" >/dev/null || { printf 'refuse: branch %s not found.\n' "$up"; exit 1; }
done

branches=(
  chore/worker-bench-opus chore/worker-bench-sonnet chore/worker-bench2-opus chore/worker-bench2-sonnet
  chore/worker-byn026-t2t4 chore/worker-fiber-csharp chore/worker-fiber-probe-a chore/worker-fiber-probe-b
  chore/worker-p027-t17 chore/worker-p029-gate chore/worker-rev1203b chore/worker-p020-t31 trial/027-wlt1
  chore/worker-laws-rework chore/worker-rv1207-span-cycle2 chore/worker-w1c-fix3 chore/worker-w1c-fix4
)
recent=$(( $(date +%s) - 24 * 3600 ))

# wt_of BRANCH: "<path>\t<0|1 locked>" of the worktree holding BRANCH; the locked line follows the branch line.
wt_of() {
  git worktree list --porcelain | awk -v b="refs/heads/$1" '
    function out() { if (w != "" && hit) print w "\t" l; w = ""; hit = 0; l = 0 }
    /^worktree /{out(); w = substr($0, 10)} $0 == "branch " b {hit = 1} /^locked/{l = 1} END{out()}'
}
# unique UPSTREAM BRANCH: count of '+' commits; exits the script if git cherry fails.
unique() {
  local o; o=$(git cherry "$1" "$2") || { printf 'refuse: git cherry %s %s failed.\n' "$1" "$2" >&2; exit 1; }
  printf '%s\n' "$o" | grep -c '^+' || true
}
newest() {  # newest of the branch reflog, the worktree HEAD reflog and the tip commit time
  local best t
  best=$(git log -1 --format=%ct "refs/heads/$1")
  for t in $(git log -g -1 --format=%gd --date=unix "refs/heads/$1" 2>/dev/null | sed -n 's/.*@{\([0-9]*\)}$/\1/p') \
           ${2:+$(git -C "$2" log -g -1 --format=%gd --date=unix HEAD 2>/dev/null | sed -n 's/.*@{\([0-9]*\)}$/\1/p')}; do
    [ "$t" -gt "$best" ] && best=$t
  done
  printf '%s' "$best"
}

removed=0; kept=0; held=0
keep() { printf 'keep:  %s (%s)\n' "$1" "$2"; kept=$((kept+1)); }
for br in "${branches[@]}"; do
  if ! git show-ref --verify --quiet "refs/heads/$br"; then printf 'gone:  %s\n' "$br"; continue; fi
  a=$(unique dev "$br"); b=$(unique feat/027-effects "$br")
  if [ "$a" -ne 0 ] && [ "$b" -ne 0 ]; then keep "$br" "$a patches not in dev, $b not in feat/027-effects"; continue; fi
  line=$(wt_of "$br"); wt=${line%$'\t'*}; locked=${line##*$'\t'}
  moved=$(newest "$br" "$wt" 2>/dev/null || true)
  case "$moved" in ''|*[!0-9]*) keep "$br" "when it last moved is unreadable"; continue ;; esac
  if [ "$moved" -gt "$recent" ]; then keep "$br" "moved in the last 24h"; continue; fi
  if [ -n "$wt" ]; then
    [ "$locked" = 1 ] && { keep "$wt" "locked"; continue; }
    st=$(git -C "$wt" status --porcelain) || { keep "$wt" "git status failed"; continue; }
    [ -n "$st" ] && { keep "$wt" "modified or untracked files"; continue; }
    if [ -n "$(find "$wt" -path "$wt/.git" -prune -o -type f -mmin -1440 -print -quit 2>/dev/null)" ]; then
      keep "$wt" "files changed in the last 24h"; continue
    fi
    other=$(git -C "$wt" status --porcelain --ignored | sed -n 's/^!! //p' \
      | grep -Ev '(^|/)(bin|obj|\.cache|dist|zig-cache|\.zig-cache)/$|(^|/)\.DS_Store$|\.o$|^\.claude/scheduled_tasks\.lock$' || true)
    if [ -n "$other" ] && [ "$scratch" -eq 0 ]; then
      printf 'hold:  %s (ignored files: %s; needs --delete-worktree-scratch)\n' "$wt" "$(printf '%s\n' "$other" | head -3 | tr '\n' ' ')"
      held=$((held+1)); continue
    fi
  fi
  if [ "$exec_" -eq 1 ]; then
    if [ -n "$wt" ] && ! git worktree remove "$wt"; then keep "$wt" "git worktree remove refused"; continue; fi
    git branch -D "$br" || { keep "$br" "git branch -D refused after the worktree went"; continue; }
  else
    printf 'would remove: %s %s\n' "$br" "${wt:-(no worktree)}"
  fi
  removed=$((removed+1))
done
printf '%s %d, kept %d, held for --delete-worktree-scratch %d\n' \
  "$([ "$exec_" -eq 1 ] && echo removed || echo 'would remove')" "$removed" "$kept" "$held"
