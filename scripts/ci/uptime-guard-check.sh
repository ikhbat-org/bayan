#!/usr/bin/env bash
# Law L058 (spec 028 R16, T67): runtime/bayan-rt.c reads the uptime clock in byn_uptime_os, defined exactly three times,
# each directly under its platform guard (`#if` or `#elif` of `defined(__linux__)`, `defined(__APPLE__)`,
# `defined(_WIN32)`), and defines byn_uptime_now once, directly under the guard naming exactly those three platforms
# (it reads the scheduler's virtual clock under Io.Simulated, spec 027 R12b, else byn_uptime_os). So no other clock is a
# silent fallback. A definition is a column-0 line naming the function followed by `(` that does not end in `;`; its
# guard is the nearest preprocessor conditional line above it, its body the lines up to the next column-0 `}`. Each
# byn_uptime_os body reads its platform's clock of the L058 text (CLOCK_BOOTTIME on Linux, mach_continuous_time on Apple,
# QueryInterruptTimePrecise on Windows) and no other (CLOCK_MONOTONIC, CLOCK_REALTIME, mach_absolute_time,
# QueryPerformanceCounter, GetTickCount, QueryUnbiasedInterruptTime, ...). Exit 1 prints one line per definition outside a
# guard, per guard used twice, per missing one and per body reading the wrong clock.
#   bash scripts/ci/uptime-guard-check.sh [file]   (file defaults to runtime/bayan-rt.c)
set -uo pipefail
file="${1:-$(cd "$(dirname "$0")/../.." && pwd)/runtime/bayan-rt.c}"
[ -f "$file" ] || { echo "uptime-guard-check: no $file" >&2; exit 2; }
awk '
  BEGIN { split("__linux__ __APPLE__ _WIN32", os, " "); bad = 0; nows = 0
          clock["__linux__"] = "CLOCK_BOOTTIME"; clock["__APPLE__"] = "mach_continuous_time"; clock["_WIN32"] = "QueryInterruptTimePrecise"
          clocks = "CLOCK_[A-Z_]+|mach_(absolute|continuous|approximate)_time|QueryInterruptTime(Precise)?|QueryUnbiasedInterruptTime(Precise)?|QueryPerformanceCounter|GetTickCount(64)?|timeGetTime|gettimeofday|clock_gettime_nsec_np"
          all = "^#if defined\\(__linux__\\) \\|\\| defined\\(__APPLE__\\) \\|\\| defined\\(_WIN32\\)[ \t]*$" }
  # inside a byn_uptime_os body: every clock it names must be its platform'"'"'s
  body != "" && substr($0, 1, 1) == "}" { if (!used) { printf "%d: byn_uptime_os under %s does not read %s\n", bline, body, clock[body]; bad = 1 }; body = "" }
  body != "" {
    l = $0
    while (match(l, clocks)) {
      c = substr(l, RSTART, RLENGTH); l = substr(l, RSTART + RLENGTH)
      if (c == clock[body]) used = 1
      else { printf "%d: byn_uptime_os under %s reads %s, not %s\n", NR, body, c, clock[body]; bad = 1 }
    }
  }
  /^[ \t]*#[ \t]*(if|ifdef|ifndef|elif|else|endif)/ { guard = $0; gline = NR }
  /^[A-Za-z_].*[^A-Za-z0-9_]byn_uptime_os[ \t]*\(/ && !/;[ \t]*$/ {
    which = ""
    for (i = 1; i <= 3; i++) if (guard ~ ("^#(if|elif) defined\\(" os[i] "\\)[ \t]*$")) which = os[i]
    if (which == "") { printf "%d: byn_uptime_os defined under \"%s\" (line %d), not a platform guard\n", NR, guard, gline; bad = 1 }
    else if (seen[which]++) { printf "%d: a second byn_uptime_os under %s\n", NR, which; bad = 1 }
    else { body = which; bline = NR; used = 0 }
  }
  /^[A-Za-z_].*[^A-Za-z0-9_]byn_uptime_now[ \t]*\(/ && !/;[ \t]*$/ {
    if (nows++) { printf "%d: a second byn_uptime_now\n", NR; bad = 1 }
    else if (guard !~ all) { printf "%d: byn_uptime_now defined under \"%s\" (line %d), not the three-platform guard\n", NR, guard, gline; bad = 1 }
  }
  END {
    for (i = 1; i <= 3; i++) if (!seen[os[i]]) { printf "no byn_uptime_os under defined(%s)\n", os[i]; bad = 1 }
    if (!nows) { print "no byn_uptime_now definition"; bad = 1 }
    if (!bad) print "uptime-guard-check: ok"
    exit bad
  }
' "$file"
