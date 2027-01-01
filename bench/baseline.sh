#!/usr/bin/env bash
# bench/baseline.sh: clean build time of the self-hosted compiler (src/semantics, built by the bootstrap
# bayan with an empty BAYAN_CACHE), rebuild time after a one-file change (on a copy), and binary sizes of
# `bayan` and three goldens built by it. Writes bench/results/<commit>-baseline.txt. Not a CI gate. The work dir
# <BENCH_TMP>/baseline-<commit>-<pid> is removed on exit; after a failure only the logs the message names are kept.
#
# Plan 025 pass 1 and pass 3: the bayan above builds a release compiler (`--mode fast`, src/driver), which builds
# bench/programs/hash and parse (`--mode fast`). For each of the three builds, one row is appended to
# bench/results/<commit>-baseline.tsv (header written when the file is new): wall seconds, peak RSS in KB
# (`/usr/bin/time -l` on macOS, `-v` on Linux), `size` text and file bytes of the output, the driver's
# parse/check/emit/compile seconds from `--verbose`, and, on Linux with strace, the total and I/O syscall counts of
# `strace -fc` over a second build in an empty cache. A value that cannot be measured is `NA`; a strace that fails
# gives `ERR` in both strace columns and a warning on stderr. `text_bytes` is the first column of `size`: the `.text`
# section (Berkeley format) on Linux, the whole page-aligned `__TEXT` segment on macOS, so the two do not compare.
# Peak RSS is `NA` when the time program is missing or rejects `-o`.
#
# Plan 025 pass 2: the release compiler builds a second compiler with BAYAN_CC="${BAYAN_CC:-cc} -DBYN_ALLOC_STATS" (the
# driver has no C flags option; the words of BAYAN_CC after the first go to the C compiler), whose runtime counts
# allocations. That compiler reruns the three builds (build_compiler: src/driver) with BYN_ALLOC_STATS_OUT set, and the
# lines its processes append are summed (peak: the largest) into alloc_calls, alloc_bytes, alloc_peak_bytes,
# arena_calls and arena_bytes. A failed counter build or run gives `NA` there and a warning; the run goes on.
#
#     bash bench/baseline.sh
#     bash bench/baseline.sh --diff <old.tsv> <new.tsv>
#
# --diff: the gate over two such TSV files, rows matched by os and workload (the last row of a pair wins). It fails
# (exit 1) when alloc_calls, alloc_bytes or text_bytes is more than 5% higher, or strace_io_syscalls more than 10%;
# a gated column that is NA on both sides is skipped; any other non-numeric value (NA or ERR on one side, ERR on both,
# a column missing from the old file) fails it, so a lost measurement cannot turn the gate off quietly (a new column
# needs a rebaseline). Every other numeric column is
# printed as `report` and never fails. Lines: `<worse|ok|skip|report>\t<os>\t<workload>\t<column>\t<old>\t<new>\t<change>`,
# and `only-old` or `only-new\t<os>\t<workload>` for a row in one file only (not a failure). Exit 2 on a usage error or a
# file that cannot be read or has no os and workload columns.
#
# Environment: BAYAN_BIN (skip the bootstrap build and use this bayan; its size is still recorded),
# BENCH_BUILD (default scripts/bootstrap-build.sh; prints the bayan it built), BENCH_TMP (default tmp/bench),
# BENCH_RESULTS (default bench/results), BENCH_TIME (default /usr/bin/time), BAYAN_CC (pass 2's C compiler, default cc).
set -u

usage() {
    echo "usage: bash bench/baseline.sh   (environment: BAYAN_BIN, BENCH_BUILD, BENCH_TMP, BENCH_RESULTS, BENCH_TIME, BAYAN_CC)" >&2
    echo "       bash bench/baseline.sh --diff <old.tsv> <new.tsv>" >&2
}

