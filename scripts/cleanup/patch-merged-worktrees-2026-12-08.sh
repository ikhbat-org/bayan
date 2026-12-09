#!/usr/bin/env bash
# what: removes 17 worktrees (and their branches) that merged-worktree-backlog.sh keeps because their commits are not
#   ancestors of dev or feat/027-effects, although every commit's patch is already there under another sha
#   (cherry-picked, rebased or squashed in). Triage of 2026-12-08: `git cherry` shows 0 '+' commits against dev or
#   against feat/027-effects for each branch below. Limit: `git cherry` compares patches only; a later revert upstream or
#   an edit made inside a merge commit on the branch is not seen. The list was triaged by hand for that reason.
# Rechecked at run time, per branch: both upstreams resolve and `git cherry` succeeds; still 0 unique patches against
#   dev or feat/027-effects; worktree not locked; no modified or untracked files; branch, HEAD and files not moved in
#   the last 24h; ignored files beyond build output held unless --delete-worktree-scratch. Any miss keeps the pair.
# --pinned FILE: take the branches from FILE instead, one "<branch> <sha>" per line ('#' comments allowed): branches
#   classified by hand as landed another way or superseded, which still have unique patches. Each goes only while its
#   tip is still <sha> (the patch check is skipped; the triage is the evidence); every other check above still applies.
# --save-dirty DIR (with --pinned only): a pinned worktree with modified or untracked files is not kept; its changes are
#   saved first to DIR/<worktree name>.status and DIR/<worktree name>.patch: the working tree against HEAD, untracked
#   files included and ignored ones not, built in a scratch index (the worktree's own index may be broken), then it goes
#   with `git worktree remove --force`. Restore: `git apply DIR/<name>.patch` in a checkout of the pinned sha. A failed
#   save keeps the pair; an existing DIR/<name>.patch is never overwritten. DIR is created only with -e. The save is
#   refused (pair kept) when staged content differs again in the working tree, or when the worktree holds a nested
#   repository (it would be saved as a bare gitlink): the patch could not hold either.
# usage: bash scripts/cleanup/patch-merged-worktrees-2026-12-08.sh [--execute|-e] [--delete-worktree-scratch]
#          [--pinned FILE [--save-dirty DIR]]
#   Dry run by default. Run from any checkout of the repo.
set -euo pipefail

exec_=0; scratch=0; pinned=""; save=""
while [ $# -gt 0 ]; do
  case "$1" in
    --execute|-e) exec_=1 ;;
    --delete-worktree-scratch) scratch=1 ;;
    --pinned) [ $# -ge 2 ] && [ -f "$2" ] || { printf 'refuse: --pinned needs a readable file.\n'; exit 2; }; pinned=$2; shift ;;
    --save-dirty) [ $# -ge 2 ] && [ -n "$2" ] || { printf 'refuse: --save-dirty needs a directory.\n'; exit 2; }; save=$2; shift ;;
    *) printf 'unknown flag: %s\n' "$1"; exit 2 ;;
  esac
  shift
done
[ -z "$save" ] || [ -n "$pinned" ] || { printf 'refuse: --save-dirty works only with --pinned.\n'; exit 2; }
if [ -n "$save" ] && [ "$exec_" -eq 1 ]; then
  mkdir -p "$save" && save=$(cd "$save" && pwd) || { printf 'refuse: cannot create %s.\n' "$save"; exit 2; }
