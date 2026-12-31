#!/bin/sh
# The peak resident set of one process, for the bound test blocks of src/driver/bounds.byn (docs/memory-leaks.md rule 8).
# With /usr/bin/time (GNU `-f %M`, KB; BSD `-l`, "maximum resident set size" in bytes, found by probing) the command runs
# under it and the peak is the kernel's max RSS, so a process that exits before any sample still has one; sampling is
# dropped then, since a sampler would see time's pid, not the program's. Without /usr/bin/time the peak is sampled as the C#
# PeakSampler did: the process alone, at start and then every 10 ms until it exits, and on Linux its own high-water mark
# (VmHWM, what PeakWorkingSet64 reads) as well; the peak is then 0 when no sample was taken.
#   peak-rss.sh <result> <dir> <command> [args...]
# Runs <command> in <dir>; its stdout and stderr pass through and its exit code is this script's. <result> gets one line,
# `<exit> <peak KB>`.
result="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; dir="$2"; shift 2
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*)
    here="$(cd "$(dirname "$0")" && pwd)"
    wscript="$(cygpath -w "$here/peak-rss.ps1" 2>/dev/null || printf '%s' "$here/peak-rss.ps1")"
    wresult="$(cygpath -w "$result" 2>/dev/null || printf '%s' "$result")"
    wdir="$(cygpath -w "$dir" 2>/dev/null || printf '%s' "$dir")"
    cmd="$1"; shift
    rcmd="$(command -v "$cmd" 2>/dev/null || printf '%s' "$cmd")"
    case "$rcmd" in
      */*)
        case "$rcmd" in *.exe|*.EXE|*.cmd|*.CMD|*.bat|*.BAT) ;; *) [ -f "$rcmd.exe" ] && rcmd="$rcmd.exe" ;; esac
        wcmd="$(cygpath -w "$rcmd" 2>/dev/null || printf '%s' "$rcmd")"
        ;;
      *) wcmd="$rcmd" ;;
    esac
    exec powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "$wscript" "$wresult" "$wdir" "$wcmd" "$@"
    ;;
esac
pidf="$result.pid"; exitf="$result.exit"
timef="$result.time"; mode=
rm -f "$pidf" "$exitf" "$timef"
if [ -x /usr/bin/time ]; then
  if /usr/bin/time -f %M -o "$timef" true >/dev/null 2>&1; then mode=gnu
  elif /usr/bin/time -l -o "$timef" true >/dev/null 2>&1; then mode=bsd; fi
fi
( cd "$dir" || { echo 127 > "$exitf"; exit; }
  case "$mode" in
    gnu) /usr/bin/time -f %M -o "$timef" "$@" & ;;
    bsd) /usr/bin/time -l -o "$timef" "$@" & ;;
    *) "$@" & ;;
  esac
  echo $! > "$pidf"; wait $!; echo $? > "$exitf" ) &
peak=0
while [ ! -s "$exitf" ]; do
  if [ -z "$mode" ] && [ -s "$pidf" ]; then
    p=$(cat "$pidf")
    k=$(ps -o rss= -p "$p" 2>/dev/null | tr -d ' ')
    [ -n "$k" ] && [ "$k" -gt "$peak" ] && peak=$k
    h=$(awk '/^VmHWM:/ { print $2 }' "/proc/$p/status" 2>/dev/null)
    [ -n "$h" ] && [ "$h" -gt "$peak" ] && peak=$h
  fi
  sleep 0.01
done
wait
code=$(cat "$exitf")
case "$mode" in
  gnu) k=$(tail -n 1 "$timef" 2>/dev/null) ;;
  bsd) k=$(awk '/maximum resident set size/ { print int($1 / 1024) }' "$timef" 2>/dev/null) ;;
  *) k= ;;
esac
case "$k" in ''|*[!0-9]*) ;; *) [ "$k" -gt "$peak" ] && peak=$k ;; esac
echo "$code $peak" > "$result"
rm -f "$pidf" "$exitf" "$timef"
exit "$code"
