#!/usr/bin/env bash
# what: delete test clones on an offload host (wp1's Debian WSL, /home/sy/code/<name>) once their runs are done.
#       Written 2026-12-06 (owner: delete old test copies without asking once verified unneeded; run it at the end of
#       every remote run after its result is recorded). A clone is deleted only when all hold, checked at run time:
#         - its name matches one of the --match globs (test-clone prefixes, never the main checkout);
#         - it is not named by --keep;
#         - it is not a symlink, and not a git worktree of a repo or a tracked path (it holds its own .git directory,
#           or none) and its repo has no linked worktrees;
#         - no process of the running user has its cwd, exe or an open fd link at or under it, and every such process
#           has a readable cwd (else "cannot read process N"; the user's own `(sd-pam)` session helper and
#           `systemd --user` manager are exempt).
#           Limit: pids of other users whose links cannot be read are
#           skipped (a non-root user cannot see them, nor Windows processes using \\wsl$ paths);
#         - no other repo under --root borrows its objects (objects/info/alternates), and no mount point is listed under
#           it in /proc/self/mountinfo (that mount check is tested with a fake table; a real mount needs root, untested);
#           every find uses -xdev;
#         - it holds no file the running user cannot read and no directory it cannot enter (GNU find -readable /
#           -executable, else one batched sh -c test), and find over it finishes without an error;
#         - no path in it has a modify or a status-change time (mtime or ctime) in the last --idle-hours (default 2,
#           0 to 9999 whole hours); an error in this test keeps the clone.
# usage: bash scripts/cleanup/remote-test-clones.sh --match 'byn3004-*' [--match ...] [--keep NAME ...]
#        [--idle-hours N] [--host wp1|wlt1|bayan-test01|local] [--root DIR] [--all-idle] [--execute]
#        --all-idle replaces --match: every clone under --root passes the name test except `warm` and the --keep names; it
#        needs an explicit --idle-hours of 24 or more, every other check applies unchanged.
#        Dry run by default; --execute deletes. --host local runs on this machine (tests use it with --root).
#        --host bayan-test01 (alias vm) runs as user bt inside that VM via scripts/hosts/lib.sh host_sh (ssh ghosthive incus exec) (default --root
#        /home/bt/code); the VM must be running, the caller starts and stops it.
#        Exit 2 on a refused argument or root, 1 when a delete failed. --root is resolved (cd, pwd -P) before use.
#        Deleting is rename to <name>.rtc-deleting, the process check again, then rm -rf; if busy it is renamed back.
#        A leftover *.rtc-deleting is reported ("note:") and is deleted only if it passes every check. The proc root must
#        hold a numeric pid entry, else exit 2.
#        Test-only environment, refused with any --host but local (exit 2): RTC_PROC_ROOT (default /proc, an existing
#        directory) is where processes are read; RTC_IGNORE_CTIME=1 drops the ctime half of the idle test (a fixture
#        cannot back-date ctime); RTC_NO_READABLE=1 forces the find fallback; RTC_MOUNTINFO is the mount table file.
#        Needs bash 3.2 or newer; local mode runs the body with "$BASH".
set -euo pipefail
usage() { echo "usage: $0 --match GLOB [--match GLOB] [--keep NAME] [--idle-hours N] [--host H|local] [--root DIR] [--execute]" >&2; exit 2; }
execute=0; allidle=0; idle=2; host=wp1; root=; matches=(); keeps=()
while [ $# -gt 0 ]; do
  case "$1" in
    (--execute|-e) execute=1; shift; continue ;;
    (--all-idle) allidle=1; shift; continue ;;
    (--match|--keep|--idle-hours|--host|--root) [ $# -ge 2 ] || usage ;;
    (*) usage ;;
  esac
  case "$1" in
    (--match) matches+=("$2") ;;
    (--keep) keeps+=("$2") ;;
    (--idle-hours) idle=$2 ;;
    (--host) host=$2; case "$host" in (-*) echo "refuse: --host must not start with -" >&2; exit 2 ;; esac ;;
    (--root) root=$2 ;;
  esac
  shift 2
done
if [ $allidle = 1 ]; then
  [ ${#matches[@]} -eq 0 ] || { echo "refuse: --all-idle takes no --match" >&2; exit 2; }
  [ "$idle" != 2 ] && [ "$idle" -ge 24 ] 2>/dev/null || { echo "refuse: --all-idle needs an explicit --idle-hours of at least 24" >&2; exit 2; }
  matches=('*'); keeps+=(warm)
fi
[ ${#matches[@]} -gt 0 ] || { echo "refuse: give at least one --match glob" >&2; exit 2; }
if [ -z "$root" ]; then
  case "$host" in (vm|bayan-test01) root=/home/bt/code ;; (*) root=/home/sy/code ;; esac
fi
case "$idle" in (0|[1-9]|[1-9][0-9]|[1-9][0-9][0-9]|[1-9][0-9][0-9][0-9]) ;; (*) echo "refuse: --idle-hours takes a whole number from 0 to 9999" >&2; exit 2 ;; esac
for g in "${matches[@]}" "${keeps[@]+"${keeps[@]}"}"; do
  case "$g" in (''|*[[:space:]/\'\"]*) echo "refuse: '$g' must not be empty or contain whitespace, / or a quote" >&2; exit 2 ;; esac
done
for g in "${matches[@]}"; do
  [ $allidle = 1 ] && continue
  case "$g" in ([A-Za-z0-9._-][A-Za-z0-9._-]*) ;; (*) echo "refuse: --match '$g' must start with 2 literal characters (A-Za-z0-9._-)" >&2; exit 2 ;; esac
done

IFS= read -r -d '' body <<'EOF' || true
set -u
root=$(cd "$root" 2>/dev/null && pwd -P) || { echo "refuse: --root is not a directory"; exit 2; }
base=${root%/}
proc=${proc%/}
uid=$(id -u)
havepid=0
for p in "$proc"/[0-9]*; do
  [ -d "$p" ] || continue
  case "${p##*/}" in (*[!0-9]*) ;; (*) havepid=1 ;; esac
done
[ $havepid = 1 ] || { echo "refuse: no process entries under $proc"; exit 2; }
nl='
'
mine="$nl$(find "$proc" -xdev -maxdepth 1 -name '[0-9]*' -uid "$uid" 2>/dev/null)$nl"
hasr=0
if [ -z "$noreadable" ] && find / -xdev -maxdepth 0 -readable >/dev/null 2>&1; then hasr=1; fi
why=; who=
# true (and sets why) when a process of this user has cwd, exe or an fd link at or under $1, or one of its cwd cannot be read
busy() {
  local p l t own
  for p in "$proc"/[0-9]*; do
    [ -d "$p" ] || continue
    case "${p##*/}" in (*[!0-9]*) continue ;; esac
    own=0
    case "$mine" in (*"$nl$p$nl"*) own=1 ;; esac
    if [ $own = 1 ] && { [ -e "$p/cwd" ] || [ -L "$p/cwd" ]; }; then
      if ! readlink "$p/cwd" >/dev/null 2>&1; then
        # ENOENT (the pid vanished, or a zombie) is skipped; anything else, such as EACCES, keeps the clone
        [ -d "$p" ] || continue
        case "$(LC_ALL=C; cd "$p/cwd" 2>&1)" in (*"No such file"*) continue ;; esac
        # systemd's PAM session holder, started by every ssh login (WSL boots one per login), runs from / with an
        # unreadable cwd; it never works in a clone, so it does not keep one
        [ "$(cat "$p/comm" 2>/dev/null)" = "(sd-pam)" ] && continue
        # the user's systemd manager (`systemd --user`, started by `su -` on the incus VM) is unreadable the same way
        [ -r "$p/cmdline" ] && [ "$(tr '\0' ' ' 2>/dev/null < "$p/cmdline")" = "/usr/lib/systemd/systemd --user " ] && continue
        why="cannot read process ${p##*/}"; return 0
      fi
    fi
    for l in "$p/cwd" "$p/exe" "$p"/fd/*; do
      t=$(readlink "$l" 2>/dev/null) || continue
      case "$t" in ("$1"|"$1"/*) why="a process runs in it"; return 0 ;; esac
    done
  done
  return 1
}
# true (and sets who) when another repo under the root lists a path in or under $1 in its objects/info/alternates
borrowed() {
  local a g repo line t
  # a repo whose objects/info cannot be searched hides its alternates from the glob below: count it as borrowing
  for g in "$base"/*/.git; do
    [ -d "$g" ] || continue
    repo=${g%/.git}
    [ "$repo" != "$1" ] || continue
    if [ ! -x "$g" ] || { [ -d "$g/objects" ] && [ ! -x "$g/objects" ]; } ||
      { [ -d "$g/objects/info" ] && [ ! -x "$g/objects/info" ]; }; then
      who="${repo##*/} (objects/info unreadable)"; return 0
    fi
  done
  for a in "$base"/*/.git/objects/info/alternates; do
    [ -f "$a" ] || continue
    repo=${a%/.git/objects/info/alternates}
    [ "$repo" != "$1" ] || continue
    [ -r "$a" ] || { who="${repo##*/} (alternates unreadable)"; return 0; }
    while IFS= read -r line || [ -n "$line" ]; do
      case "$line" in ('#'*|'') continue ;; (/*) ;; (*) line=$repo/.git/objects/$line ;; esac
      t=$(cd "$line" 2>/dev/null && pwd -P) || t=$line
      case "$t" in ("$1"|"$1"/*) who=${repo##*/}; return 0 ;; esac
    done < "$a"
  done
  return 1
}
# 0 when the mount table lists a mount point at or under $1, 1 when it does not (or the system has no such table,
# as on macOS), 2 when the table exists but cannot be read
mounted() {
  local dm
  [ -e "$mountinfo" ] || return 1
  [ -r "$mountinfo" ] || return 2
  dm=$(printf '%s' "$1" | sed 's/ /\\040/g')
  DM=$dm awk 'index($5, ENVIRON["DM"] "/") == 1 || $5 == ENVIRON["DM"] { f = 1 } END { exit !f }' "$mountinfo"
}
freed=0; n=0; rc=0
# GNU rm stops at mount points with --one-file-system; BSD rm (macOS) has no such flag
onefs=(); if rm --one-file-system -f -- "$base/.rtc-onefs-probe" 2>/dev/null; then onefs=(--one-file-system); fi
for d in "$base"/*/; do
  d=${d%/}
  [ -d "$d" ] || continue
  name=${d##*/}
  mn=${name%.rtc-deleting}
  hit=0
  for g in "${matches[@]}"; do [[ "$mn" == $g ]] && hit=1; done
  [ $hit = 1 ] || continue
  if [ -L "$d" ]; then echo "keep:  $name (a symlink)"; continue; fi
  for k in "${keeps[@]+"${keeps[@]}"}"; do [ "$mn" = "$k" ] && { echo "keep:  $name (--keep)"; continue 2; }; done
  [ "$mn" = "$name" ] || echo "note:  $name (left by an interrupted run)"
  if [ -f "$d/.git" ]; then echo "keep:  $name (a worktree of another repo)"; continue; fi
  if [ -d "$d/.git/worktrees" ] && [ -n "$(ls -A "$d/.git/worktrees" 2>/dev/null)" ]; then echo "keep:  $name (has linked worktrees)"; continue; fi
  if borrowed "$d"; then echo "keep:  $name (objects borrowed by $who)"; continue; fi
  mounted "$d" && m=0 || m=$?
  if [ $m = 0 ]; then echo "keep:  $name (has a mount inside)"; continue; fi
  if [ $m != 1 ]; then echo "keep:  $name (could not read the mount table)"; continue; fi
  if busy "$d"; then echo "keep:  $name ($why)"; continue; fi
  if [ $hasr = 1 ]; then
    bad=$(find "$d" -xdev ! -type l \( ! -readable -o \( -type d ! -executable \) \) -print -quit 2>/dev/null) || bad=error
  else
    bad=$(find "$d" -xdev ! -type l -exec sh -c 'for p do [ -r "$p" ] || { echo "$p"; exit 1; }; if [ -d "$p" ] && [ ! -x "$p" ]; then echo "$p"; exit 1; fi; done' _ {} + 2>/dev/null) || bad=error
  fi
  if [ -n "$bad" ]; then echo "keep:  $name (unreadable, check by hand)"; continue; fi
  if [ "$idle" -gt 0 ]; then
    w=$((idle * 60)); tests=(-mmin -$w)
    [ -n "$ignore_ctime" ] || tests=(-mmin -$w -o -cmin -$w)
    if ! recent=$(find "$d" -xdev \( "${tests[@]}" \) -print -quit 2>/dev/null); then echo "keep:  $name (could not check recency)"; continue; fi
    if [ -n "$recent" ]; then echo "keep:  $name (changed in the last ${idle} h)"; continue; fi
  fi
  kb=$(du -skx "$d" | cut -f1)
  if [ "$execute" = 1 ]; then
    q="$d.rtc-deleting"
    if [ -e "$q" ] || [ -L "$q" ]; then echo "keep:  $name (quarantine name taken)"; continue; fi
    if ! mv "$d" "$q"; then echo "failed: $name"; rc=1; continue; fi
    if busy "$q"; then
      if mv "$q" "$d"; then echo "keep:  $name (busy after rename)"; else echo "failed: $name (busy, left as $q)"; rc=1; fi
      continue
    fi
    if rm "${onefs[@]+"${onefs[@]}"}" -rf -- "$q"; then echo "deleted: $name $((kb / 1024)) MB"; freed=$((freed + kb)); n=$((n + 1)); else echo "failed: $name"; rc=1; fi
  else
    echo "would delete: $name $((kb / 1024)) MB"; freed=$((freed + kb)); n=$((n + 1))
  fi
done
echo "total: $n clones, $((freed / 1024)) MB"
df -h "$root" | tail -1
exit $rc
EOF

# test-only environment: refused with any host but local, validated under local
rh=$host; [ "$rh" != vm ] || rh=bayan-test01
case "$rh" in (local|wp1|wlt1|bayan-test01) ;; (*) echo "refuse: --host takes wp1, wlt1, bayan-test01 (or vm) or local" >&2; exit 2 ;; esac
if [ "$host" != local ]; then
  for v in "${RTC_IGNORE_CTIME:-}" "${RTC_PROC_ROOT:-}" "${RTC_NO_READABLE:-}" "${RTC_MOUNTINFO:-}"; do
    [ -z "$v" ] || { echo "refuse: RTC_IGNORE_CTIME, RTC_PROC_ROOT, RTC_NO_READABLE and RTC_MOUNTINFO work only with --host local" >&2; exit 2; }
  done
else
  case "${RTC_IGNORE_CTIME:-}" in ('') ;; (1) ;; (*) echo "refuse: RTC_IGNORE_CTIME takes only 1 or empty" >&2; exit 2 ;; esac
  case "${RTC_NO_READABLE:-}" in ('') ;; (1) ;; (*) echo "refuse: RTC_NO_READABLE takes only 1 or empty" >&2; exit 2 ;; esac
  [ -z "${RTC_PROC_ROOT:-}" ] || [ -d "$RTC_PROC_ROOT" ] || { echo "refuse: RTC_PROC_ROOT is not a directory" >&2; exit 2; }
  [ -z "${RTC_MOUNTINFO:-}" ] || [ -f "$RTC_MOUNTINFO" ] || { echo "refuse: RTC_MOUNTINFO is not a file" >&2; exit 2; }
fi

# user values reach the shell that runs the script only as %q-quoted assignments, never in a command string
script=$(printf 'execute=%q; idle=%q; root=%q; proc=%q; ignore_ctime=%q; noreadable=%q; mountinfo=%q\nmatches=(' "$execute" "$idle" "$root" "${RTC_PROC_ROOT:-/proc}" "${RTC_IGNORE_CTIME:-}" "${RTC_NO_READABLE:-}" "${RTC_MOUNTINFO:-/proc/self/mountinfo}")
for g in "${matches[@]}"; do script="$script $(printf '%q' "$g")"; done
script="$script )"$'\n''keeps=('
for g in "${keeps[@]+"${keeps[@]}"}"; do script="$script $(printf '%q' "$g")"; done
script="$script )"$'\n'"$body"

if [ "$host" = local ]; then
  "$BASH" -c "$script"
else
  rc=0
  # same transport as scripts/hosts/run.sh (wp1, wlt1, bayan-test01); the script rides on stdin
  . "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/../hosts/lib.sh"
  out=$(printf '%s\n' "$script" | host_sh "$rh" "bash -s" 2>&1) || rc=$?
  printf '%s\n' "$out" | grep -v -E 'post-quantum|store now|pq.html' || true
  exit $rc
fi
