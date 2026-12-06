#!/usr/bin/env bash
# what: delete test clones on an offload host (wp1's Debian WSL, /home/sy/code/<name>) once their runs are done.
#       Written 2026-12-06 (owner: delete old test copies without asking once verified unneeded; run it at the end of
#       every remote run after its result is recorded). A clone is deleted only when all hold, checked at run time:
#         - its name matches one of the --match globs (test-clone prefixes, never the main checkout);
#         - it is not named by --keep;
#         - it is not a git worktree of a repo or a tracked path (it holds its own .git directory, or none);
#         - no process has its cwd inside it;
#         - nothing in it changed in the last --idle-hours (default 2).
# usage: bash scripts/cleanup/remote-test-clones.sh --match 'byn3004-*' [--match ...] [--keep NAME ...]
#        [--idle-hours N] [--host wp1|local] [--root DIR] [--execute]
#        Dry run by default; --execute deletes. --host local runs on this machine (tests use it with --root).
set -euo pipefail
execute=0; idle=2; host=wp1; root=/home/sy/code; matches=(); keeps=()
while [ $# -gt 0 ]; do
  case "$1" in
    (--execute|-e) execute=1 ;;
    (--match) shift; matches+=("$1") ;;
    (--keep) shift; keeps+=("$1") ;;
    (--idle-hours) shift; idle=$1 ;;
    (--host) shift; host=$1 ;;
    (--root) shift; root=$1 ;;
    (*) echo "usage: $0 --match GLOB [--match GLOB] [--keep NAME] [--idle-hours N] [--host H|local] [--root DIR] [--execute]" >&2; exit 2 ;;
  esac
  shift
done
[ ${#matches[@]} -gt 0 ] || { echo "refuse: give at least one --match glob" >&2; exit 2; }
case "$idle" in (''|*[!0-9]*) echo "refuse: --idle-hours takes a whole number" >&2; exit 2 ;; esac
for g in "${matches[@]}"; do
  case "$g" in (''|'*'|*/*) echo "refuse: --match '$g' would reach past test clones" >&2; exit 2 ;; esac
done

body=$(cat <<'EOF'
set -u
execute=$1; idle=$2; root=$3; read -r -a matches <<< "$4"; keeps=(); read -r -a keeps <<< "${5:-}"
freed=0; n=0
for d in "$root"/*/; do
  [ -d "$d" ] || continue
  name=$(basename "$d")
  hit=0
  for g in "${matches[@]}"; do [[ "$name" == $g ]] && hit=1; done
  [ $hit = 1 ] || continue
  for k in "${keeps[@]+"${keeps[@]}"}"; do [ "$name" = "$k" ] && { echo "keep:  $name (--keep)"; continue 2; }; done
  if [ -f "$d.git" ]; then echo "keep:  $name (a worktree of another repo)"; continue; fi
  if ls -l /proc/[0-9]*/cwd 2>/dev/null | grep -q -F -- "-> ${d%/}"; then echo "keep:  $name (a process runs in it)"; continue; fi
  if [ "$idle" -gt 0 ] && [ -n "$(find "$d" -mmin -$((idle * 60)) -print -quit 2>/dev/null)" ]; then echo "keep:  $name (changed in the last ${idle} h)"; continue; fi
  kb=$(du -sk "$d" | cut -f1)
  if [ "$execute" = 1 ]; then
    rm -rf -- "$d" && { echo "deleted: $name $((kb / 1024)) MB"; freed=$((freed + kb)); n=$((n + 1)); }
  else
    echo "would delete: $name $((kb / 1024)) MB"; freed=$((freed + kb)); n=$((n + 1))
  fi
done
echo "total: $n clones, $((freed / 1024)) MB"
df -h "$root" | tail -1
EOF
)

if [ "$host" = local ]; then
  bash -c "$body" prune "$execute" "$idle" "$root" "${matches[*]}" "${keeps[*]:-}"
else
  printf '%s\n' "$body" | ssh "$host" "wsl -d Debian -- bash -s -- $execute $idle '$root' '${matches[*]}' '${keeps[*]:-}'" 2>&1 \
    | grep -v -E 'post-quantum|store now|pq.html'
fi
