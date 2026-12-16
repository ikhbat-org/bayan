#!/usr/bin/env bash
# tests/float/run.sh with a stub BAYAN: a check step that crashes, one that exits 0 but writes no log, and a literals step
# whose program does not build must each exit non-zero naming the step; a stale log from an earlier run must not pass.
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root" || exit 2
t="$root/tmp/float-run-test-$$"
mkdir -p "$t"
trap 'rm -rf "$t"' EXIT
fail=0
check() { if [ "$2" = "$3" ]; then echo "ok: $1"; else echo "FAIL: $1: got '$2', want '$3'"; fail=1; fi; }

# The stub's `build -o X` writes X as a script: $STUB_CHECK=crash exits 3, =nolog exits 0 without a log, =ok writes an empty
# log and exits 0. `run` (the literals step) exits $STUB_RUN.
cat > "$t/bayan" <<'STUB'
#!/bin/sh
if [ "$1" = build ]; then
  [ -z "${STUB_BUILDFAIL:-}" ] || exit 1
  while [ "$1" != -o ]; do shift; done
  cat > "$2" <<'CHK'
#!/bin/sh
case "$STUB_CHECK" in
  crash) exit 3 ;;
  nolog) exit 0 ;;
  ok) while [ $# -gt 0 ]; do [ "$1" = --log ] && : > "$2"; shift; done; exit 0 ;;
esac
CHK
  chmod +x "$2"; exit 0
fi
echo "literal: 0 diffs / 0 checks"; exit "${STUB_RUN:-0}"
STUB
chmod +x "$t/bayan"

run() { BAYAN="$t/bayan" N64=0 N32=0 sh tests/float/run.sh > "$t/out" 2> "$t/err"; echo $?; }
export STUB_CHECK=crash
check "crashing check step fails the run" "$(run)" 2
check "the failing step is named" "$(grep -c 'step check failed' "$t/err")" 1
export STUB_CHECK=nolog
mkdir -p tmp/float; echo stale > tmp/float/check.log
check "no fresh log fails the run" "$(run)" 2
check "a stale log is removed" "$([ -f tmp/float/check.log ] && echo kept || echo gone)" gone
export STUB_CHECK=ok STUB_RUN=1
check "a failing literals step fails the run" "$(run)" 2
check "the literals step is named" "$(grep -c 'step literals failed' "$t/err")" 1
export STUB_RUN=0
unset STUB_BUILDFAIL
run > /dev/null
check "a healthy stub run does not fail on a step" "$(grep -c 'failed' "$t/err")" 0
# ENGINE was removed in F3: any value, preview included, is a usage error; a check.byn that does not build fails by name.
check "an unknown ENGINE is refused" "$(ENGINE=nope run)" 2
check "the unknown ENGINE is named" "$(grep -c "not 'nope'" "$t/err")" 1
check "ENGINE=preview is refused" "$(ENGINE=preview run)" 2
check "a check.byn build failure fails the run" "$(STUB_BUILDFAIL=1 run)" 2
check "the build failure is named" "$(grep -c 'check.byn failed to build' "$t/err")" 1
exit $fail
