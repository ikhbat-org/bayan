#!/usr/bin/env bash
# Tests for bench/baseline.sh: usage and failure paths.
set -u
root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root" || exit 1
fail=0
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: expected '$3', got '$2'"; fail=1; fi; }

bash bench/baseline.sh --bogus >/dev/null 2>&1; check "unknown argument exits 2" "$?" 2
bash bench/baseline.sh --help >/dev/null 2>&1; check "--help exits 0" "$?" 0

d="tmp/bench-test-baseline-$$"
mkdir -p "$d"
BAYAN_BIN="$d/missing" BENCH_TMP="$d/t" BENCH_RESULTS="$d/results" bash bench/baseline.sh >/dev/null 2>&1
check "missing bayan exits 1" "$?" 1
printf '#!/bin/sh\nexit 1\n' > "$d/bayan"
chmod +x "$d/bayan"
BAYAN_BIN="$d/bayan" BENCH_TMP="$d/t" BENCH_RESULTS="$d/results" bash bench/baseline.sh >/dev/null 2>&1
check "failing clean build exits 1" "$?" 1
check "no result file after a failure" "$(ls "$d/results" | wc -l | tr -d ' ')" 0

# An unset BAYAN_BIN builds with BENCH_BUILD (scripts/bootstrap-build.sh): a failed build exits 1 and says so.
printf '#!/bin/sh\necho "stage 1 failed" >&2\nexit 1\n' > "$d/failbuild"
err=$(unset BAYAN_BIN; BENCH_BUILD="$d/failbuild" BENCH_TMP="$d/t" BENCH_RESULTS="$d/results" bash bench/baseline.sh 2>&1 >/dev/null)
check "failed bootstrap build exits 1" "$?" 1
check "failed bootstrap build is reported" "$(echo "$err" | grep -c '^bench/baseline.sh: bootstrap build failed, see ')" 1

