#!/bin/sh
# Float engine checks (docs/float.md F2), against the runtime's engine (byn_fp_* in runtime/bayan-rt.c) before F3
# routes Bayān to it. Report-only; logs in tmp/float/engine/.
#   sh tests/float/engine.sh [--quick] [--f32-all]
#     --quick    unit checks, logs, ivy vectors and the curated `digits:` oracle only (the script test runs this)
#     --f32-all  also every f32 bit pattern: format, read back, nothing shorter reads back (chunked over $JOBS)
# Env: CC (default cc), JOBS (default: the CPU count), N_DIFF (random inputs for the fast-vs-exact differential,
#      default 200000), SEED (default 1).
# Steps:
#   unit         engine.c unit, built twice: 128-bit multiply and the portable one (-DBYN_FP_PORTABLE_MUL)
#   logs         log10Pow2, log2Pow10, skewed over every reachable exponent, against bc (scale 40)
#   ivy          corpus/fpfmt-fixed.tsv: n significant digits, fast path (n <= 18) and decimal buffer
#   digits       {x, digits: n} for n in 0 1 2 17 18 19 50 1074 1075 against the exact decimal value (bc, ties to even)
#                on the corpus (curated; with no --quick also generated) and the handoff's named values
#   digits-diff  fast vs exact `digits:` text wherever the fast path applies: the corpus and N_DIFF random inputs
# Exit 0 when every step has 0 diffs, 1 on any diff, 2 when a step cannot run.
set -u
LC_ALL=C; export LC_ALL
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root" || exit 2
out="$root/tmp/float/engine"; mkdir -p "$out"
cc="${CC:-cc}"
quick=0; all32=0
for a in "$@"; do
  case "$a" in
    --quick) quick=1 ;;
    --f32-all) all32=1 ;;
    *) echo "usage: engine.sh [--quick] [--f32-all]" >&2; exit 2 ;;
  esac
done
jobs="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)}"
ndiff="${N_DIFF:-200000}"; seed="${SEED:-1}"
case "$(uname -s)" in Linux) libs="-lm -ldl -lpthread" ;; MINGW*|MSYS*|CYGWIN*) libs="-lshell32" ;; *) libs="-lm" ;; esac
fail=0

build() { # $1 = output, rest = extra flags
  o=$1; shift
  # shellcheck disable=SC2086
  "$cc" -std=c11 -fwrapv -ffp-contract=off -O2 -DBYN_DEBUG -w "$@" tests/float/engine/engine.c -o "$o" $libs \
    > "$o.build.log" 2>&1 || { echo "engine.sh: build failed: $o.build.log" >&2; exit 2; }
}
build "$out/engine"
build "$out/engine-portable" -DBYN_FP_PORTABLE_MUL

result() { # $1 = step log: prints its count lines, records a failure
  grep -E '^[a-z0-9-]+: [0-9]+ diffs / [0-9]+ checks$' "$1" || { echo "engine.sh: no result in $1" >&2; exit 2; }
  if grep -Eq '^[a-z0-9-]+: [1-9][0-9]* diffs' "$1"; then
    fail=1; grep -Ev '^[a-z0-9-]+: [0-9]+ (diffs|cases)' "$1" | grep -v '^buffer: longest' | head -n 5
  fi
}

echo "== unit"
"$out/engine" unit > "$out/unit.log" 2>&1; [ $? -le 1 ] || { echo "engine.sh: unit crashed; $out/unit.log" >&2; exit 2; }
result "$out/unit.log"
echo "== unit (portable multiply)"
"$out/engine-portable" unit > "$out/unit-portable.log" 2>&1
[ $? -le 1 ] || { echo "engine.sh: unit (portable) crashed; $out/unit-portable.log" >&2; exit 2; }
result "$out/unit-portable.log"

echo "== logs"
"$out/engine" logs > "$out/logs.txt" || exit 2
awk '{ printf "%s %s\n", $1, $2 }' "$out/logs.txt" | awk '
  BEGIN { print "scale = 40; l2 = l(2); l10 = l(10); l43 = l(4/3)"
          print "define f(x) { auto s, r; s = scale; scale = 0; r = x / 1; scale = s; if (r > x) r = r - 1; return r }" }
  $1 == "log10pow2" { printf "print \"%s %s \", f(%s * l2 / l10), \"\\n\"\n", $1, $2, $2 }
  $1 == "log2pow10" { printf "print \"%s %s \", f(%s * l10 / l2), \"\\n\"\n", $1, $2, $2 }
  $1 == "skewed"    { printf "print \"%s %s \", f((%s * l2 - l43) / l10), \"\\n\"\n", $1, $2, $2 }' \
  | BC_LINE_LENGTH=0 bc -l > "$out/logs.want" || { echo "engine.sh: bc failed on logs" >&2; exit 2; }
