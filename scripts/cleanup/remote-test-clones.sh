#!/usr/bin/env bash
# what: delete test clones on an offload host (wp1's Debian WSL, /home/sy/code/<name>) once their runs are done.
#       Written 2026-12-06 (owner: delete old test copies without asking once verified unneeded; run it at the end of
#       every remote run after its result is recorded). A clone is deleted only when all hold, checked at run time:
#         - its name matches one of the --match globs (test-clone prefixes, never the main checkout);
#         - it is not named by --keep;
#         - it is not a symlink, and not a git worktree of a repo or a tracked path (it holds its own .git directory,
#           or none) and its repo has no linked worktrees;
#         - no process has its cwd inside it;
#         - it holds no file the running user cannot read (test -r) and no directory it cannot enter (test -r and -x),
#           and find over it finishes without an error;
#         - no path in it has a modify or a status-change time (mtime or ctime) in the last --idle-hours (default 2,
#           0 to 9999 whole hours); an error in this test keeps the clone.
# usage: bash scripts/cleanup/remote-test-clones.sh --match 'byn3004-*' [--match ...] [--keep NAME ...]
#        [--idle-hours N] [--host wp1|local] [--root DIR] [--execute]
#        Dry run by default; --execute deletes. --host local runs on this machine (tests use it with --root).
#        Exit 2 on a refused argument or root, 1 when a delete failed. --root is resolved (cd, pwd -P) before use.
#        Test-only environment: RTC_PROC_ROOT (default /proc) is where process cwds are read;
#        RTC_IGNORE_CTIME=1 drops the ctime half of the idle test (a fixture cannot back-date ctime).
set -euo pipefail
usage() { echo "usage: $0 --match GLOB [--match GLOB] [--keep NAME] [--idle-hours N] [--host H|local] [--root DIR] [--execute]" >&2; exit 2; }
execute=0; idle=2; host=wp1; root=/home/sy/code; matches=(); keeps=()
while [ $# -gt 0 ]; do
  case "$1" in
    (--execute|-e) execute=1; shift; continue ;;
    (--match|--keep|--idle-hours|--host|--root) [ $# -ge 2 ] || usage ;;
    (*) usage ;;
  esac
  case "$1" in
    (--match) matches+=("$2") ;;
    (--keep) keeps+=("$2") ;;
    (--idle-hours) idle=$2 ;;
    (--host) host=$2 ;;
    (--root) root=$2 ;;
  esac
  shift 2
done
[ ${#matches[@]} -gt 0 ] || { echo "refuse: give at least one --match glob" >&2; exit 2; }
case "$idle" in (0|[1-9]|[1-9][0-9]|[1-9][0-9][0-9]|[1-9][0-9][0-9][0-9]) ;; (*) echo "refuse: --idle-hours takes a whole number from 0 to 9999" >&2; exit 2 ;; esac
for g in "${matches[@]}" "${keeps[@]+"${keeps[@]}"}"; do
  case "$g" in (''|*[[:space:]/\'\"]*) echo "refuse: '$g' must not be empty or contain whitespace, / or a quote" >&2; exit 2 ;; esac
done
for g in "${matches[@]}"; do
  case "$g" in ([A-Za-z0-9._-][A-Za-z0-9._-]*) ;; (*) echo "refuse: --match '$g' must start with 2 literal characters (A-Za-z0-9._-)" >&2; exit 2 ;; esac
done

body=$(cat <<'EOF'
set -u
root=$(cd "$root" 2>/dev/null && pwd -P) || { echo "refuse: --root is not a directory"; exit 2; }
base=${root%/}
freed=0; n=0; rc=0
for d in "$base"/*/; do
  d=${d%/}
  [ -d "$d" ] || continue
  name=${d##*/}
  hit=0
  for g in "${matches[@]}"; do [[ "$name" == $g ]] && hit=1; done
  [ $hit = 1 ] || continue
  if [ -L "$d" ]; then echo "keep:  $name (a symlink)"; continue; fi
  for k in "${keeps[@]+"${keeps[@]}"}"; do [ "$name" = "$k" ] && { echo "keep:  $name (--keep)"; continue 2; }; done
  if [ -f "$d/.git" ]; then echo "keep:  $name (a worktree of another repo)"; continue; fi
  if [ -d "$d/.git/worktrees" ] && [ -n "$(ls -A "$d/.git/worktrees" 2>/dev/null)" ]; then echo "keep:  $name (has linked worktrees)"; continue; fi
  for c in "$proc"/[0-9]*/cwd; do
    t=$(readlink "$c" 2>/dev/null) || continue
    case "$t" in ("$d"|"$d"/*) echo "keep:  $name (a process runs in it)"; continue 2 ;; esac
  done
  bad=$(find "$d" ! -type l \( ! -exec test -r {} \; -o \( -type d ! -exec test -x {} \; \) \) -print -quit 2>/dev/null) || bad=error
  if [ -n "$bad" ]; then echo "keep:  $name (unreadable, check by hand)"; continue; fi
  if [ "$idle" -gt 0 ]; then
    w=$((idle * 60)); tests=(-mmin -$w)
    [ -n "$ignore_ctime" ] || tests=(-mmin -$w -o -cmin -$w)
    if ! recent=$(find "$d" \( "${tests[@]}" \) -print -quit 2>/dev/null); then echo "keep:  $name (could not check recency)"; continue; fi
    if [ -n "$recent" ]; then echo "keep:  $name (changed in the last ${idle} h)"; continue; fi
  fi
  kb=$(du -sk "$d" | cut -f1)
  if [ "$execute" = 1 ]; then
    if rm -rf -- "$d"; then echo "deleted: $name $((kb / 1024)) MB"; freed=$((freed + kb)); n=$((n + 1)); else echo "failed: $name"; rc=1; fi
  else
    echo "would delete: $name $((kb / 1024)) MB"; freed=$((freed + kb)); n=$((n + 1))
  fi
done
echo "total: $n clones, $((freed / 1024)) MB"
df -h "$root" | tail -1
exit $rc
EOF
)

# user values reach the shell that runs the script only as %q-quoted assignments, never in a command string
script=$(printf 'execute=%q; idle=%q; root=%q; proc=%q; ignore_ctime=%q\nmatches=(' "$execute" "$idle" "$root" "${RTC_PROC_ROOT:-/proc}" "${RTC_IGNORE_CTIME:-}")
for g in "${matches[@]}"; do script="$script $(printf '%q' "$g")"; done
script="$script )"$'\n''keeps=('
for g in "${keeps[@]+"${keeps[@]}"}"; do script="$script $(printf '%q' "$g")"; done
script="$script )"$'\n'"$body"

if [ "$host" = local ]; then
  bash -c "$script"
else
  rc=0
  out=$(printf '%s\n' "$script" | ssh "$host" "wsl -d Debian -- bash -s" 2>&1) || rc=$?
  printf '%s\n' "$out" | grep -v -E 'post-quantum|store now|pq.html' || true
  exit $rc
fi