# A stub bayan whose `build ... -o <out>` copies itself to <out> (so the release compiler it builds runs too) and
# whose `--verbose` prints the driver's phase lines: the result file format.
cat > "$d/stub" <<'STUB'
#!/bin/sh
out=""; v=0
while [ $# -gt 0 ]; do case "$1" in -o) out=$2; shift ;; --verbose) v=1 ;; esac; shift; done
[ -n "$out" ] && cp "$0" "$out" && chmod +x "$out"
[ $v = 1 ] && printf '  parse      0.01s\n  check      0.02s\n  emit       0.03s\n  compile    from cache\n'
exit 0
STUB
chmod +x "$d/stub"
out=$(BAYAN_BIN="$d/stub" BENCH_TMP="$d/t2" BENCH_RESULTS="$d/results2" bash bench/baseline.sh 2>&1)
check "run with a stub bayan exits 0" "$?" 0
f="$d/results2/$(git rev-parse --short HEAD)-baseline.txt"
check "result file equals the printed lines" "$(cat "$f")" "$out"
check "header names the commit" "$(sed -n 1p "$f" | grep -c "^bayan baseline $(git rev-parse --short HEAD) ")" 1
check "clean build line" "$(grep -c -E '^clean_build_selfhost_seconds [0-9]+\.[0-9]+$' "$f")" 1
check "rebuild line" "$(grep -c -E '^rebuild_one_file_seconds [0-9]+\.[0-9]+$' "$f")" 1
check "bayan size line" "$(grep -c -E '^size bayan [0-9]+$' "$f")" 1
check "three golden size lines" "$(grep -c -E '^size golden [a-z-]+ [0-9]+$' "$f")" 3
# Plan 025 pass 1 and 3: <commit>-baseline.tsv, one header and a row per build (release compiler, hash, parse).
t="$d/results2/$(git rev-parse --short HEAD)-baseline.tsv"
hdr=$(printf 'commit\tos\tworkload\twall_s\tpeak_rss_kb\ttext_bytes\tfile_bytes\tparse_s\tcheck_s\temit_s\tcompile_s\tstrace_syscalls\tstrace_io_syscalls')
check "tsv header" "$(sed -n 1p "$t")" "$hdr"
if [ "$(uname -s)" = Linux ] && command -v strace >/dev/null 2>&1; then st='[0-9]+\t[0-9]+'; else st='NA\tNA'; fi
for w in build_compiler build_hash build_parse; do
    check "tsv row $w" "$(grep -c -E "^$(git rev-parse --short HEAD)	$(uname -s)	$w	[0-9]+\.[0-9]+	([0-9]+|NA)	([0-9]+|NA)	[0-9]+	0\.01	0\.02	0\.03	NA	" "$t")" 1
done
check "strace columns of the program rows" "$(grep -E '	build_(hash|parse)	' "$t" | cut -f12-13 | grep -c -E "^$st$")" 2
check "strace columns of the compiler row are NA" "$(grep '	build_compiler	' "$t" | cut -f12-13)" "NA	NA"
if [ -x /usr/bin/time ] && [ "$(uname -s)" = Darwin -o "$(uname -s)" = Linux ]; then
    check "peak RSS measured" "$(sed 1d "$t" | cut -f5 | grep -c -E '^[0-9]+$')" 3
fi
check "the stub (a script) has no size text" "$(sed 1d "$t" | cut -f6 | sort -u)" NA
BAYAN_BIN="$d/stub" BENCH_TMP="$d/t2" BENCH_RESULTS="$d/results2" bash bench/baseline.sh >/dev/null 2>&1
check "a second run appends rows under one header" "$(grep -c '^commit	' "$t") $(sed 1d "$t" | wc -l | tr -d ' ')" "1 6"

# A release build that fails: exit 1, named, and no tsv.
cat > "$d/relfail" <<'STUB'
#!/bin/sh
for a in "$@"; do [ "$a" = src/driver ] && exit 1; done
while [ $# -gt 0 ]; do if [ "$1" = "-o" ]; then cp "$0" "$2"; fi; shift; done
exit 0
STUB
chmod +x "$d/relfail"
err=$(BAYAN_BIN="$d/relfail" BENCH_TMP="$d/t5" BENCH_RESULTS="$d/results5" bash bench/baseline.sh 2>&1 >/dev/null)
check "failed release build exits 1" "$?" 1
check "failed release build is reported" "$(echo "$err" | grep -c '^bench/baseline.sh: release build of the compiler failed, see ')" 1
check "no tsv after a failed release build" "$(ls "$d/results5" | wc -l | tr -d ' ')" 0

printf '#!/bin/sh\n[ "$1" = --out ] && echo "%s/stub"\n' "$PWD/$d" > "$d/okbuild"
(unset BAYAN_BIN; BENCH_BUILD="$d/okbuild" BENCH_TMP="$d/t4" BENCH_RESULTS="$d/results4" bash bench/baseline.sh >/dev/null 2>&1)
check "the bootstrap-built bayan is used" "$?" 0

# An absolute BENCH_TMP is used as is: its cache lands under it and nothing is created at $PWD$PWD/$d.
touch "$d/marker"; sleep 1
BAYAN_BIN="$d/stub" BENCH_TMP="$PWD/$d/abs" BENCH_RESULTS="$d/results3" bash bench/baseline.sh >/dev/null 2>&1
check "absolute BENCH_TMP exits 0" "$?" 0
check "cache under the absolute BENCH_TMP" "$(ls -d "$d"/abs/baseline-*/cache 2>/dev/null | wc -l | tr -d ' ')" 1
top=${PWD#/}; top=${top%%/*}
check "no new top-level '$top' from a doubled path" "$(find . -maxdepth 1 -name "$top" -newer "$d/marker" -print | wc -l | tr -d ' ')" 0
check "nothing created at the doubled path" "$([ -e "$PWD$PWD/$d" ] && echo yes || echo no)" no
exit $fail