# diff_tsv <old> <new>: the --diff gate described above.
diff_tsv() {
    local f
    for f in "$1" "$2"; do
        [ -f "$f" ] && [ -r "$f" ] || { echo "bench/baseline.sh: cannot read '$f'" >&2; return 2; }
        head -n 1 "$f" | tr '\t' '\n' | grep -qx os && head -n 1 "$f" | tr '\t' '\n' | grep -qx workload ||
            { echo "bench/baseline.sh: '$f' has no os and workload columns in its header" >&2; return 2; }
    done
    awk -F'\t' '
        function num(v) { return v ~ /^[0-9]+(\.[0-9]+)?$/ }
        FNR == 1 { side = ++files == 1 ? "o" : "n"; nc[side] = NF
            for (i = 1; i <= NF; i++) { name[side, i] = $i; at[side, $i] = i }
            next }
        $0 == "" { next }
        { k = $at[side, "os"] SUBSEP $at[side, "workload"]
          if (!((side, k) in seen)) { seen[side, k] = 1; order[side, ++n[side]] = k }
          for (i = 1; i <= nc[side]; i++) val[side, k, name[side, i]] = $i }
        END {
            lim["alloc_calls"] = 5; lim["alloc_bytes"] = 5; lim["text_bytes"] = 5; lim["strace_io_syscalls"] = 10
            bad = 0
            for (j = 1; j <= n["n"]; j++) {
                k = order["n", j]; split(k, ow, SUBSEP)
                if (!(("o", k) in seen)) { print "only-new\t" ow[1] "\t" ow[2]; continue }
                for (i = 1; i <= nc["n"]; i++) {
                    c = name["n", i]
                    if (c == "commit" || c == "os" || c == "workload") continue
                    nv = val["n", k, c]; ov = (("o", c) in at) ? val["o", k, c] : "NA"
                    if (!num(ov) || !num(nv)) {
                        if (!(c in lim)) continue
                        st = ov == "NA" && nv == "NA" ? "skip" : "worse"; if (st == "worse") bad = 1
                        print st "\t" ow[1] "\t" ow[2] "\t" c "\t" ov "\t" nv "\t-"; continue }
                    ch = ov == 0 ? (nv == 0 ? "+0.0%" : "was 0") : sprintf("%+.1f%%", (nv - ov) * 100 / ov)
                    if (!(c in lim)) { print "report\t" ow[1] "\t" ow[2] "\t" c "\t" ov "\t" nv "\t" ch; continue }
                    if ((nv - ov) * 100 > lim[c] * ov) { st = "worse"; bad = 1 } else st = "ok"
                    print st "\t" ow[1] "\t" ow[2] "\t" c "\t" ov "\t" nv "\t" ch
                }
            }
            for (j = 1; j <= n["o"]; j++) {
                k = order["o", j]; split(k, ow, SUBSEP)
                if (!(("n", k) in seen)) print "only-old\t" ow[1] "\t" ow[2]
            }
            exit bad
        }' "$1" "$2"
}

case "${1:-}" in
    "") ;;
    -h|--help) usage; exit 0 ;;
    --diff) [ $# -eq 3 ] || { echo "bench/baseline.sh: --diff takes two files" >&2; usage; exit 2; }
        diff_tsv "$2" "$3"; exit $? ;;
    *) echo "bench/baseline.sh: unexpected argument '$1'" >&2; usage; exit 2 ;;
esac

root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root" || exit 1
T=${BENCH_TMP:-tmp/bench}
results=${BENCH_RESULTS:-bench/results}
commit=$(git rev-parse --short HEAD 2>/dev/null || echo nogit)
W="$T/baseline-$commit-$$"
# docs/memory-leaks.md rule 7: a killed run never reaches its trap, so a work dir in which nothing (the dir or anything
# under it) was modified for 24 h is swept on start; a running job keeps writing logs and caches into its own.
if [ -d "$T" ]; then
    for old in "$T"/baseline-*; do
        [ -d "$old" ] && [ -z "$(find "$old" -mmin -1440 -print 2>/dev/null | head -n 1)" ] && rm -rf "$old"
    done
