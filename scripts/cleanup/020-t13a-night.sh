#!/usr/bin/env bash
# what: frees what the 2026-12-04/05 night's spec 020 T13a traced pass left behind once T13a is ticked: the per-chain
#       clones on wp1's Debian WSL (~/code/t13a-<sha>-c<X>) and on the bayan-test01 VM (bt's ~/code/t13a-<sha>-cV and the
#       ~/t13a bundle dir), the ship dir ~/t13a-ship on ghosthive, and the stopped local writer worktree
#       .worktrees/worker-020-t16 (a dispatch from the wrong base; its branch is deleted with git branch -d only, so an
#       unmerged branch stays and is reported). Kept: every ~/code/t13a-logs-* directory (record logs and traces).
#       Written 2026-12-05.
# usage: bash scripts/cleanup/020-t13a-night.sh [--execute]   (dry run by default; run from a checkout on dev)
set -euo pipefail
execute=0
for a in "$@"; do
  case "$a" in (--execute|-e) execute=1 ;; (*) echo "usage: $0 [--execute]" >&2; exit 2 ;; esac
done
branch=$(git rev-parse --abbrev-ref HEAD)
[ "$branch" = dev ] || { echo "refuse: run from a checkout on dev (here: $branch)." >&2; exit 2; }
root=$(cd "$(git rev-parse --git-common-dir)/.." && pwd)   # the main checkout, which holds .worktrees/
failed=0

echo "== 1. local writer worktree worker-020-t16"
wt="$root/.worktrees/worker-020-t16"
if [ ! -d "$wt" ]; then echo "skip:  $wt gone"
elif [ -n "$(git -C "$wt" status --porcelain 2>/dev/null)" ]; then echo "refuse: $wt has changes; left alone"; failed=1
elif [ "$execute" = 1 ]; then
  git -C "$root" worktree remove "$wt" && echo "removed $wt"
  git -C "$root" branch -d chore/worker-020-t16 2>&1 || echo "kept:  chore/worker-020-t16 (not merged; git branch -d refused)"
else echo "would remove worktree $wt and git branch -d chore/worker-020-t16"; fi

# remote body, read by bash -s: $1 execute (the t13a-logs-* dirs never match the clone glob)
body='set -u
execute=$1; failed=0
if pgrep -f "^bash .*t13a-(remote2|vm)\.sh" >/dev/null; then echo "refuse: a T13a chain is running; nothing removed"; exit 1; fi
for d in "$HOME"/code/t13a-[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]-c*; do
  [ -d "$d" ] || { echo "skip:  no clones"; continue; }
  if [ -n "$(git -C "$d" status --porcelain --untracked-files=no 2>/dev/null)" ]; then echo "refuse: $d has changes to tracked files; left alone"; failed=1; continue; fi
  if [ "$execute" = 1 ]; then chmod -R u+rwx -- "$d" 2>/dev/null; rm -rf -- "$d"; echo "removed $d"
  else echo "would remove $d ($(du -sh "$d" 2>/dev/null | cut -f1))"; fi
done
d="$HOME/t13a"
# only the VM keeps a ~/t13a bundle dir (the wp1 one lives under /mnt/c and is kept)
if [ "$HOME" = /home/bt ] && [ -d "$d" ]; then
  if [ "$execute" = 1 ]; then rm -rf -- "$d"; echo "removed $d"; else echo "would remove $d"; fi
fi
df -h "$HOME" | tail -1
exit $failed'

echo "== 2. wp1 WSL clones"
printf %s "$body" | ssh wp1 "wsl -d Debian -- bash -s -- $execute" 2>&1 | grep -v -E 'post-quantum|store now|pq.html' || failed=1

echo "== 3. bayan-test01 clones and ~/t13a"
printf %s "$body" | ssh ghosthive "incus exec bayan-test01 -- su - bt -c 'bash -s -- $execute'" || failed=1

echo "== 4. ghosthive ~/t13a-ship"
if [ "$execute" = 1 ]; then ssh ghosthive 'rm -rf -- "$HOME/t13a-ship" && echo "removed ~/t13a-ship"' || failed=1
else ssh ghosthive 'if [ -d "$HOME/t13a-ship" ]; then echo "would remove ~/t13a-ship ($(du -sh "$HOME/t13a-ship" | cut -f1))"; else echo "skip:  ~/t13a-ship gone"; fi' || failed=1; fi
exit $failed