fi
# save_dirty WORKTREE: write DIR/<name>.status and DIR/<name>.patch; non-zero on any failure or an existing patch.
save_dirty() {
  local n p ix
  n=$(basename "$1"); p="$save/$n.patch"; ix="$save/.$n.index"
  [ ! -e "$p" ] || { printf 'save:  %s exists\n' "$p" >&2; return 1; }
  local st; st=$(git -C "$1" status --porcelain --untracked-files=normal) || return 1
  # staged content that differs again in the working tree would be lost: the patch holds the working tree only.
  if printf '%s\n' "$st" | grep -qE '^[MADRCTU][^ ]'; then
    printf 'save:  %s has staged changes that differ from its working tree\n' "$1" >&2; return 1
  fi
  rm -f "$ix"
  GIT_INDEX_FILE="$ix" git -C "$1" read-tree HEAD && GIT_INDEX_FILE="$ix" git -C "$1" add -A . \
    && GIT_INDEX_FILE="$ix" git -C "$1" diff --cached --raw HEAD > "$p.raw" || { rm -f "$p.raw" "$ix"; return 1; }
  # a nested repository is recorded as a gitlink (mode 160000) without its files: refuse rather than lose them.
  if grep -qE '^:[0-7]{6} 160000 ' "$p.raw"; then
    rm -f "$p.raw" "$ix"; printf 'save:  %s holds a nested repository\n' "$1" >&2; return 1
  fi
  rm -f "$p.raw"
  GIT_INDEX_FILE="$ix" git -C "$1" diff --cached --binary HEAD > "$p.part" && mv "$p.part" "$p" || { rm -f "$p.part" "$ix"; return 1; }
  rm -f "$ix"
  printf '%s\n' "$st" > "$save/$n.status"
}
for up in dev feat/027-effects; do
  git rev-parse -q --verify "refs/heads/$up" >/dev/null || { printf 'refuse: branch %s not found.\n' "$up"; exit 1; }
done

