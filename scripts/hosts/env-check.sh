#!/usr/bin/env bash
# Fail-fast environment check, run before anything builds or tests (owner 2026-12-15): each requirement asked for is checked,
# each miss is one line on stderr, and any miss exits 2 before a build starts. bash 3.2 (mb1), Linux, Git Bash.
#   bash scripts/hosts/env-check.sh [--zig] [--cc] [--git] [--cap] [--disk-gb N] [--disk-path P] [--mem-gb N]
# --zig        `zig version` equals <root>/.zig-version (ENV_CHECK_ZIG names the zig to ask, default zig on PATH)
# --cc         a C compiler as bootstrap-build.sh picks one: $CC, cc, or zig
# --git        git on PATH
# --cap        systemd-run on PATH and a user manager that starts a MemoryMax scope (the cap of AGENTS.md); Linux only
# --disk-gb N  at least N GB free under --disk-path (default $HOME)
# --mem-gb N   at least N GB in MemAvailable (Linux /proc/meminfo; elsewhere it says so and does not fail)
# Success prints one line, `env-check: ok <what was checked>`. Exit 2 also for a usage error.
set -u
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
want_zig=0; want_cc=0; want_git=0; want_cap=0; disk_gb=""; disk_path="$HOME"; mem_gb=""
num() { case "$2" in (""|*[!0-9]*) echo "env-check: $1 expects a whole number of GB, got '$2'" >&2; exit 2 ;; esac; }
while [ $# -gt 0 ]; do
  case "$1" in
    (--zig) want_zig=1; shift ;;
    (--cc) want_cc=1; shift ;;
    (--git) want_git=1; shift ;;
    (--cap) want_cap=1; shift ;;
    (--disk-gb) [ $# -ge 2 ] || { echo "env-check: --disk-gb expects N" >&2; exit 2; }; num --disk-gb "$2"; disk_gb=$2; shift 2 ;;
    (--disk-path) [ $# -ge 2 ] || { echo "env-check: --disk-path expects a path" >&2; exit 2; }; disk_path=$2; shift 2 ;;
    (--mem-gb) [ $# -ge 2 ] || { echo "env-check: --mem-gb expects N" >&2; exit 2; }; num --mem-gb "$2"; mem_gb=$2; shift 2 ;;
    (*) echo "env-check: unexpected argument '$1' (--zig, --cc, --git, --cap, --disk-gb N, --disk-path P, --mem-gb N)" >&2; exit 2 ;;
  esac
done
bad=0; ok=""
miss() { echo "env-check: $*" >&2; bad=1; }

if [ $want_zig = 1 ]; then
  pin=$(tr -d ' \r\n' < "$root/.zig-version" 2>/dev/null)
  z=${ENV_CHECK_ZIG:-zig}
  if [ -z "$pin" ]; then miss "no pinned zig version in $root/.zig-version"
  elif ! command -v "$z" >/dev/null 2>&1; then miss "zig is not on PATH; zig $pin is pinned (.zig-version). Install it: bash scripts/hosts/install-zig.sh"
  else
    got=$("$z" version 2>/dev/null | tr -d ' \r\n')
    if [ "$got" = "$pin" ]; then ok="$ok zig=$got"
    else miss "zig at $(command -v "$z") is '$got', .zig-version pins $pin. Install the pinned one: bash scripts/hosts/install-zig.sh"; fi
  fi
fi
if [ $want_cc = 1 ]; then
  if [ -n "${CC:-}" ]; then set -- $CC; command -v "$1" >/dev/null 2>&1 && ok="$ok cc=$1" || miss "CC=$CC is not on PATH"
  elif command -v cc >/dev/null 2>&1; then ok="$ok cc=cc"
  elif command -v zig >/dev/null 2>&1; then ok="$ok cc=zig"
  else miss "no C compiler: set CC, or install cc or zig"; fi
fi
if [ $want_git = 1 ]; then command -v git >/dev/null 2>&1 && ok="$ok git" || miss "git is not on PATH"; fi
if [ $want_cap = 1 ]; then
  if [ "$(uname -s)" != Linux ]; then miss "--cap needs Linux (systemd-run); $(uname -s) has no working memory cap (AGENTS.md)"
  elif ! command -v systemd-run >/dev/null 2>&1; then miss "systemd-run is not on PATH; the MemoryMax cap needs it"
  elif ! systemd-run --user --scope -q -p MemoryMax=64M true >/dev/null 2>&1; then miss "systemd-run --user --scope fails: no user systemd manager (WSL: systemd=true in /etc/wsl.conf)"
  else ok="$ok cap"; fi
fi
if [ -n "$disk_gb" ]; then
  free=$(df -Pk "$disk_path" 2>/dev/null | awk 'NR==2 { print int($4 / 1048576) }')
  if [ -z "$free" ]; then miss "cannot read free disk under $disk_path"
  elif [ "$free" -lt "$disk_gb" ]; then miss "disk: ${free} GB free under $disk_path, the floor is $disk_gb GB (prune old clones: scripts/cleanup/remote-test-clones.sh)"
  else ok="$ok disk=${free}G"; fi
fi
if [ -n "$mem_gb" ]; then
  if [ -r /proc/meminfo ]; then
    avail=$(awk '/^MemAvailable:/ { print int($2 / 1048576) }' /proc/meminfo)
    if [ "${avail:-0}" -lt "$mem_gb" ]; then miss "memory: ${avail:-0} GB available, the run needs $mem_gb GB"
    else ok="$ok mem=${avail}G"; fi
  else ok="$ok mem=unchecked($(uname -s))"; fi
fi
[ $bad = 0 ] || exit 2
echo "env-check: ok${ok:- (nothing asked)}"
