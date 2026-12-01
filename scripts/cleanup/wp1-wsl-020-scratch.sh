#!/usr/bin/env bash
# what: frees wp1's Debian WSL disk (99% full on 2026-12-01, which failed T13a's recording) of the spec 020 scratch the
#       T1 and T13 runs left in the WSL home: the T1 measurement clones, the first T13 clone and its store, and the
#       recorder scratch (tmp/result-record) of the d7aacc761 clone, whose record logs are kept. Written 2026-12-01.
# usage: bash scripts/cleanup/wp1-wsl-020-scratch.sh [--execute] [--delete-traces]   (dry run by default; run from a checkout on dev)
#        --delete-traces adds section 3, the kept T13a traces: leave it off until T13a has calibrated from them.
#        Section 4 (added 2026-12-01, when the disk hit 7 MB free and voided a fan-out shard): older leftovers, the
#        2026-11-20..22 run checkouts ~/bayan-runs/<sha8> and their zig cache ~/bayan-runs/zig-global (16 GB, nothing
#        uses it now), and the T12, hf0003 and t5verify2 clones. Kept: ~/bayan-warm (fan-out), ~/bayan-wsl, d7aacc761.
# Leaves alone everything else in the WSL home (other projects, the actions runners, ~/bayan-hardening-*).
set -euo pipefail
execute=0; traces=0
for a in "$@"; do
  case "$a" in (--execute|-e) execute=1 ;; (--delete-traces) traces=1 ;; (*) echo "usage: $0 [--execute] [--delete-traces]" >&2; exit 2 ;; esac
done
branch=$(git rev-parse --abbrev-ref HEAD)
[ "$branch" = dev ] || { echo "refuse: run from a checkout on dev (here: $branch)." >&2; exit 2; }

# Each target is checked on wp1 at run time: absent is a skip; a clone with changes to tracked files is refused.
ssh wp1 "wsl -d Debian -- bash -s -- $execute $traces" <<'EOF' 2>&1 | grep -v -E 'post-quantum|store now|pq.html'
set -u
execute=$1; traces=$2; failed=0
echo "== 1. clones (T1 2026-11-29, first T13 pass)"
for d in "$HOME"/bayan-t1-* "$HOME/bayan-t13-925013582"; do
  [ -d "$d" ] || { echo "skip:  $d gone"; continue; }
  if [ -n "$(git -C "$d" status --porcelain --untracked-files=no 2>/dev/null)" ]; then
    echo "refuse: $d has changes to tracked files; left alone"; failed=1; continue
  fi
  if [ "$execute" = 1 ]; then rm -rf -- "$d"; echo "removed $d"; else echo "would remove $d ($(du -sh "$d" | cut -f1))"; fi
done
echo "== 2. stores of those passes"
for d in "$HOME/bayan-t13-store-925013582"; do
  [ -d "$d" ] || { echo "skip:  $d gone"; continue; }
  if [ "$execute" = 1 ]; then rm -rf -- "$d"; echo "removed $d"; else echo "would remove $d ($(du -sh "$d" | cut -f1))"; fi
done
echo "== 3. recorder scratch of the d7aacc761 clone (its tmp-record-*.log files stay)"
d="$HOME/bayan-t13-d7aacc761/tmp/result-record"
if [ "$traces" != 1 ]; then echo "kept:  $d (pass --delete-traces once T13a is calibrated)"
elif [ ! -d "$d" ]; then echo "skip:  $d gone"
elif pgrep -f 'result-record.byn' >/dev/null; then echo "refuse: a recording is running; left alone"; failed=1
elif [ "$execute" = 1 ]; then rm -rf -- "$d"; echo "removed $d"
else echo "would remove $d ($(du -sh "$d" | cut -f1))"; fi
echo "== 4. older leftovers (run checkouts 2026-11-20..22, T12/hf0003/t5verify2 clones)"
for d in "$HOME"/bayan-runs/[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f] "$HOME"/bayan-t12-* "$HOME"/bayan-hf0003-* "$HOME"/bayan-t5verify2-*; do
  [ -d "$d" ] || { echo "skip:  $d gone"; continue; }
  if [ -n "$(git -C "$d" status --porcelain --untracked-files=no 2>/dev/null)" ]; then
    echo "refuse: $d has changes to tracked files; left alone"; failed=1; continue
  fi
  # test fixtures (an unreadable-directory case) leave mode-000 dirs that rm -rf cannot enter
  if [ "$execute" = 1 ]; then chmod -R u+rwx -- "$d" 2>/dev/null; rm -rf -- "$d"; echo "removed $d"
  else echo "would remove $d ($(du -sh "$d" 2>/dev/null | cut -f1))"; fi
done
d="$HOME/bayan-runs/zig-global"
if [ ! -d "$d" ]; then echo "skip:  $d gone"
elif [ "$execute" = 1 ]; then rm -rf -- "$d"; echo "removed $d"
else echo "would remove $d ($(du -sh "$d" | cut -f1))"; fi
echo "== remaining"
df -h "$HOME" | tail -1
ls -d "$HOME"/bayan-t1-* "$HOME"/bayan-t13-* "$HOME"/bayan-t12-* "$HOME"/bayan-runs/* 2>/dev/null || true
exit $failed
EOF
