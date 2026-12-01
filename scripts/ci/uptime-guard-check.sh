#!/usr/bin/env bash
# Law L058 (spec 028 R16, T67): runtime/bayan-rt.c defines byn_uptime_now exactly three times, each directly under its
# platform guard (`#if` or `#elif` of `defined(__linux__)`, `defined(__APPLE__)`, `defined(_WIN32)`), so no other clock is
# a silent fallback. A definition is a column-0 line naming byn_uptime_now( that does not end in `;`; its guard is the
# nearest preprocessor conditional line above it. Exit 1 prints one line per definition outside a guard, per guard
# used twice and per missing one.
#   bash scripts/ci/uptime-guard-check.sh [file]   (file defaults to runtime/bayan-rt.c)
set -uo pipefail
file="${1:-$(cd "$(dirname "$0")/../.." && pwd)/runtime/bayan-rt.c}"
[ -f "$file" ] || { echo "uptime-guard-check: no $file" >&2; exit 2; }
awk '
  BEGIN { split("__linux__ __APPLE__ _WIN32", os, " "); bad = 0 }
  /^[ \t]*#[ \t]*(if|ifdef|ifndef|elif|else|endif)/ { guard = $0; gline = NR }
  /^[A-Za-z_].*[^A-Za-z0-9_]byn_uptime_now[ \t]*\(/ && !/;[ \t]*$/ {
    which = ""
    for (i = 1; i <= 3; i++) if (guard ~ ("^#(if|elif) defined\\(" os[i] "\\)[ \t]*$")) which = os[i]
    if (which == "") { printf "%d: byn_uptime_now defined under \"%s\" (line %d), not a platform guard\n", NR, guard, gline; bad = 1 }
    else if (seen[which]++) { printf "%d: a second byn_uptime_now under %s\n", NR, which; bad = 1 }
  }
  END {
    for (i = 1; i <= 3; i++) if (!seen[os[i]]) { printf "no byn_uptime_now under defined(%s)\n", os[i]; bad = 1 }
    if (!bad) print "uptime-guard-check: ok"
    exit bad
  }
' "$file"
