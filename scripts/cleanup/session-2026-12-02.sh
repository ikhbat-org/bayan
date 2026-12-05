#!/usr/bin/env bash
# what: removes what the 2026-12-02/04 unattended session (027 T15-T23, 025 wave 2, 029 T3-T4, review fixes) left behind.
#   1. worktrees and branches merged into dev (feat/027-*, feat/025-bench-wave2, feat/029-t3-t4, fix/review-2026-12-0*,
#      chore/dev-regen-*, chore/worker-*): runs scripts/cleanup/merged-worktree-backlog.sh with the same flags; it
#      computes its targets at run time.
#   2. scratch in the main checkout's tmp/: tmp/review-1203, tmp/rv-io-1204, tmp/review-1204/refute (the refuter's
#      `bayan new` projects), tmp/w020/cc-*; and /tmp/p025w2-r2 (a wave-2 rerun copy made outside the repo).
#   3. wp1 Debian WSL: ~/bayan-t13-560d9708b, ~/exe-path-dbg, ~/rt-54bee9c83. A clone with changes to tracked files,
#      or one a running process names in its command line, is refused.
#   4. wp1 Windows: git bundles (*.bundle) in C:/home/code/extrode.com/bayan/tmp/, listed, removed only with the flag.
# Kept on purpose: tmp/review-1204 logs and scripts other than refute/, tmp/p027, tmp/p025w2 (the progress log cites them).
# usage: bash scripts/cleanup/session-2026-12-02.sh [--execute|-e] [--delete-worktree-scratch] [--delete-wp1-files]
#   Dry run by default. --execute acts on sections 1 and 2; sections 3 and 4 also need --delete-wp1-files.
set -euo pipefail

execute=0; wp1=0; pass=()
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1; pass+=("$a") ;;
    --delete-worktree-scratch) pass+=("$a") ;;
    --delete-wp1-files) wp1=1 ;;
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

# 2. tmp/ scratch
for p in "$top/tmp/review-1203" "$top/tmp/rv-io-1204" "$top/tmp/review-1204/refute" "$top"/tmp/w020/cc-* /tmp/p025w2-r2; do
  [ -e "$p" ] || { printf 'skip:  %s gone\n' "$p"; continue; }
  case "$p" in
    "$top"/*)
      if git -C "$top" ls-files --error-unmatch -- "${p#"$top"/}" >/dev/null 2>&1; then
        printf 'refuse: %s is tracked by git. Propose it as a commit instead. Left alone.\n' "$p"; failed=1; continue
      fi ;;
  esac
  if [ $execute = 1 ]; then rm -rf -- "$p"; printf 'removed %s\n' "$p"
  else printf 'would remove %s (%s)\n' "$p" "$(du -sh "$p" | cut -f1)"; fi
done

# 3. wp1 WSL scratch dirs
act=0; [ $execute = 1 ] && [ $wp1 = 1 ] && act=1
ssh wp1 "wsl -d Debian -- bash -s -- $act" <<'EOF' 2>&1 | grep -v -E 'post-quantum|store now|pq.html' || failed=1
set -u
act=$1
for d in "$HOME/bayan-t13-560d9708b" "$HOME/exe-path-dbg" "$HOME/rt-54bee9c83"; do
  [ -d "$d" ] || { echo "skip:  $d gone"; continue; }
  if pgrep -f -- "$d/" >/dev/null; then echo "keep:  $d (a process still runs from it)"; continue; fi
  if [ -d "$d/.git" ] && [ -n "$(git -C "$d" status --porcelain --untracked-files=no 2>/dev/null)" ]; then
    echo "keep:  $d (tracked files changed; compare by hand)"; continue
  fi
  if [ "$act" = 1 ]; then rm -rf -- "$d"; echo "removed $d"
  else echo "would remove $d ($(du -sh "$d" 2>/dev/null | cut -f1); needs --execute --delete-wp1-files)"; fi
done
df -h "$HOME" | tail -1
EOF

# 4. wp1 Windows bundles
if [ $act = 1 ]; then
  ssh wp1 'Get-ChildItem C:/home/code/extrode.com/bayan/tmp -Filter *.bundle -File | ForEach-Object { Remove-Item -LiteralPath $_.FullName; "removed " + $_.FullName }' || failed=1
else
  ssh wp1 'Get-ChildItem C:/home/code/extrode.com/bayan/tmp -Filter *.bundle -File | ForEach-Object { "would remove " + $_.FullName + " (" + [math]::Round($_.Length / 1MB) + " MB; needs --execute --delete-wp1-files)" }' || failed=1
fi

if [ $failed = 1 ]; then exit 1; fi
exit 0
