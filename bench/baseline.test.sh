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
trap 'rm -rf "$d"' EXIT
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
# whose `--verbose` prints the driver's phase lines: the result file format. Under BYN_ALLOC_STATS_OUT it appends two
# counter lines, as two processes of a counter compiler would.
cat > "$d/stub" <<'STUB'
#!/bin/sh
out=""; v=0
while [ $# -gt 0 ]; do case "$1" in -o) out=$2; shift ;; --verbose) v=1 ;; esac; shift; done
[ -n "$out" ] && cp "$0" "$out" && chmod +x "$out"
[ -n "${STUB_CACHE_LOG:-}" ] && echo "$BAYAN_CACHE" >> "$STUB_CACHE_LOG"
[ -n "${STUB_CC_LOG:-}" ] && echo "${BAYAN_CC:-}" >> "$STUB_CC_LOG"
[ -n "${BYN_ALLOC_STATS_OUT:-}" ] && printf '10\t2000\t1500\t5\t640\n1\t100\t1600\t0\t0\n' >> "$BYN_ALLOC_STATS_OUT"
[ $v = 1 ] && printf '  parse      0.01s\n  check      0.02s\n  emit       0.03s\n  compile    from cache\n'
exit 0
STUB
chmod +x "$d/stub"
out=$(BAYAN_CC=mycc STUB_CC_LOG="$PWD/$d/cc-seen" BAYAN_BIN="$d/stub" BENCH_TMP="$d/t2" BENCH_RESULTS="$d/results2" bash bench/baseline.sh 2>&1)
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
hdr=$(printf 'commit\tos\tworkload\twall_s\tpeak_rss_kb\ttext_bytes\tfile_bytes\tparse_s\tcheck_s\temit_s\tcompile_s\tstrace_syscalls\tstrace_io_syscalls\talloc_calls\talloc_bytes\talloc_peak_bytes\tarena_calls\tarena_bytes')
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
# Pass 2: the counter compiler is built once with BAYAN_CC plus -DBYN_ALLOC_STATS; its lines are summed, peak the largest.
check "counter compiler built with -DBYN_ALLOC_STATS" "$(grep -c -x 'mycc -DBYN_ALLOC_STATS' "$d/cc-seen")" 1
check "alloc columns of every row" "$(sed 1d "$t" | cut -f14-18 | sort -u)" "$(printf '11\t2100\t1600\t5\t640')"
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
check "no tsv after a failed release build" "$(ls "$d/results5" | grep -c '\.tsv$')" 0
check "txt written before a failed release build" "$(ls "$d/results5" | grep -c -- '-baseline\.txt$')" 1

# A counter compiler that fails to build: a warning, NA alloc columns, and the run still exits 0.
cat > "$d/statsfail" <<'STUB'
#!/bin/sh
case "${BAYAN_CC:-}" in *BYN_ALLOC_STATS*) exit 1 ;; esac
while [ $# -gt 0 ]; do if [ "$1" = "-o" ]; then cp "$0" "$2"; fi; shift; done
exit 0
STUB
chmod +x "$d/statsfail"
err=$(BAYAN_BIN="$d/statsfail" BENCH_TMP="$d/t8" BENCH_RESULTS="$d/results8" bash bench/baseline.sh 2>&1 >/dev/null)
check "failed counter build exits 0" "$?" 0
check "failed counter build warns" "$(echo "$err" | grep -c '^bench/baseline.sh: warning: BYN_ALLOC_STATS build failed, see ')" 1
check "failed counter build gives NA alloc columns" "$(sed 1d "$d/results8/$(git rev-parse --short HEAD)-baseline.tsv" | cut -f14-18 | sort -u)" "$(printf 'NA\tNA\tNA\tNA\tNA')"

# A failing strace (uname says Linux, strace exits 1) gives ERR, not NA, and a warning; a time program that rejects
# `-o` gives NA peak RSS and a warning, not a failed build.
mkdir -p "$d/fakebin"
printf '#!/bin/sh\n[ "$1" = -s ] && { echo Linux; exit 0; }\nexec %s "$@"\n' "$(command -v uname)" > "$d/fakebin/uname"
printf '#!/bin/sh\nexit 1\n' > "$d/fakebin/strace"
printf '#!/bin/sh\nfor a in "$@"; do [ "$a" = -o ] && { echo "time: unknown option -o" >&2; exit 1; }; done\nexec "$@"\n' > "$d/fakebin/time"
chmod +x "$d/fakebin/uname" "$d/fakebin/strace" "$d/fakebin/time"
err=$(PATH="$PWD/$d/fakebin:$PATH" BENCH_TIME="$d/fakebin/time" BAYAN_BIN="$d/stub" BENCH_TMP="$d/t9" BENCH_RESULTS="$d/results9" bash bench/baseline.sh 2>&1 >/dev/null)
check "failing strace and time without -o exit 0" "$?" 0
t9="$d/results9/$(git rev-parse --short HEAD)-baseline.tsv"
check "failing strace gives ERR" "$(grep -E '	build_(hash|parse)	' "$t9" | cut -f12-13 | sort -u)" "$(printf 'ERR\tERR')"
check "failing strace warns" "$(echo "$err" | grep -c '^bench/baseline.sh: warning: strace failed, see ')" 2
check "time without -o gives NA peak RSS" "$(sed 1d "$t9" | cut -f5 | sort -u)" NA
check "time without -o warns" "$(echo "$err" | grep -c "^bench/baseline.sh: warning: '$d/fakebin/time -v -o' does not work")" 1

# --diff: the gate. Old and new rows differ by one column each; the limits are 5% (alloc_calls, alloc_bytes,
# text_bytes) and 10% (strace_io_syscalls); NA on both sides skips, any other non-numeric gated value fails; other
# columns only report.
diffrow() { # <workload> <wall> <text> <io> <calls> <bytes>
    printf 'c1\tLinux\t%s\t%s\t1000\t%s\t9000\t0.1\t0.1\t0.1\t1.0\t500\t%s\t%s\t%s\t7000\t50\t800\n' "$@"
}
{ printf '%s\n' "$hdr"; diffrow build_hash 1.00 1000 100 1000 10000; diffrow build_parse 1.00 2000 NA 50 500; } > "$d/old.tsv"
gate() { # <label> <expected exit> <new rows...>: --diff old.tsv against a new file of the rows
    printf '%s\n' "$hdr" > "$d/new.tsv"; shift 2; printf '%s\n' "$@" >> "$d/new.tsv"
    bash bench/baseline.sh --diff "$d/old.tsv" "$d/new.tsv" > "$d/gate.out" 2>&1
}
gate pass 0 "$(diffrow build_hash 9.00 1050 110 1050 10500)" "$(diffrow build_parse 0.50 2000 NA 50 500)"
check "--diff passes at the limits, with a slower wall time" "$?" 0
check "--diff reports the wall time" "$(grep -c -x "$(printf 'report\tLinux\tbuild_hash\twall_s\t1.00\t9.00\t+800.0%%')" "$d/gate.out")" 1
check "--diff skips a column NA on both sides" "$(grep -c -x "$(printf 'skip\tLinux\tbuild_parse\tstrace_io_syscalls\tNA\tNA\t-')" "$d/gate.out")" 1
gate lost 1 "$(diffrow build_hash 1.00 1000 100 NA NA)" "$(diffrow build_parse 1.00 2000 NA 50 500)"
check "--diff fails when a gated column turns NA" "$?" 1
check "--diff names the lost column" "$(grep '^worse' "$d/gate.out" | cut -f4 | tr '\n' ' ')" "alloc_calls alloc_bytes "
gate gained 1 "$(diffrow build_hash 1.00 1000 100 1000 10000)" "$(diffrow build_parse 1.00 2000 400 50 500)"
check "--diff fails when the baseline has NA and the new run a number" "$?" 1
gate err 1 "$(diffrow build_hash 1.00 1000 ERR 1000 10000)" "$(diffrow build_parse 1.00 2000 NA 50 500)"
check "--diff fails on ERR" "$?" 1
for col in "text_bytes 1051 100 1000 10000" "strace_io_syscalls 1000 111 1000 10000" "alloc_calls 1000 100 1051 10000" "alloc_bytes 1000 100 1000 10501"; do
    set -- $col
    gate "$1" 1 "$(diffrow build_hash 1.00 "$2" "$3" "$4" "$5")" "$(diffrow build_parse 1.00 2000 NA 50 500)"
    check "--diff fails on $1" "$?" 1
    check "--diff names $1" "$(grep '^worse' "$d/gate.out" | cut -f2-4)" "$(printf 'Linux\tbuild_hash\t%s' "$1")"
done
gate rows 0 "$(diffrow build_new 1.00 1000 100 1000 10000)" "$(diffrow build_parse 1.00 2000 NA 50 500)"
check "--diff passes rows in one file only" "$?" 0
check "--diff lists them" "$(grep '^only-' "$d/gate.out" | cut -f1,3 | tr '\t\n' ' ')" "only-new build_new only-old build_hash "
bash bench/baseline.sh --diff "$d/old.tsv" "$d/missing.tsv" >/dev/null 2>&1
check "--diff with a missing file exits 2" "$?" 2
bash bench/baseline.sh --diff "$d/old.tsv" >/dev/null 2>&1
check "--diff with one file exits 2" "$?" 2

# A bayan that fails every `--mode` build: the txt of the earlier builds is still written, and the run exits non-zero.
cat > "$d/modefail" <<'STUB'
#!/bin/sh
for a in "$@"; do [ "$a" = --mode ] && exit 1; done
while [ $# -gt 0 ]; do if [ "$1" = "-o" ]; then cp "$0" "$2"; fi; shift; done
exit 0
STUB
chmod +x "$d/modefail"
BAYAN_BIN="$d/modefail" BENCH_TMP="$d/t6" BENCH_RESULTS="$d/results6" bash bench/baseline.sh >/dev/null 2>&1
check "failed --mode builds exit non-zero" "$([ $? -ne 0 ] && echo yes || echo no)" yes
f6="$d/results6/$(git rev-parse --short HEAD)-baseline.txt"
check "txt written before the --mode builds" "$(grep -c -E '^(clean_build_selfhost_seconds|rebuild_one_file_seconds|size bayan) ' "$f6" 2>/dev/null)" 3
# docs/memory-leaks.md rule 7: a failed run keeps only its logs, a successful one nothing.
check "failed run keeps only its logs" "$(ls "$d"/t6/baseline-*/ | grep -v -c '\.log$')" 0
check "failed run keeps the release log" "$(ls "$d"/t6/baseline-*/release.log 2>/dev/null | wc -l | tr -d ' ')" 1
mkdir -p "$d/t7/baseline-stale/sub" "$d/t7/baseline-fresh" "$d/t7/baseline-running/cache"
touch -t 202001010000 "$d/t7/baseline-stale/sub" "$d/t7/baseline-stale" "$d/t7/baseline-running"
touch "$d/t7/baseline-running/cache/new.log"
touch -t 202001010000 "$d/t7/baseline-running/cache"
BAYAN_BIN="$d/stub" BENCH_TMP="$d/t7" BENCH_RESULTS="$d/results7" bash bench/baseline.sh >/dev/null 2>&1
check "successful run exits 0" "$?" 0
check "successful run removes its work dir" "$(ls "$d/t7" | grep -v -c -E '^baseline-(stale|fresh|running)$')" 0
check "a work dir older than 24 h is swept" "$([ -e "$d/t7/baseline-stale" ] && echo yes || echo no)" no
check "a recent work dir is kept" "$([ -e "$d/t7/baseline-fresh" ] && echo yes || echo no)" yes
check "an old work dir with a recent file inside is kept" "$([ -e "$d/t7/baseline-running" ] && echo yes || echo no)" yes

# bench/micro and runner --diff need a current bayan: BAYAN_TEST_BIN, else the bootstrap build, else BAYAN_EXE.
# Finding none of them is a failure, not a skip, and so is a set BAYAN_TEST_BIN that is not executable;
# BENCH_SKIP_BAYAN=1 skips on purpose.
mb0=${BAYAN_TEST_BIN:-tmp/bootstrap-build/bayan-stage1}; mb=$mb0
if [ -n "${BAYAN_TEST_BIN:-}" ] && [ ! -x "$BAYAN_TEST_BIN" ]; then
    check "BAYAN_TEST_BIN ($BAYAN_TEST_BIN) is executable" "no" "yes"
    mb=""
fi
[ -n "$mb" ] && [ ! -x "$mb" ] && [ -z "${BAYAN_TEST_BIN:-}" ] && mb=${BAYAN_EXE:-}
if [ -n "$mb" ] && [ -x "$mb" ]; then
    # A stale bayan-bench-micro-* dir in $TMPDIR (a killed run's) is swept at start; a recent one is kept.
    mkdir -p "$d/tmpdir/bayan-bench-micro-1" "$d/tmpdir/bayan-bench-micro-2"
    touch -t 202001010000 "$d/tmpdir/bayan-bench-micro-1/lines.txt" "$d/tmpdir/bayan-bench-micro-1"
    out=$(TMPDIR="$PWD/$d/tmpdir" "$mb" run bench/micro/main.byn -- --dir "$d/no-such-dir" 2>"$d/micro.err")
    check "micro with an unwritable dir exits non-zero" "$([ $? -ne 0 ] && echo yes || echo no)" yes
    check "micro prints no buffered_io line" "$(echo "$out" | grep -c '^buffered_io')" 0
    check "micro names the path" "$(grep -c "$d/no-such-dir/lines.txt" "$d/micro.err")" 1
    check "micro sweeps a stale dir and keeps a recent one" "$(ls "$d/tmpdir" | tr '\n' ' ')" "bayan-bench-micro-2 "
    mkdir -p "$d/taken"; echo mine > "$d/taken/lines.txt"
    "$mb" run bench/micro/main.byn -- --dir "$d/taken" >/dev/null 2>"$d/micro2.err"
    check "micro refuses a --dir that holds lines.txt" "$?" 2
    check "micro leaves that lines.txt alone" "$(cat "$d/taken/lines.txt")" mine
    "$mb" run tools/bench/runner.byn -- --warmup 0 --runs 1 -- sh -c 'exit 2' >/dev/null 2>"$d/child.err"
    check "runner exits 4 when the child fails, even with its code 2" "$?" 4
    check "runner names the child's code" "$(grep -c "exited 2" "$d/child.err")" 1
    : > "$d/empty.tsv"
    printf 'a\t100\t5\t10\n' > "$d/new.tsv"
    "$mb" run tools/bench/runner.byn -- --diff "$d/empty.tsv" "$d/new.tsv" --max-pct 10 >/dev/null 2>"$d/diff.err"
    check "runner --diff on an empty file exits 3" "$?" 3
    check "runner --diff names the bad file" "$(grep -c "runner: \`$d/empty.tsv\`: " "$d/diff.err")" 1
elif [ -n "${BAYAN_TEST_BIN:-}" ]; then
    : # failed above: a set BAYAN_TEST_BIN is not executable
elif [ "${BENCH_SKIP_BAYAN:-}" = 1 ]; then
    echo "skip bench/micro and runner --diff checks: BENCH_SKIP_BAYAN=1"
else
    check "a bayan for the micro and runner checks ($mb0, BAYAN_EXE)" "missing" "present"
fi

printf '#!/bin/sh\n[ "$1" = --out ] && echo "%s/stub"\n' "$PWD/$d" > "$d/okbuild"
(unset BAYAN_BIN; BENCH_BUILD="$d/okbuild" BENCH_TMP="$d/t4" BENCH_RESULTS="$d/results4" bash bench/baseline.sh >/dev/null 2>&1)
check "the bootstrap-built bayan is used" "$?" 0

# An absolute BENCH_TMP is used as is: its cache lands under it and nothing is created at $PWD$PWD/$d.
touch "$d/marker"; sleep 1
STUB_CACHE_LOG="$PWD/$d/cache-seen" BAYAN_BIN="$d/stub" BENCH_TMP="$PWD/$d/abs" BENCH_RESULTS="$d/results3" bash bench/baseline.sh >/dev/null 2>&1
check "absolute BENCH_TMP exits 0" "$?" 0
check "cache under the absolute BENCH_TMP" "$(grep -c -E "^$PWD/$d/abs/baseline-[^/]+/cache\$" "$d/cache-seen")" 5
top=${PWD#/}; top=${top%%/*}
check "no new top-level '$top' from a doubled path" "$(find . -maxdepth 1 -name "$top" -newer "$d/marker" -print | wc -l | tr -d ' ')" 0
check "nothing created at the doubled path" "$([ -e "$PWD$PWD/$d" ] && echo yes || echo no)" no
exit $fail