fi
mkdir -p "$W" "$results"
# On exit the work dir goes; after a failure only its top-level *.log files (the ones the messages name) stay.
cleanup() {
    if [ "$1" = 0 ]; then rm -rf "$W"; return; fi
    find "$W" -mindepth 1 -maxdepth 1 ! -name '*.log' -exec rm -rf {} + 2>/dev/null
    rmdir "$W" 2>/dev/null
}
trap 'cleanup $?' EXIT

bayan=${BAYAN_BIN:-}
if [ -z "$bayan" ]; then
    bayan=$(bash "${BENCH_BUILD:-scripts/bootstrap-build.sh}" --out "$W/build" 2>"$W/build.log" | tail -1)
    [ -x "$bayan" ] || { echo "bench/baseline.sh: bootstrap build failed, see $W/build.log" >&2; exit 1; }
fi
[ -x "$bayan" ] || { echo "bench/baseline.sh: no executable bayan at $bayan" >&2; exit 1; }
bayan=$(cd "$(dirname "$bayan")" && pwd)/$(basename "$bayan")

size() { wc -c < "$1" | tr -d ' '; }
secs() { # <log> <cmd...>: wall seconds of the command, its output into <log>
    local log=$1 TIMEFORMAT=%R t; shift
    t=$( { time "$@" >"$log" 2>&1; } 2>&1 ) || return 1
    echo "$t"
}

