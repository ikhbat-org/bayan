#!/usr/bin/env bash
# Cleanup (written 2026-12-15: 104 worktrees against an owner cap of 20, and writers refused at the cap): removes the
# worktrees whose work is NOT in dev but which are idle and clean. Branches are kept, so every commit stays reachable;
# `git worktree add .worktrees/<name> <branch>` brings one back. merged-worktree-backlog.sh handles the merged ones.
# A worktree is removed when:
#   - its branch or HEAD has not moved in the last $CLEANUP_IDLE_HOURS hours (default 48);
#   - it has no modified or untracked files and is not locked;
#   - it is not the main worktree, not on dev, and not named in $CLEANUP_KEEP (space-separated paths below .worktrees/,
#     default: the worktrees in use on 2026-12-15).
# `git worktree remove` deletes ignored files too (tmp/ test output, build output): that needs --delete-worktree-scratch
# as well as --execute, since it cannot be undone. Without it, a worktree holding ignored files is listed and kept.
# Dry run by default. --execute / -e acts.
set -euo pipefail

execute=0; scratch=0
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1 ;;
    --delete-worktree-scratch) scratch=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
main="$(git rev-parse --path-format=absolute --git-common-dir)"; main="${main%/.git}"
cd "$main"
keep=" ${CLEANUP_KEEP:-dev-land memory-ceiling q311} "
idle=$(( $(date +%s) - ${CLEANUP_IDLE_HOURS:-48} * 3600 ))
removed=0; kept=0; failed=0

last_moved() {  # newest of the worktree HEAD reflog, the branch reflog and the tip commit time
  local best=0 t ref
  for ref in HEAD ${2:+"refs/heads/$2"}; do
    t="$(git -C "$1" log -g -1 --date=unix --format=%gd "$ref" 2>/dev/null | sed -n 's/.*@{\([0-9]*\)}$/\1/p' || true)"
    [ -n "$t" ] && [ "$t" -gt "$best" ] && best="$t"
  done
  t="$(git -C "$1" log -1 --format=%ct HEAD 2>/dev/null || true)"
  [ -n "$t" ] && [ "$t" -gt "$best" ] && best="$t"
  printf '%s' "$best"
}

while IFS=$'\037' read -r wt br locked; do
  [ "$wt" = "$main" ] || [ "$br" = dev ] && continue
  rel="${wt#"$main"/}"; name="${rel#.worktrees/}"; label="${br:-detached}"
  case "$rel" in .worktrees/*/*) ;; .worktrees/*) ;; *) printf 'keep:  %s (outside .worktrees/)\n' "$rel"; kept=$((kept+1)); continue ;; esac
  case "$keep" in *" $name "*) printf 'keep:  %s (in CLEANUP_KEEP)\n' "$rel"; kept=$((kept+1)); continue ;; esac
  [ -d "$wt" ] || { printf 'skip:  %s is gone (git worktree prune drops it)\n' "$rel"; continue; }
  [ "$locked" = 1 ] && { printf 'keep:  %s (locked)\n' "$rel"; kept=$((kept+1)); continue; }
  t="$(last_moved "$wt" "$br")"
  [ "${t:-0}" -gt "$idle" ] && { printf 'keep:  %s (%s moved in the last %sh)\n' "$rel" "$label" "${CLEANUP_IDLE_HOURS:-48}"; kept=$((kept+1)); continue; }
  if [ -n "$(git -C "$wt" status --porcelain 2>/dev/null)" ]; then
    printf 'keep:  %s (%s has modified or untracked files)\n' "$rel" "$label"; kept=$((kept+1)); continue
  fi
  ign="$(git -C "$wt" status --porcelain --ignored 2>/dev/null | grep -c '^!!' || true)"
  if [ "$ign" -gt 0 ] && [ $scratch = 0 ]; then
    printf 'keep:  %s (%s; %s ignored paths: add --delete-worktree-scratch)\n' "$rel" "$label" "$ign"; kept=$((kept+1)); continue
  fi
  if [ $execute = 0 ]; then
    printf 'would remove: %s (%s, branch kept%s)\n' "$rel" "$label" "$([ "$ign" -gt 0 ] && printf ', %s ignored paths deleted' "$ign")"
    removed=$((removed+1)); continue
  fi
  if git worktree remove --force "$wt" >/dev/null 2>&1; then printf 'removed: %s (%s kept)\n' "$rel" "$label"; removed=$((removed+1))
  else printf 'FAILED: %s\n' "$rel"; failed=$((failed+1)); fi
done < <(git worktree list --porcelain | awk '
  /^worktree /{ if (w != "") printf "%s\037%s\037%s\n", w, b, l; w = substr($0, 10); b = ""; l = 0 }
  /^branch /{ b = substr($0, 8); sub(/^refs\/heads\//, "", b) }
  /^locked/{ l = 1 }
  END { if (w != "") printf "%s\037%s\037%s\n", w, b, l }')

printf '== %s %d, kept %d, failed %d\n' "$([ $execute = 1 ] && echo removed || echo 'would remove')" "$removed" "$kept" "$failed"
[ $execute = 1 ] && git worktree prune
[ $failed = 0 ]
