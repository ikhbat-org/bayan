#!/usr/bin/env bash
# Cleanup after the 2026-12-05 night session (020 T13a confirming pass on wp1, 029 worker pool review fix): removes the
# local scratch those runs left in tmp/ and the wp1 WSL t13a clones under ~/code. Logs and traces stay: the 142c9c0628,
# 53cd51036 and e810b53ab1 run logs were moved to wp1 C:\home\code\t13a\archive (symlinked back from ~/code); removing
# that archive is a second flag. Merged worktrees are scripts/cleanup/merged-worktree-backlog.sh's job, not this one.
# Dry run by default. --execute / -e removes; --archived-logs also removes the wp1 archive (irreversible).
# Fails closed: a target is removed only on a positive "idle" answer; an unreadable or unexpected answer skips it.
set -euo pipefail

execute=0
logs=0
failed=0
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1 ;;
    --archived-logs) logs=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
repo="$(git rev-parse --path-format=absolute --git-common-dir)"
repo="${repo%/.git}"
cd "$repo"

# a process whose working directory or command line is under $1 (absolute); lsof and pgrep failing count as in use
local_busy() {
  cwds=$(lsof -a -d cwd -Fn 2>/dev/null) || return 0
  printf '%s\n' "$cwds" | grep -qF "n$1" && return 0
  pgrep -f -- "$1" >/dev/null 2>&1 && return 0
  return 1
}

# 1. local scratch in the main checkout's tmp/ and other worktrees' tmp/
printf '== 1. local tmp/ scratch\n'
for t in tmp/audit-029 tmp/020/bounds-scratch tmp/scratch-rv029 tmp/scratch-B.out tmp/rv \
         .worktrees/review-fix-1205/tmp/rvt .worktrees/worker-rv029-fix/tmp .worktrees/worker-iflet-w1fix/tmp; do
  if [ ! -e "$t" ]; then printf 'skip:  %s (absent)\n' "$t"; continue; fi
  if git -C "$(dirname "$t")" ls-files --error-unmatch -- "$(basename "$t")" >/dev/null 2>&1; then
    printf 'refuse: %s holds tracked files\n' "$t"; failed=1; continue
  fi
  # a worktree's session works from the worktree root and writes tmp/ by relative path: check the root
  scope=$t
  case "$t" in .worktrees/*) scope=".worktrees/$(printf '%s' "$t" | cut -d/ -f2)" ;; esac
  if local_busy "$repo/$scope"; then printf 'skip:  %s (a process uses %s)\n' "$t" "$scope"; continue; fi
  if [ $execute -eq 1 ]; then { rm -rf "$t" && printf 'removed: %s\n' "$t"; } || { printf 'failed: %s\n' "$t"; failed=1; }
  else printf 'would: rm -rf %s (%s)\n' "$t" "$(du -sh "$t" | cut -f1)"; fi
done

# 2. wp1 WSL: t13a clones (checkouts and their tmp/, never the logs). The check and the removal run in one remote
# script (no window between them); a clone is busy when any process has its cwd or a command-line path inside it.
# The cwd check sees only the WSL user's own processes (every t13a run is that user's); others count by command line.
printf '\n== 2. wp1 WSL t13a clones\n'
clone_script='
mode=$1; d=$HOME/code/$2
[ -d "$d" ] || { echo absent; exit 0; }
ps -eo args >/dev/null 2>&1 || { echo unknown; exit 0; }
ps -eo args | grep -v "^grep" | grep -qF "$d/" && { echo busy; exit 0; }
for p in /proc/[0-9]*; do
  cwd=$(readlink "$p/cwd" 2>/dev/null) || continue
  case "$cwd/" in "$d"/*) echo busy; exit 0 ;; esac
done
size=$(du -sh "$d" | cut -f1)
if [ "$mode" = execute ]; then rm -rf "$d" && echo "removed $size" || echo "rmfailed"; else echo "idle $size"; fi
'
mode=dry; [ $execute -eq 0 ] || mode=execute
for c in t13a-53cd51036-g1 t13a-53cd51036-g2 t13a-53cd51036-g3 t13a-53cd51036-g4 t13a-53cd51036-rest \
         t13a-142c9c0628-b t13a-142c9c0628-g1 t13a-142c9c0628-g2 t13a-142c9c0628-g3 t13a-142c9c0628-g4 \
         t13a-e810b53ab1-cA t13a-e810b53ab1-cB t13a-e810b53ab1-cC; do
  state=$(printf '%s' "$clone_script" | ssh -o BatchMode=yes wp1 "wsl -d Debian -- bash -s -- $mode $c" 2>/dev/null | tr -d '\r' | tail -1) || state=""
  case "$state" in
    absent) printf 'skip:  wp1:~/code/%s (absent)\n' "$c" ;;
    busy) printf 'skip:  wp1:~/code/%s (a process runs in it)\n' "$c" ;;
    "idle "*) printf 'would: remove wp1:~/code/%s (%s)\n' "$c" "${state#idle }" ;;
    "removed "*) printf 'removed: wp1:~/code/%s (%s)\n' "$c" "${state#removed }" ;;
    rmfailed) printf 'failed: wp1:~/code/%s\n' "$c"; failed=1 ;;
    *) printf 'skip:  wp1:~/code/%s (no clear answer from wp1: "%s")\n' "$c" "$state"; [ $execute -eq 0 ] || failed=1 ;;
  esac
done

# 3. wp1 archived logs and traces (--archived-logs): the dangling-to-be symlinks in ~/code, then their targets on C:
printf '\n== 3. wp1 archived t13a logs\n'
archive_script='
find "$HOME/code" -maxdepth 4 -type l -lname "/mnt/c/home/code/t13a/archive/*" -delete
rm -rf /mnt/c/home/code/t13a/archive && echo removed || echo rmfailed
'
if [ $logs -eq 0 ]; then
  printf 'skip:  wp1 C:\\home\\code\\t13a\\archive (pass --archived-logs to include it)\n'
elif [ $execute -eq 1 ]; then
  state=$(printf '%s' "$archive_script" | ssh -o BatchMode=yes wp1 "wsl -d Debian -- bash -s" 2>/dev/null | tr -d '\r' | tail -1) || state=""
  if [ "$state" = removed ]; then printf 'removed: wp1 archive and its links in ~/code\n'
  else printf 'failed: wp1 archive ("%s")\n' "$state"; failed=1; fi
else
  printf 'would: remove the t13a-logs links in wp1 ~/code that point into the archive, then C:\\home\\code\\t13a\\archive\n'
fi

printf '\nleft in tmp/: %s entries\n' "$(ls tmp | wc -l | tr -d ' ')"
exit $failed