n=$(wc -l < "$out/logs.txt" | tr -d ' ')
d=$(diff "$out/logs.txt" "$out/logs.want" | grep -c '^<')
echo "logs: $d diffs / $n checks"
[ "$d" = 0 ] || { fail=1; diff "$out/logs.txt" "$out/logs.want" | head -n 6; }

echo "== ivy"
"$out/engine" ivy tests/float/corpus/fpfmt-fixed.tsv > "$out/ivy.log" 2>&1
[ $? -le 1 ] || { echo "engine.sh: ivy crashed; $out/ivy.log" >&2; exit 2; }
result "$out/ivy.log"

# The inputs as `<type> <bits>`: the corpus, then the handoff's named values (F1.6) through the bc parse oracle.
inputs() {
  if [ $quick = 1 ]; then cat tests/float/corpus/curated.tsv; else cat tests/float/corpus/curated.tsv tests/float/corpus/generated.tsv; fi \
    | grep -v '^#' | awk -F '\t' '$3 != "" { print $1, $3 }'
  for t in f64 f32; do
    for v in 0 -0 0.125 123.1 -0.001 1e20 1e-100 1.7976931348623157e308 5e-324 3.4028235e38 1e-45; do printf '%s\t%s\n' "$t" "$v"; done
  done | sh tests/float/oracle/exact-parse.sh | awk -F '\t' '{ print $1, $3 }'
}

echo "== digits"
inputs | sort -u > "$out/inputs.txt"
"$out/engine" digits-cases < "$out/inputs.txt" > "$out/digits-cases.txt" || exit 2
# bc: the exact value m * 2^e2 times 10^n, rounded to an integer (ties to even), then laid out with n fractional digits
awk '{ printf "t = %s * 10^%s; if (%s >= 0) { q = t * 2^%s } else { b = 2^(-(%s)); q = t / b; r = t %% b; if (2 * r > b || (2 * r == b && q %% 2 == 1)) q = q + 1 }; print \"%s %s %s %s \", q, \"\\n\"\n", $4, $6, $5, $5, $5, $1, $2, $6, $3 }' \
  "$out/digits-cases.txt" | BC_LINE_LENGTH=0 bc > "$out/digits-q.txt" || { echo "engine.sh: bc failed on digits" >&2; exit 2; }
awk '{ q = $5; n = $3 + 0; while (length(q) < n + 1) q = "0" q
       s = n == 0 ? q : substr(q, 1, length(q) - n) "." substr(q, length(q) - n + 1)
       print $1, $2, $3, ($4 == 1 ? "-" : "") s }' "$out/digits-q.txt" > "$out/digits-want.txt"
"$out/engine" digits-check < "$out/digits-want.txt" > "$out/digits.log" 2>&1
[ $? -le 1 ] || { echo "engine.sh: digits crashed; $out/digits.log" >&2; exit 2; }
result "$out/digits.log"

echo "== digits-diff"
nd=$ndiff; [ $quick = 1 ] && nd=20000
"$out/engine" digits-diff "$nd" "$seed" < "$out/inputs.txt" > "$out/digits-diff.log" 2>&1
[ $? -le 1 ] || { echo "engine.sh: digits-diff crashed; $out/digits-diff.log" >&2; exit 2; }
result "$out/digits-diff.log"

if [ $all32 = 1 ]; then
  echo "== f32 (all 2^32 patterns, $jobs jobs)"
  size=$(( 4294967296 / jobs + 1 )); i=0; lo=0
  while [ $i -lt "$jobs" ]; do
    hi=$(( lo + size )); [ $hi -gt 4294967296 ] && hi=4294967296
    "$out/engine" f32 "$lo" "$hi" > "$out/f32-$i.log" 2>&1 &
    lo=$hi; i=$((i + 1))
  done
  wait
  cat "$out"/f32-*.log | awk '/^f32: [0-9]+ diffs/ { d += $2; n += $5; next } { print }
    END { printf "f32: %d diffs / %d checks\n", d, n }' > "$out/f32.log"
  result "$out/f32.log"
fi

exit $fail
