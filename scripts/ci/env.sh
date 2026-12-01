# The zig cache every CI script shares, sourced (`. scripts/ci/env.sh`) by scripts/test.sh, scripts/release/memory-gate.sh and
# the L028 step of .github/workflows/laws-nightly.yml, so a step run outside scripts/test.sh gets the same cache (release dry
# run 46162921184: memory-gate.sh's ubuntu bound hit 1790 s of its 1800 s, laws/l028 failed).
# Unset, the driver puts zig's cache under each BAYAN_CACHE (T17d), and the per-case caches of the golden runner then rebuild
# libc and compiler_rt per case, past the 300 s limit on windows-latest (ci run 44276585184, 2026-11-18). So ZIG_GLOBAL_CACHE_DIR
# is exported: a caller's value as it is, else <root>/tmp/zig-global. Sourcing it twice is harmless: the second sees a set value.
# Sets no shell option, does not exit, and runs under a caller's set -euo pipefail (a workflow step's bash -e); its own variables
# are unset at the end. bash 3.2.
if [ -n "${ZIG_GLOBAL_CACHE_DIR:-}" ]; then
  export ZIG_GLOBAL_CACHE_DIR
else
  export ZIG_GLOBAL_CACHE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/tmp/zig-global"
  # When its o/ holds more than 2000 entries, it trims to the newest 1500 plus any written in the last 10 minutes (a concurrent
  # zig cc), as the driver trims its own (zigCacheEntries, zigCacheMinAge in src/driver/cache.byn, keeping limit - limit/4).
  # A caller's directory is the caller's to trim.
  # Only entries holding nothing but main/bayan-rt objects go, as zigDriverObject: zig's toolchain pieces (libcompiler_rt.a, libc,
  # crt) are built once and read by every later link through h/, so removing one fails that link with FileNotFound.
  # A manifest in h/ names its inputs, not its o/ entry, so a hit on one whose entry is gone fails FileNotFound; a manifest gone
  # is only a miss. So before any o/ entry goes, every manifest naming main.c or bayan-rt.c goes, as zigTrimEntries does.
  zig_o="$ZIG_GLOBAL_CACHE_DIR/o"
  zig_h="$ZIG_GLOBAL_CACHE_DIR/h"
  if [ -d "$zig_o" ] && [ $(( $(ls -A "$zig_o" | wc -l) )) -gt 2000 ]; then
    zig_keep=$(( 1500 + $(find "$zig_o" -mindepth 1 -maxdepth 1 -mmin -10 | wc -l) ))
    zig_gone=""
    while IFS= read -r zig_e; do
      [ -d "$zig_o/$zig_e" ] && [ ! -L "$zig_o/$zig_e" ] || continue
      zig_other=$(ls -A "$zig_o/$zig_e" | grep -cvxE 'main\.o|main\.obj|bayan-rt\.o|bayan-rt\.obj' || true)
      if [ "$zig_other" = 0 ] && [ -n "$(ls -A "$zig_o/$zig_e")" ]; then zig_gone="$zig_gone$zig_e
"; fi
    done <<EOF
$(ls -At "$zig_o" | tail -n +$((zig_keep + 1)))
EOF
    if [ -n "$zig_gone" ]; then
      if [ -d "$zig_h" ]; then
        # A whole file name, as zigNamesBytes: after / \ or a space, before a line end, NUL or EOF (zig 0.17 ends a path
        # with NUL, so tr makes it a line end), so zig's own gccmain.c, dllmain.c, __libc_start_main.c and main.c.o stay.
        # LC_ALL=C: under a UTF-8 locale BSD tr stops at the first byte that is not UTF-8, and a manifest holds such bytes.
        # One batched grep -H -o captures the file name, the match and one trailing byte; tr turns NUL/CR into LF so only
        # whole-name matches end the line at .c.
        find "$zig_h" -type f -exec env LC_ALL=C grep -H -o -a -E '[/\\ ](main|bayan-rt)\.c.?' {} + \
          | LC_ALL=C tr '\000\r' '\n\n' \
          | LC_ALL=C sed -n -E 's#:[/\\ ](main|bayan-rt)\.c$##p' \
          | LC_ALL=C sort -u \
          | LC_ALL=C tr '\n' '\0' \
          | xargs -0 rm -f || true
      fi
      printf '%s' "$zig_gone" | while IFS= read -r zig_e; do
        # a file a running zig holds (Windows) stays for the next trim; it must not fail the caller under set -e
        if [ -n "$zig_e" ]; then rm -rf "${zig_o:?}/$zig_e" 2>/dev/null || true; fi
      done
    fi
  fi
  # Its tmp/ holds zig's in-flight files, left behind by a killed zig: entries older than a day go.
  zig_tmp="$ZIG_GLOBAL_CACHE_DIR/tmp"
  if [ -d "$zig_tmp" ]; then
    find "$zig_tmp" -mindepth 1 -maxdepth 1 -mmin +1440 -exec rm -rf {} + 2>/dev/null || true
  fi
  unset zig_o zig_h zig_keep zig_gone zig_e zig_other zig_tmp
fi
