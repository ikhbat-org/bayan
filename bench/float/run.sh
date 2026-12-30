#!/usr/bin/env sh
# Float engine F4 benchmark runner (report-only; docs/float.md).
# Usage: sh bench/float/run.sh
set -eu

root="$(cd "$(dirname "$0")/../.." && pwd)"
cc="${CC:-cc}"
out="$root/tmp/float-bench"
mkdir -p "$out"

echo "== machine"
echo "os: $(uname -s) $(uname -m)"
echo "cc: $("$cc" --version 2>&1 | head -n 1)"

"$cc" -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w \
    -c "$root/runtime/bayan-rt.c" -o "$out/bayan-rt.o"
"$cc" -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w \
    "$root/bench/float/bench.c" "$out/bayan-rt.o" -lm -lpthread -o "$out/bench"

echo "== engine size (bytes, from nm -S on bayan-rt.o)"
if command -v nm >/dev/null 2>&1; then
    nm -S --size-sort "$out/bayan-rt.o" 2>/dev/null \
        | awk '$4 ~ /^(byn_fp_|byn_w_f64|byn_w_f32|byn_float_parse|byn_pow10)/ {
            sz = strtonum("0x" $2);
            if ($3 == "r" || $3 == "R") ro += sz; else txt += sz;
            printf "  %-32s %s %6d\n", $4, $3, sz;
          } END { printf "  TOTAL .text=%d  .rodata(tables)=%d\n", txt+0, ro+0 }' || true
fi

echo "== timings"
"$out/bench"
