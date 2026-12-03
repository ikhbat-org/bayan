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
# `strace -fc` over a second build in an empty cache. A value that cannot be measured is `NA`.
#
#     bash bench/baseline.sh
#
# Environment: BAYAN_BIN (skip the bootstrap build and use this bayan; its size is still recorded),
# BENCH_BUILD (default scripts/bootstrap-build.sh; prints the bayan it built), BENCH_TMP (default tmp/bench),
# BENCH_RESULTS (default bench/results).
set -u

usage() { echo "usage: bash bench/baseline.sh   (environment: BAYAN_BIN, BENCH_BUILD, BENCH_TMP, BENCH_RESULTS)" >&2; }
case "${1:-}" in
    "") ;;
    -h|--help) usage; exit 0 ;;
    *) echo "bench/baseline.sh: unexpected argument '$1'" >&2; usage; exit 2 ;;
esac

root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root" || exit 1
T=${BENCH_TMP:-tmp/bench}
results=${BENCH_RESULTS:-bench/results}
commit=$(git rev-parse --short HEAD 2>/dev/null || echo nogit)
W="$T/baseline-$commit-$$"
# docs/memory-leaks.md rule 7: a killed run never reaches its trap, so work dirs older than 24 h are swept on start.
[ -d "$T" ] && find "$T" -mindepth 1 -maxdepth 1 -name 'baseline-*' -mmin +1440 -exec rm -rf {} + 2>/dev/null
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
# bootstrap needs); `.fs` because the self-hosted sources read files.
mkdir -p "$W/sh/src/app"
cp src/semantics/*.byn "$W/sh/src/app/"
cp -R src/parser src/lexer "$W/sh/src/"
cat > "$W/sh/package.byn" <<'PKG'
Package {
    name: "local/bench-selfhost",
    version: "0.1.0",
    edition: 2027,
    kind: .app,
    capabilities: [.fs],
    deps: [],
    dist: Dist {
        targets: [.host],
        mode: .safe,
    },
}
PKG

case "$W" in /*|[A-Za-z]:*) export BAYAN_CACHE="$W/cache" ;; *) export BAYAN_CACHE="$PWD/$W/cache" ;; esac
mkdir -p "$BAYAN_CACHE"
clean=$(secs "$W/clean.log" "$bayan" build "$W/sh" -o "$W/sem") || { echo "bench/baseline.sh: clean build failed, see $W/clean.log" >&2; exit 1; }
printf '\ni32 benchTouch() {\n    return 0\n}\n' >> "$W/sh/src/app/bigint.byn"
rebuild=$(secs "$W/rebuild.log" "$bayan" build "$W/sh" -o "$W/sem2") || { echo "bench/baseline.sh: rebuild failed, see $W/rebuild.log" >&2; exit 1; }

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
timeflag=""
if [ -x /usr/bin/time ]; then case "$os" in Darwin) timeflag=-l ;; Linux) timeflag=-v ;; esac; fi
# timed <log> <cmd...>: wall seconds of the command under /usr/bin/time when there is one; its output into <log>,
# the time report into <log>.time.
timed() {
    local log=$1; shift
    if [ -n "$timeflag" ]; then secs "$log" /usr/bin/time "$timeflag" -o "$log.time" "$@"; else secs "$log" "$@"; fi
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
strace_counts() { # <cmd...>: "<total> <io>" syscall calls of `strace -fc`, or "NA NA" off Linux or without strace
    if [ "$os" != Linux ] || ! command -v strace >/dev/null 2>&1; then echo "NA NA"; return; fi
    strace -fc -o "$W/strace.txt" "$@" >/dev/null 2>&1 || { echo "NA NA"; return; }
    awk '$NF == "total" { t = $4 }
        $NF ~ /^(read|write|open|openat|close|lseek|pread64|pwrite64|readv|writev)$/ { io += $4 }
        END { if (t == "") print "NA NA"; else print t, io + 0 }' "$W/strace.txt"
}
tsv_rows=""
row() { # <name> <log> <out> <wall> <strace>: one TSV row
    tsv_rows="$tsv_rows$(printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s' "$commit" "$os" "$1" "$4" \
        "$(peak_kb "$2")" "$(text_bytes "$3")" "$(size "$3")" \
        "$(phase "$2" parse)" "$(phase "$2" check)" "$(phase "$2" emit)" "$(phase "$2" compile)" ${5% *} ${5#* })"$'\n'
}

aW=$(abs "$W")
rel="$aW/bayan-release"
wall=$(BAYAN_CACHE="$aW/cache-release" timed "$W/release.log" "$bayan" build --verbose --mode fast --package src -o "$rel" src/driver) ||
    { echo "bench/baseline.sh: release build of the compiler failed, see $W/release.log" >&2; exit 1; }
[ -x "$rel" ] || { echo "bench/baseline.sh: release build wrote no executable $rel" >&2; exit 1; }
row build_compiler "$W/release.log" "$rel" "$wall" "NA NA"
for p in hash parse; do
    wall=$(BAYAN_CACHE="$aW/cache-$p" timed "$W/$p.log" "$rel" build --verbose --mode fast "bench/programs/$p/main.byn" -o "$aW/prog-$p") ||
        { echo "bench/baseline.sh: build of bench/programs/$p failed, see $W/$p.log" >&2; exit 1; }
    st=$(BAYAN_CACHE="$aW/cache-strace-$p" strace_counts "$rel" build --mode fast "bench/programs/$p/main.byn" -o "$aW/prog-$p-strace")
    row "build_$p" "$W/$p.log" "$aW/prog-$p" "$wall" "$st"
done

tsv="$results/$commit-baseline.tsv"
[ -s "$tsv" ] || printf 'commit\tos\tworkload\twall_s\tpeak_rss_kb\ttext_bytes\tfile_bytes\tparse_s\tcheck_s\temit_s\tcompile_s\tstrace_syscalls\tstrace_io_syscalls\n' > "$tsv"
printf '%s' "$tsv_rows" >> "$tsv"
