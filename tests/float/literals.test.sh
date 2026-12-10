#!/usr/bin/env bash
# tests/float/literals.sh with a stub BAYAN that prints the generated program: every corpus row is kept and no function
# holds more than 50 calls (one function of 1083 calls took clang minutes to compile).
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root" || exit 2
t="$root/tmp/float-literals-test-$$"
mkdir -p "$t"
trap 'rm -rf "$t"' EXIT
printf '#c\nf64\t1.5\t3ff8000000000000\nf32\t2\t40000000\n' > "$t/small.tsv"
for i in $(seq 1 120); do printf 'f64\t%s.5\t0\n' "$i"; done > "$t/many.tsv"
printf '#!/bin/sh\ncat "$2"\n' > "$t/bayan"; chmod +x "$t/bayan"
fail=0
check() { if [ "$2" = "$3" ]; then echo "ok: $1"; else echo "FAIL: $1: got '$2', want '$3'"; fail=1; fi; }
BAYAN="$t/bayan" sh tests/float/literals.sh "$t" "$t/small.tsv" "$t/many.tsv" > "$t/prog.out"
check "every row is kept" "$(grep -c 'bad += same' "$t/prog.out")" 122
check "the total is in main" "$(grep -c '122 checks' "$t/prog.out")" 1
max=$(awk '/^i64 part/ { n = 0 } /bad \+= same/ { n++; if (n > m) m = n } END { print m + 0 }' "$t/prog.out")
check "at most 50 calls per function" "$([ "$max" -le 50 ] && echo yes || echo "no ($max)")" yes
check "main calls every part" "$(grep -c '^    bad += part' "$t/prog.out")" 3
exit $fail
