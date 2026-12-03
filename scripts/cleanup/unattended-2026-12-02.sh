#!/usr/bin/env bash
# what: removes what the 2026-12-02 unattended session (028 review fixes and dev merge, 020 declare-inputs rerun) left behind.
#   1. worktrees and branches merged into dev (feat/028-units, fix/020-declare-inputs once merged): runs
#      scripts/cleanup/merged-worktree-backlog.sh with the same flags; it computes its targets at run time.
#   2. scratch in the main checkout's tmp/: tmp/parked (worker out/ dirs moved aside so `land` would run) and
#      tmp/landed-worker-t028-* (landed 028 worker tmp/ copies; the gate logs inside were read).
#   3. wp1 Debian WSL: the 020 T13 rerun clones ~/bayan-t13-d7aacc761, ~/bayan-t13-40e0a8627,
#      ~/bayan-t13-store-40e0a8627, ~/bayan-t13-79e7a1fa4 and ~/bayan-t13-store-79e7a1fa4 (the golden trace in the
#      40e0a8627 clone was 14 GB, the scripts trace in 79e7a1fa4 9.9 GB, on 2026-12-02). A clone with changes to
#      tracked files, or one a running process names in its command line, is refused.
# Kept on purpose: tmp/w020, tmp/w028 (criteria, dispatch scripts and logs the progress log cites).
# usage: bash scripts/cleanup/unattended-2026-12-02.sh [--execute|-e] [--delete-worktree-scratch] [--delete-wp1-clones]
#   Dry run by default. --execute acts on sections 1 and 2; section 3 also needs --delete-wp1-clones.
set -euo pipefail

execute=0; wp1=0; pass=()
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1; pass+=("$a") ;;
    --delete-worktree-scratch) pass+=("$a") ;;
    --delete-wp1-clones) wp1=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done
if [ "$(git branch --show-current)" != "dev" ]; then
  printf 'refuse: run from a checkout on dev (here: %s).\n' "$(git branch --show-current)"; exit 1
fi
failed=0
top=$(git rev-parse --path-format=absolute --git-common-dir); top=${top%/.git}

# 1. merged worktrees and branches
bash "$(dirname "${BASH_SOURCE[0]}")/merged-worktree-backlog.sh" ${pass[@]+"${pass[@]}"} || failed=1

# 2. main checkout tmp/ scratch
for p in "$top/tmp/parked" "$top"/tmp/landed-worker-t028-*; do
  [ -e "$p" ] || { printf 'skip:  %s gone\n' "$p"; continue; }
  if [ $execute = 1 ]; then rm -rf -- "$p"; printf 'removed %s\n' "$p"
  else printf 'would remove %s (%s)\n' "$p" "$(du -sh "$p" | cut -f1)"; fi
done

# 3. wp1 clones of the 020 T13 rerun
act=0; [ $execute = 1 ] && [ $wp1 = 1 ] && act=1
ssh wp1 "wsl -d Debian -- bash -s -- $act" <<'EOF' 2>&1 | grep -v -E 'post-quantum|store now|pq.html' || failed=1
set -u
act=$1
for d in "$HOME/bayan-t13-d7aacc761" "$HOME/bayan-t13-40e0a8627" "$HOME/bayan-t13-store-40e0a8627" \
  "$HOME/bayan-t13-79e7a1fa4" "$HOME/bayan-t13-store-79e7a1fa4"; do
  [ -d "$d" ] || { echo "skip:  $d gone"; continue; }
  if pgrep -f -- "$d/" >/dev/null; then echo "keep:  $d (a process still runs from it)"; continue; fi
  if [ -d "$d/.git" ] && [ -n "$(git -C "$d" status --porcelain --untracked-files=no 2>/dev/null)" ]; then
    echo "keep:  $d (tracked files changed; compare by hand)"; continue
  fi
  if [ "$act" = 1 ]; then rm -rf -- "$d"; echo "removed $d"
  else echo "would remove $d ($(du -sh "$d" 2>/dev/null | cut -f1); needs --execute --delete-wp1-clones)"; fi
done
df -h "$HOME" | tail -1
EOF

if [ $failed = 1 ]; then exit 1; fi
exit 0