# The compiler's package: semantics is the entry module, parser and lexer its siblings (the layout the
# bootstrap needs); name `local/bayan` and `memoryLimit: "16G"` match `src/package.byn`.
mkdir -p "$W/sh/src/app"
cp src/semantics/*.byn "$W/sh/src/app/"
cp -R src/parser src/lexer "$W/sh/src/"
cat > "$W/sh/package.byn" <<'PKG'
Package {
    name: "local/bayan",
    version: "0.1.0",
    edition: 2027,
    kind: .app,
    deps: [],
    memoryLimit: "16G",
    dist: Dist {
        targets: [.host],
        mode: .safe,
    },
}
PKG

case "$W" in /*|[A-Za-z]:*) export BAYAN_CACHE="$W/cache" ;; *) export BAYAN_CACHE="$PWD/$W/cache" ;; esac
mkdir -p "$BAYAN_CACHE"
clean=$(secs "$W/clean.log" "$bayan" build "$W/sh" -o "$W/sem") || { tail -n 40 "$W/clean.log" >&2; echo "bench/baseline.sh: clean build failed, see $W/clean.log" >&2; exit 1; }
printf '\ni32 benchTouch() {\n    return 0\n}\n' >> "$W/sh/src/app/bigint.byn"
rebuild=$(secs "$W/rebuild.log" "$bayan" build "$W/sh" -o "$W/sem2") || { tail -n 40 "$W/rebuild.log" >&2; echo "bench/baseline.sh: rebuild failed, see $W/rebuild.log" >&2; exit 1; }

goldens="arithmetic collection-copy collection-literals"
sizes=""
for g in $goldens; do
    mkdir -p "$W/g-$g"
    cp "tests/cases/run/$g.byn" "$W/g-$g/main.byn"
    "$bayan" build "$W/g-$g/main.byn" -o "$W/g-$g/out" >"$W/g-$g.log" 2>&1 || { echo "bench/baseline.sh: golden '$g' failed to build, see $W/g-$g.log" >&2; exit 1; }
    sizes="$sizes$(printf 'size golden %s %s' "$g" "$(size "$W/g-$g/out")")"$'\n'
done
# Written before the release builds below, so a failure there still leaves these lines.
{
    echo "bayan baseline $commit ($(uname -sm))"
    echo "clean_build_selfhost_seconds $clean"
    echo "rebuild_one_file_seconds $rebuild"
    echo "size bayan $(size "$bayan")"
    printf '%s' "$sizes"
} | tee "$results/$commit-baseline.txt"

# --- plan 025 pass 1 (release build, wall, peak RSS, size, phases) and pass 3 (strace, Linux only) ---
abs() { case "$1" in /*|[A-Za-z]:*) echo "$1" ;; *) echo "$PWD/$1" ;; esac; }
os=$(uname -s)
timebin=${BENCH_TIME:-/usr/bin/time}
timeflag=""
if [ -x "$timebin" ]; then case "$os" in Darwin) timeflag=-l ;; Linux) timeflag=-v ;; esac; fi
# A time program without `-o` (busybox) or the flag measures nothing: peak RSS is NA and the builds still run.
if [ -n "$timeflag" ] && ! { "$timebin" "$timeflag" -o "$W/probe.time" true >/dev/null 2>&1 && [ -f "$W/probe.time" ]; }; then
    echo "bench/baseline.sh: warning: '$timebin $timeflag -o' does not work; peak RSS is NA" >&2
    timeflag=""
fi
# timed <log> <cmd...>: wall seconds of the command under the time program when it works; its output into <log>,
# the time report into <log>.time.
timed() {
    local log=$1; shift
    if [ -n "$timeflag" ]; then secs "$log" "$timebin" "$timeflag" -o "$log.time" "$@"; else secs "$log" "$@"; fi
}
peak_kb() { # <log>.time: peak RSS in KB, or NA
    local v=""
    [ -f "$1.time" ] && case "$os" in
        Darwin) v=$(awk '/maximum resident set size/ { print int($1 / 1024); exit }' "$1.time") ;;
        Linux) v=$(awk -F': *' '/Maximum resident set size/ { print $2; exit }' "$1.time") ;;
    esac
    echo "${v:-NA}"
}
phase() { # <log> <phase>: the driver's `--verbose` seconds for the phase, or NA
    local v
    v=$(awk -v p="$2" '$1 == p && $2 ~ /^[0-9.]+s$/ { sub(/s$/, "", $2); print $2; exit }' "$1")
    echo "${v:-NA}"
}
text_bytes() { # first column of `size` (text on Linux, __TEXT on macOS), or NA
    local v=""
    command -v size >/dev/null 2>&1 && v=$(command size "$1" 2>/dev/null | awk 'NR == 2 { print $1 }')
    case "$v" in ''|*[!0-9]*) v=NA ;; esac
    echo "$v"
}
strace_counts() { # <cmd...>: "<total> <io>" syscall calls of `strace -fc`; "NA NA" off Linux or without strace,
    # "ERR ERR" and a warning when strace fails or reports no total.
    if [ "$os" != Linux ] || ! command -v strace >/dev/null 2>&1; then echo "NA NA"; return; fi
    strace -fc -o "$W/strace.txt" "$@" >"$W/strace.log" 2>&1 ||
        { echo "bench/baseline.sh: warning: strace failed, see $W/strace.log; strace columns ERR" >&2; echo "ERR ERR"; return; }
    awk '$NF == "total" { t = $4 }
        $NF ~ /^(read|write|open|openat|close|lseek|pread64|pwrite64|readv|writev)$/ { io += $4 }
        END { if (t == "") print "ERR ERR"; else print t, io + 0 }' "$W/strace.txt"
}
# alloc_counts <name> <cmd...>: pass 2, "<calls> <bytes> <peak> <arena calls> <arena bytes>" summed over the lines the
# counter compiler's processes append while running the command; NA each without one (a warning when the run fails).
alloc_counts() {
    local log="$W/stats-$1.log" out="$aW/stats-$1.tsv"; shift
    [ -n "$stats" ] || { echo "NA NA NA NA NA"; return; }
    BYN_ALLOC_STATS_OUT="$out" "$@" >"$log" 2>&1 ||
        { echo "bench/baseline.sh: warning: counted run failed, see $log; alloc columns NA" >&2; echo "NA NA NA NA NA"; return; }
    [ -f "$out" ] || { echo "NA NA NA NA NA"; return; }
    awk -F'\t' 'NF == 5 { n++; c += $1; b += $2; if ($3 > p) p = $3; ac += $4; ab += $5 }
        END { if (n) printf "%d %d %d %d %d\n", c, b, p, ac, ab; else print "NA NA NA NA NA" }' "$out"
}
tsv_rows=""
row() { # <name> <log> <out> <wall> <strace> <alloc>: one TSV row (<strace> and <alloc> are space-separated)
    tsv_rows="$tsv_rows$(printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s' "$commit" "$os" "$1" "$4" \
        "$(peak_kb "$2")" "$(text_bytes "$3")" "$(size "$3")" \
        "$(phase "$2" parse)" "$(phase "$2" check)" "$(phase "$2" emit)" "$(phase "$2" compile)" $5 $6)"$'\n'
}

aW=$(abs "$W")
rel="$aW/bayan-release"
wall=$(BAYAN_CACHE="$aW/cache-release" timed "$W/release.log" "$bayan" build --verbose --mode fast --package src -o "$rel" src/driver) ||
    { echo "bench/baseline.sh: release build of the compiler failed, see $W/release.log" >&2; exit 1; }
[ -x "$rel" ] || { echo "bench/baseline.sh: release build wrote no executable $rel" >&2; exit 1; }
# Pass 2: the counter compiler, built by the release one (whose embedded runtime has the counters).
stats="$aW/bayan-stats"
if ! BAYAN_CACHE="$aW/cache-stats" BAYAN_CFLAGS_EXTRA="${BAYAN_CFLAGS_EXTRA:+$BAYAN_CFLAGS_EXTRA }-DBYN_ALLOC_STATS" "$rel" build --mode fast --package src -o "$stats" src/driver \
        >"$W/stats.log" 2>&1 || [ ! -x "$stats" ]; then
    cp "$W/stats.log" "$results/$commit-stats.log" 2>/dev/null || true
    echo "bench/baseline.sh: warning: BYN_ALLOC_STATS build failed, see $results/$commit-stats.log; alloc columns NA" >&2
    stats=""
fi
al=$(BAYAN_CACHE="$aW/cache-stats-compiler" alloc_counts compiler "$stats" build --mode fast --package src -o "$aW/bayan-counted" src/driver)
row build_compiler "$W/release.log" "$rel" "$wall" "NA NA" "$al"
for p in hash parse; do
    wall=$(BAYAN_CACHE="$aW/cache-$p" timed "$W/$p.log" "$rel" build --verbose --mode fast "bench/programs/$p/main.byn" -o "$aW/prog-$p") ||
        { echo "bench/baseline.sh: build of bench/programs/$p failed, see $W/$p.log" >&2; exit 1; }
    st=$(BAYAN_CACHE="$aW/cache-strace-$p" strace_counts "$rel" build --mode fast "bench/programs/$p/main.byn" -o "$aW/prog-$p-strace")
    al=$(BAYAN_CACHE="$aW/cache-stats-$p" alloc_counts "$p" "$stats" build --mode fast "bench/programs/$p/main.byn" -o "$aW/prog-$p-counted")
    row "build_$p" "$W/$p.log" "$aW/prog-$p" "$wall" "$st" "$al"
done

tsv="$results/$commit-baseline.tsv"
[ -s "$tsv" ] || printf 'commit\tos\tworkload\twall_s\tpeak_rss_kb\ttext_bytes\tfile_bytes\tparse_s\tcheck_s\temit_s\tcompile_s\tstrace_syscalls\tstrace_io_syscalls\talloc_calls\talloc_bytes\talloc_peak_bytes\tarena_calls\tarena_bytes\n' > "$tsv"
printf '%s' "$tsv_rows" >> "$tsv"
