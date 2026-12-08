#!/usr/bin/env bash
# Recurring cleanup (written 2026-11-02, after spec 015 prep left 184 worktrees behind): removes every worktree whose
# work dev already holds, then its branch. The targets are computed at run time, so the script is re-run whenever the
# backlog grows again.
# A worktree is removed when:
#   - its branch tip is in dev (a detached one: its HEAD is in dev);
#   - its branch or HEAD has not moved in the last $CLEANUP_RECENT_HOURS hours (default 24), so a worktree just cut from
#     dev for new work, whose tip is still a dev commit, is kept;
#   - it is not locked, not the worktree this runs from, not on dev, and has no modified or untracked files.
# `git worktree remove` also deletes ignored files. Build output (bin/, obj/, TestResults/, __pycache__/, .DS_Store) goes
# with --execute; any other ignored content (a tmp/ of test runs, say) also needs --delete-worktree-scratch.
# --into <branch> (repeatable) counts work held by that branch as merged too (e.g. a feature branch that collects task
# branches before it reaches dev); dev is always a target. A branch held only by a non-dev target is deleted with -D,
# since -d checks dev alone; the ancestry check above has already proven the target holds every commit. A target's own
# worktree is never removed.
# Dry run by default. --execute / -e acts.
set -euo pipefail

execute=0; scratch=0; targets=(dev)
while [ $# -gt 0 ]; do
  case "$1" in
    --execute|-e) execute=1 ;;
    --delete-worktree-scratch) scratch=1 ;;
    --into)
      [ $# -ge 2 ] || { printf -- '--into needs a branch\n'; exit 2; }
      git rev-parse -q --verify "refs/heads/$2" >/dev/null || { printf 'no such branch: %s\n' "$2"; exit 2; }
      targets+=("$2"); shift ;;
    *) printf 'unknown flag: %s\n' "$1"; exit 2 ;;
  esac
  shift
done
is_target() { local t; for t in "${targets[@]}"; do [ "$t" = "$1" ] && return 0; done; return 1; }
# held_by TIP: the first target whose tip holds TIP, empty when none does.
held_by() { local t; for t in "${targets[@]}"; do
  git merge-base --is-ancestor "$1" "refs/heads/$t" 2>/dev/null && { printf '%s' "$t"; return 0; }; done; return 0; }
repo="$(git rev-parse --show-toplevel)"
cd "$repo"
failed=0; removed=0; kept=0; held=0
recent=$(( $(date +%s) - ${CLEANUP_RECENT_HOURS:-24} * 3600 ))

if [ "$(git branch --show-current)" != "dev" ]; then
  printf 'refuse: check out dev first (on %s).\n' "$(git branch --show-current)"; exit 1
fi
main="$(git rev-parse --path-format=absolute --git-common-dir)"; main="${main%/.git}"

# reflog_time WT REF: the time of REF's newest reflog entry (not its commit's date), empty when it has none.
reflog_time() { git -C "$1" log -g -1 --date=unix --format=%gd "$2" 2>/dev/null | sed -n 's/.*@{\([0-9]*\)}$/\1/p' || true; }
# last_moved WT BRANCH: the newest of the branch's reflog, the worktree's HEAD reflog (a fresh `git worktree add` of an old
# branch moves only HEAD) and the tip commit; empty when none of them can be read.
last_moved() {
  local t best="" ref
  for ref in ${2:+"refs/heads/$2"} HEAD; do
    t="$(reflog_time "$1" "$ref")"; [ -n "$t" ] && { [ -z "$best" ] || [ "$t" -gt "$best" ]; } && best="$t"
  done
  t="$(git -C "$1" log -1 --format=%ct HEAD 2>/dev/null || true)"
  [ -n "$t" ] && { [ -z "$best" ] || [ "$t" -gt "$best" ]; } && best="$t"
  printf '%s' "$best"
}

