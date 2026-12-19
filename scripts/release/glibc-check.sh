#!/usr/bin/env bash
# Lists the GLIBC_x.y symbol versions a Linux binary needs and fails when any is above MAX (decision 033: 2.28).
# Usage: glibc-check.sh <binary> [max=2.28]   exit 0 ok, 1 a version is above max, 2 usage or no tool/file.
# Reads `objdump -T` (else `readelf --dyn-syms`, else `llvm-objdump -T`; none of them: exit 2).
set -euo pipefail
[ $# -ge 1 ] && [ $# -le 2 ] || { echo "usage: $0 <binary> [max=2.28]" >&2; exit 2; }
bin=$1; max=${2:-2.28}
[ -f "$bin" ] || { echo "glibc-check: no such file: $bin" >&2; exit 2; }
case "$max" in [0-9]*.[0-9]*) ;; *) echo "glibc-check: max must be X.Y, got '$max'" >&2; exit 2 ;; esac
if command -v objdump >/dev/null 2>&1 && objdump -T "$bin" >/dev/null 2>&1; then dump=$(objdump -T "$bin")
elif command -v readelf >/dev/null 2>&1; then dump=$(readelf --dyn-syms --wide "$bin")
elif command -v llvm-objdump >/dev/null 2>&1; then dump=$(llvm-objdump -T "$bin")
else echo "glibc-check: need objdump or readelf for $bin" >&2; exit 2; fi
vers=$(printf '%s\n' "$dump" | grep -o 'GLIBC_[0-9][0-9]*\(\.[0-9][0-9]*\)*' | sed 's/^GLIBC_//' | sort -uV || true)
if [ -z "$vers" ]; then echo "glibc-check: $bin: no GLIBC_ symbol versions (static or not glibc): ok"; exit 0; fi
echo "glibc-check: $bin: GLIBC versions needed (max allowed $max):"
bad=0
while IFS= read -r v; do
  top=$(printf '%s\n%s\n' "$v" "$max" | sort -V | tail -n 1)
  if [ "$top" != "$max" ]; then echo "  GLIBC_$v  ABOVE $max"; bad=1; else echo "  GLIBC_$v"; fi
done <<<"$vers"
[ $bad = 0 ] || { echo "glibc-check: FAIL: $bin needs a glibc newer than $max" >&2; exit 1; }
echo "glibc-check: ok"
