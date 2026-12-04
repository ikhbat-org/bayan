#!/usr/bin/env bash
# what: frees what the 2026-12-04/05 night's spec 020 T13a traced pass left behind once T13a is ticked: the per-chain
#       clones on wp1's Debian WSL (~/code/t13a-<sha>-c<X>) and on the bayan-test01 VM (bt's ~/code/t13a-<sha>-cV and the
#       ~/t13a bundle dir), the ship dir ~/t13a-ship on ghosthive, and the stopped local writer worktree
#       .worktrees/worker-020-t16 (a dispatch from the wrong base; its branch is deleted with git branch -d only, so an
#       unmerged branch stays and is reported). Kept: every ~/code/t13a-logs-* directory (record logs and traces).
#       Written 2026-12-05.
# usage: bash scripts/cleanup/020-t13a-night.sh [--execute]   (dry run by default; run from a checkout on dev)
#        Exit 0 only when every target was removed (or would be) or was already gone; 1 when anything was refused,
#        unreachable or failed to go.
set -euo pipefail
execute=0
for a in "$@"; do
  case "$a" in (--execute|-e) execute=1 ;; (*) echo "usage: $0 [--execute]" >&2; exit 2 ;; esac
done
branch=$(git rev-parse --abbrev-ref HEAD)
[ "$branch" = dev ] || { echo "refuse: run from a checkout on dev (here: $branch)." >&2; exit 2; }
root=$(cd "$(git rev-parse --git-common-dir)/.." && pwd)   # the main checkout, which holds .worktrees/
ssh_opts=(-o BatchMode=yes -o ConnectTimeout=15)
failed=0

echo "== 1. local writer worktree worker-020-t16"
wt="$root/.worktrees/worker-020-t16"
if [ ! -d "$wt" ]; then echo "skip:  $wt gone"
elif ! st=$(git -C "$wt" status --porcelain 2>/dev/null); then echo "refuse: git status failed in $wt"; failed=1
elif [ -n "$st" ]; then echo "refuse: $wt has changes; left alone"; failed=1
elif [ "$execute" = 1 ]; then
  if git -C "$root" worktree remove "$wt"; then
    echo "removed $wt"
    if out=$(git -C "$root" branch -d chore/worker-020-t16 2>&1); then echo "$out"; else echo "kept:  chore/worker-020-t16 ($out)"; fi
  else echo "failed: git worktree remove $wt; branch kept"; failed=1; fi
else echo "would remove worktree $wt and git branch -d chore/worker-020-t16"; fi

# remote body, read by bash -s: $1 execute. Clones are ~/code/t13a-<sha>-c<X>; the t13a-logs-* dirs are skipped by name.
body='set -u
execute=$1; failed=0
command -v pgrep >/dev/null || { echo "refuse: no pgrep here, cannot tell whether a chain runs"; exit 1; }
if pgrep -f "t13a-(remote2|vm)\.sh" >/dev/null; then echo "refuse: a T13a chain is running; nothing removed"; exit 1; fi
found=0
for d in "$HOME"/code/t13a-*-c*; do
  [ -d "$d" ] || continue
  case "${d##*/}" in (t13a-logs-*) continue ;; esac
  found=1
  [ ! -L "$d" ] && [ -e "$d/.git" ] && [ "$(cd "$d" && git rev-parse --show-toplevel 2>/dev/null)" = "$(cd "$d" && pwd -P)" ] || { echo "refuse: $d is not a git clone; left alone"; failed=1; continue; }
  if ! st=$(git -C "$d" status --porcelain --untracked-files=no 2>/dev/null); then echo "refuse: git status failed in $d"; failed=1; continue; fi
  if [ -n "$st" ]; then echo "refuse: $d has changes to tracked files; left alone"; failed=1; continue; fi
  if [ "$execute" = 1 ]; then
    chmod -R u+rwx -- "$d" 2>/dev/null; rm -rf -- "$d" 2>/dev/null
    if [ -e "$d" ]; then echo "failed: $d still there"; failed=1; else echo "removed $d"; fi
  else echo "would remove $d ($(du -sh "$d" 2>/dev/null | cut -f1))"; fi
done
[ "$found" = 1 ] || echo "skip:  no clones in ~/code"
# only the VM keeps a ~/t13a bundle dir (the wp1 one lives under /mnt/c and is kept)
d="$HOME/t13a"
if [ "$HOME" = /home/bt ] && [ -d "$d" ]; then
  if [ "$execute" = 1 ]; then
    rm -rf -- "$d" 2>/dev/null
    if [ -e "$d" ]; then echo "failed: $d still there"; failed=1; else echo "removed $d"; fi
  else echo "would remove $d"; fi
fi
df -h "$HOME" | tail -1
exit $failed'

echo "== 2. wp1 WSL clones"
rc=0; printf %s "$body" | ssh "${ssh_opts[@]}" wp1 "wsl -d Debian -- bash -s -- $execute" 2> >(grep -v -E 'post-quantum|store now|pq.html' >&2) || rc=$?
[ "$rc" = 0 ] || { echo "(wp1 section exit $rc)"; failed=1; }

echo "== 3. bayan-test01 clones and ~/t13a"
vm=0; printf %s "$body" | ssh "${ssh_opts[@]}" ghosthive "incus exec bayan-test01 -- su - bt -c 'bash -s -- $execute'" || vm=$?
[ "$vm" = 0 ] || { echo "(bayan-test01 section exit $vm)"; failed=1; }

echo "== 4. ghosthive ~/t13a-ship"
if [ "$vm" != 0 ]; then echo "kept:  ~/t13a-ship (section 3 did not finish cleanly; a VM chain may still need it)"; failed=1
elif [ "$execute" = 1 ]; then
  ssh "${ssh_opts[@]}" ghosthive 'd="$HOME/t13a-ship"; if [ ! -d "$d" ]; then echo "skip:  ~/t13a-ship gone"; else rm -rf -- "$d"; if [ -e "$d" ]; then echo "failed: ~/t13a-ship still there"; exit 1; fi; echo "removed ~/t13a-ship"; fi' || failed=1
else
  ssh "${ssh_opts[@]}" ghosthive 'd="$HOME/t13a-ship"; if [ -d "$d" ]; then echo "would remove ~/t13a-ship ($(du -sh "$d" | cut -f1))"; else echo "skip:  ~/t13a-ship gone"; fi' || failed=1
fi
exit $failed