printf '== worktrees whose work %s holds\n' "${targets[*]}"
while IFS=$'\037' read -r wt br locked; do  # not a tab: IFS whitespace merges an empty branch away
  # The main worktree, the one this runs from and dev itself are never targets.
  [ "$wt" = "$main" ] || [ "$wt" = "$repo" ] || { [ -n "$br" ] && is_target "$br"; } && continue
  rel="${wt#"$repo"/}"; label="${br:-detached}"
  if [ ! -d "$wt" ]; then printf 'skip:  %s is gone (git worktree prune drops it)\n' "$rel"; continue; fi
  if [ "$locked" = 1 ]; then printf 'keep:  %s (locked)\n' "$rel"; kept=$((kept+1)); continue; fi
  # main is an ancestor of dev, so a release checkout looks merged; it and its branch are never removed.
  case "$br" in main|master) printf 'keep:  %s (%s is long-lived)\n' "$rel" "$br"; kept=$((kept+1)); continue ;; esac
  if [ -n "$br" ]; then tip="refs/heads/$br"
  elif ! tip="$(git -C "$wt" rev-parse HEAD 2>/dev/null)"; then
    printf 'keep:  %s (HEAD unreadable)\n' "$rel"; kept=$((kept+1)); continue
  fi
  into="$(held_by "$tip")"
  if [ -z "$into" ]; then
    printf 'keep:  %s (%s not in %s)\n' "$rel" "$label" "${targets[*]}"; kept=$((kept+1)); continue
  fi
  del=-d; [ "$into" = dev ] || del=-D
  moved="$(last_moved "$wt" "$br")"
  if [ -z "$moved" ]; then printf 'keep:  %s (when it last moved is unreadable)\n' "$rel"; kept=$((kept+1)); continue; fi
  if [ "$moved" -gt "$recent" ]; then
    printf 'keep:  %s (%s moved in the last %sh)\n' "$rel" "$label" "${CLEANUP_RECENT_HOURS:-24}"; kept=$((kept+1)); continue
  fi
  if [ -n "$(git -C "$wt" status --porcelain)" ]; then
    printf 'keep:  %s (modified or untracked files)\n' "$rel"; kept=$((kept+1)); continue
  fi
  other="$(git -C "$wt" status --porcelain --ignored | sed -n 's/^!! //p' \
    | grep -Ev '(^|/)(bin|obj|TestResults|__pycache__)/$|(^|/)\.DS_Store$' || true)"
  if [ -n "$other" ] && [ $scratch -eq 0 ]; then
    printf 'hold:  %s (ignored files beyond build output: %s; needs --delete-worktree-scratch)\n' \
      "$rel" "$(printf '%s\n' "$other" | head -3 | tr '\n' ' ')"; held=$((held+1))
    continue
  fi
  if [ $execute -eq 0 ]; then
    printf 'would: git worktree remove %s\n' "$rel"; [ -n "$br" ] && printf 'would: git branch %s %s (in %s)\n' "$del" "$br" "$into"
    continue
  fi
  if ! git worktree remove "$wt"; then printf '  refused: %s (git said why above). Left alone.\n' "$rel"; failed=1; continue; fi
  printf 'removed: %s\n' "$rel"; removed=$((removed+1))
  if [ -n "$br" ]; then
    # Re-check right before a forced delete: the target could have been reset since the first check.
    if [ "$del" = -D ] && ! git merge-base --is-ancestor "refs/heads/$br" "refs/heads/$into"; then
      printf '  refused: branch %s no longer in %s. Left alone.\n' "$br" "$into"; failed=1
    else
      git branch "$del" "$br" || { printf '  refused: branch %s. Left alone.\n' "$br"; failed=1; }
    fi
  fi
done < <(git worktree list --porcelain | awk '
  function out() { if (w != "") print w "\037" b "\037" l; w = ""; b = ""; l = 0 }
  /^worktree /{out(); w = substr($0, 10)} /^branch /{b = substr($0, 19)} /^locked/{l = 1} END{out()}')

if [ $execute -eq 1 ]; then git worktree prune; else printf 'would: git worktree prune\n'; fi
printf '\nremoved %s, kept %s, held for --delete-worktree-scratch %s; %s worktrees remain\n' \
  "$removed" "$kept" "$held" "$(git worktree list | wc -l | tr -d ' ')"
if [ $execute -eq 1 ] && [ $failed -eq 1 ]; then exit 1; fi
exit 0
