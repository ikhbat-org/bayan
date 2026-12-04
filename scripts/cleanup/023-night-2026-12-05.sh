#!/usr/bin/env bash
# Cleanup after the 2026-12-05 night session (020 T13a confirming pass on wp1, 029 worker pool review fix): removes the
# local scratch those runs left in tmp/ and the wp1 WSL t13a clones under ~/code. Logs and traces stay: the 142c9c0628,
# 53cd51036 and e810b53ab1 run logs were moved to wp1 C:\home\code\t13a\archive (symlinked back from ~/code); removing
# that archive is a second flag. Merged worktrees are scripts/cleanup/merged-worktree-backlog.sh's job, not this one.
# Dry run by default. --execute / -e removes; --archived-logs also removes the wp1 archive (irreversible).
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

# 1. local scratch in the main checkout's tmp/ and the review fix worktree's tmp/
printf '== 1. local tmp/ scratch\n'
for t in tmp/audit-029 tmp/020/bounds-scratch tmp/scratch-rv029 tmp/scratch-B.out tmp/rv \
         .worktrees/review-fix-1205/tmp/rvt .worktrees/worker-rv029-fix/tmp .worktrees/worker-iflet-w1fix/tmp; do
  if [ ! -e "$t" ]; then printf 'skip:  %s (absent)\n' "$t"; continue; fi
  if git ls-files --error-unmatch "$t" >/dev/null 2>&1; then printf 'refuse: %s is tracked\n' "$t"; failed=1; continue; fi
  if [ $execute -eq 1 ]; then { rm -rf "$t" && printf 'removed: %s\n' "$t"; } || { printf 'failed: %s\n' "$t"; failed=1; }
  else printf 'would: rm -rf %s (%s)\n' "$t" "$(du -sh "$t" | cut -f1)"; fi
done

# 2. wp1 WSL: t13a clones (checkouts and their tmp/, never the logs), skipped while a process runs in one
printf '\n== 2. wp1 WSL t13a clones\n'
for c in t13a-53cd51036-g1 t13a-53cd51036-g2 t13a-53cd51036-g3 t13a-53cd51036-g4 t13a-53cd51036-rest \
         t13a-142c9c0628-b t13a-142c9c0628-g1 t13a-142c9c0628-g2 t13a-142c9c0628-g3 t13a-142c9c0628-g4 \
         t13a-e810b53ab1-cA t13a-e810b53ab1-cB t13a-e810b53ab1-cC; do
  state=$(ssh -o BatchMode=yes wp1 "wsl -d Debian -- bash -c 'if [ ! -d ~/code/$c ]; then echo absent; elif ps -eo args | grep -v grep | grep -q /code/$c/; then echo busy; else du -sh ~/code/$c | cut -f1; fi'" 2>/dev/null) \
    || { printf 'skip:  wp1:~/code/%s (wp1 unreachable)\n' "$c"; continue; }
  case "$state" in
    absent) printf 'skip:  wp1:~/code/%s (absent)\n' "$c"; continue ;;
    busy) printf 'skip:  wp1:~/code/%s (a process runs in it)\n' "$c"; continue ;;
  esac
  if [ $execute -eq 1 ]; then
    ssh -o BatchMode=yes wp1 "wsl -d Debian -- rm -rf /home/sy/code/$c" 2>/dev/null \
      && printf 'removed: wp1:~/code/%s\n' "$c" || { printf 'failed: wp1:~/code/%s\n' "$c"; failed=1; }
  else printf 'would: remove wp1:~/code/%s (%s)\n' "$c" "$state"; fi
done

# 3. wp1 archived logs and traces (--archived-logs): the symlinks in ~/code and their targets on C:
printf '\n== 3. wp1 archived t13a logs\n'
if [ $logs -eq 0 ]; then
  printf 'skip:  wp1 C:\\home\\code\\t13a\\archive (pass --archived-logs to include it)\n'
elif [ $execute -eq 1 ]; then
  ssh -o BatchMode=yes wp1 "wsl -d Debian -- bash -c 'rm -rf /mnt/c/home/code/t13a/archive && find ~/code -maxdepth 3 -xtype l -path \"*t13a-logs*\" -delete'" 2>/dev/null \
    && printf 'removed: wp1 archive and its dangling links\n' || { printf 'failed: wp1 archive\n'; failed=1; }
else
  printf 'would: remove wp1 C:\\home\\code\\t13a\\archive and the dangling t13a-logs links in ~/code\n'
fi

printf '\nleft in tmp/: %s entries\n' "$(ls tmp | wc -l | tr -d ' ')"
exit $failed