branches=(
  chore/worker-bench-opus chore/worker-bench-sonnet chore/worker-bench2-opus chore/worker-bench2-sonnet
  chore/worker-byn026-t2t4 chore/worker-fiber-csharp chore/worker-fiber-probe-a chore/worker-fiber-probe-b
  chore/worker-p027-t17 chore/worker-p029-gate chore/worker-rev1203b chore/worker-p020-t31 trial/027-wlt1
  chore/worker-laws-rework chore/worker-rv1207-span-cycle2 chore/worker-w1c-fix3 chore/worker-w1c-fix4
)
pin_shas=()
if [ -n "$pinned" ]; then
  branches=()
  while read -r b s _ || [ -n "${b:-}" ]; do
    case "$b" in ''|'#'*) continue ;; esac
    case "$b" in dev|main|master|feat/027-effects) printf 'refuse: %s in %s is long-lived.\n' "$b" "$pinned"; exit 2 ;; esac
    case "$s" in *[!0-9a-f]*|'') s=x ;; esac
    [ ${#s} -eq 40 ] || { printf 'refuse: bad sha for %s in %s (need 40 hex).\n' "$b" "$pinned"; exit 2; }
    branches+=("$b"); pin_shas+=("$s")
  done < "$pinned"
  [ ${#branches[@]} -gt 0 ] || { printf 'refuse: %s lists no branches.\n' "$pinned"; exit 2; }
fi
recent=$(( $(date +%s) - 24 * 3600 ))

# wt_of BRANCH: "<path>\t<0|1 locked>" of the worktree holding BRANCH; the locked line follows the branch line.
wt_of() {
  git worktree list --porcelain | awk -v b="refs/heads/$1" '
    function out() { if (w != "" && hit) print w "\t" l; w = ""; hit = 0; l = 0 }
    /^worktree /{out(); w = substr($0, 10)} $0 == "branch " b {hit = 1} /^locked/{l = 1} END{out()}'
}
# busy_in BRANCH: the worktree path where BRANCH is being rebased or bisected (head-name of rebase-merge or rebase-apply,
# BISECT_START), read from every gitdir under the common dir, so a worktree whose directory is gone (prunable) counts too.
# Prints a reason, so the branch is kept, when the common dir cannot be read.
busy_in() {
  local cd d f h
  cd=$(git rev-parse --path-format=absolute --git-common-dir 2>/dev/null) || { printf '(git common dir unreadable)'; return; }
  for d in "$cd" "$cd"/worktrees/*; do
    [ -d "$d" ] || continue
    for f in rebase-merge/head-name rebase-apply/head-name BISECT_START; do
      [ -f "$d/$f" ] || continue
      h=$(head -n 1 "$d/$f")
      [ "${h#refs/heads/}" = "$1" ] || continue
      if [ "$d" = "$cd" ]; then dirname "$cd"; else dirname "$(head -n 1 "$d/gitdir" 2>/dev/null || echo "$d/.git")"; fi
      return
    done
  done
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
i=-1
for br in "${branches[@]}"; do
  i=$((i+1)); dirty=0
  if ! git show-ref --verify --quiet "refs/heads/$br"; then printf 'gone:  %s\n' "$br"; continue; fi
  if [ -n "$pinned" ]; then
    tip=$(git rev-parse "refs/heads/$br")
    [ "$tip" = "${pin_shas[$i]}" ] || { keep "$br" "tip ${tip:0:10} is not the pinned ${pin_shas[$i]:0:10}"; continue; }
  else
    a=$(unique dev "$br"); b=$(unique feat/027-effects "$br")
    if [ "$a" -ne 0 ] && [ "$b" -ne 0 ]; then keep "$br" "$a patches not in dev, $b not in feat/027-effects"; continue; fi
  fi
  busy=$(busy_in "$br")
  if [ -n "$busy" ]; then keep "$br" "being rebased or bisected in $busy"; continue; fi
  line=$(wt_of "$br"); wt=${line%$'\t'*}; locked=${line##*$'\t'}
  moved=$(newest "$br" "$wt" 2>/dev/null || true)
  case "$moved" in ''|*[!0-9]*) keep "$br" "when it last moved is unreadable"; continue ;; esac
  if [ "$moved" -gt "$recent" ]; then keep "$br" "moved in the last 24h"; continue; fi
  if [ -n "$wt" ]; then
    [ "$locked" = 1 ] && { keep "$wt" "locked"; continue; }
    st=$(git -C "$wt" status --porcelain --untracked-files=normal) || { keep "$wt" "git status failed"; continue; }
    if [ -n "$st" ]; then [ -n "$save" ] || { keep "$wt" "modified or untracked files"; continue; }; dirty=1; fi
    # git worktree remove stops at an unwritable dir halfway through, leaving a half-deleted unregistered checkout.
    ro=$(find "$wt" -path "$wt/.git" -prune -o -type d ! -perm -u+rwx -print -quit 2>/dev/null) || ro="${ro:-(find failed)}"
    [ -n "$ro" ] && { keep "$wt" "unwritable dir ${ro#$wt/}; chmod -R u+w it first"; continue; }
    if [ -n "$(find "$wt" -path "$wt/.git" -prune -o -type f -mmin -1440 -print -quit 2>/dev/null)" ]; then
      keep "$wt" "files changed in the last 24h"; continue
    fi
    other=$(git -C "$wt" status --porcelain --untracked-files=normal --ignored | sed -n 's/^!! //p' \
      | grep -Ev '(^|/)(bin|obj|\.cache|dist|zig-cache|\.zig-cache)/$|(^|/)\.DS_Store$|\.o$|^\.claude/scheduled_tasks\.lock$' || true)
    if [ -n "$other" ] && [ "$scratch" -eq 0 ]; then
      printf 'hold:  %s (ignored files: %s; needs --delete-worktree-scratch)\n' "$wt" "$(printf '%s\n' "$other" | head -3 | tr '\n' ' ')"
      held=$((held+1)); continue
    fi
  fi
  if [ "$exec_" -eq 1 ]; then
    if [ "$dirty" -eq 1 ]; then
      save_dirty "$wt" || { keep "$wt" "saving its changes failed"; continue; }
      git worktree remove --force "$wt" || { keep "$wt" "git worktree remove --force refused"; continue; }
      printf 'saved: %s\n' "$save/$(basename "$wt").patch"
    elif [ -n "$wt" ] && ! git worktree remove "$wt"; then keep "$wt" "git worktree remove refused"; continue; fi
    if [ -n "$pinned" ]; then  # delete only while the ref still holds the pinned sha
      git update-ref -d "refs/heads/$br" "${pin_shas[$i]}" || { keep "$br" "tip moved before the delete"; continue; }
    else git branch -D "$br"; fi || { keep "$br" "git branch -D refused after the worktree went"; continue; }
  else
    printf 'would remove: %s %s%s\n' "$br" "${wt:-(no worktree)}" "$([ "$dirty" -eq 1 ] && echo ' (dirty, saved first)')"
  fi
  removed=$((removed+1))
done
printf '%s %d, kept %d, held for --delete-worktree-scratch %d\n' \
  "$([ "$exec_" -eq 1 ] && echo removed || echo 'would remove')" "$removed" "$kept" "$held"
