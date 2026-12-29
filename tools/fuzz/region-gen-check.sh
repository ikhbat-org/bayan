#!/usr/bin/env bash
# Plan 023 step 1: generate <count> cases from <seed> with region-gen.byn and `check` each alone.
#
# Usage: tools/fuzz/region-gen-check.sh <bayan> <seed> <count> [--tasks|region|narrowing|generators|fibers]
#        tools/fuzz/region-gen-check.sh <bayan> <seed> <count> --family fibers [--seeds <n>]
#
# Cases go to tmp/fuzz/<seed>/case-NNNN/main.byn (tmp/fuzz/<family>-<seed>/ for a non-region family), each with its
# check output in check.log beside it. The generator runs twice and the two outputs must be byte-identical. Prints
# counts only: cases, accepted (no diagnostic), rejected per expected code, and other-code failures (any other
# diagnostic or a check failure without one) with the first failing case path. Expected codes: region BYN3303, BYN3305, BYN3306, BYN3323, BYN3324, BYN3326, BYN3327;
# narrowing BYN2300, BYN2325, BYN2705 and the codes the diag/narrow* and diag/if-let* cases use (BYN2327, warnings
# BYN2921, BYN3901); generators BYN4704-BYN4708, BYN4714, BYN4715, BYN9213-BYN9215. `note` and `hint` lines (style, e.g. BYN1911, BYN1923) are not
# diagnostics here: only `error` and `warning` lines count. Exits 1 on any other-code failure or a byte difference.
# Bash 3.2 safe.
#
# Plan 023 step 5: --tasks is the region family with the task functions added (cases in tmp/fuzz/<seed>-tasks);
# BYN6213, BYN6214 and BYN6403 count as region codes too.
#
# Spec 027's interleaving fuzz: the fibers family (cases in tmp/fuzz/fibers-<seed>) is built, not checked: each case
# once through scripts/hardening/cc-wrap.sh with ASan+UBSan (build.log beside it), then run unseeded and with
# BAYAN_SCHED_SEED=1..<n> (--seeds, default 8), each under a 60 s timeout, its stdout and stderr in
# run-<seed>.out/.err beside it (run-0 is unseeded). A run fails on a sanitizer report, a timeout, an exit code or
# stdout unlike the unseeded run's, or a deadlock panic the unseeded run did not have; the unseeded run fails on a
# sanitizer report or a timeout. Each failing case is copied to tmp/ifz-findings/fibers-<seed>-case-NNNN with a
# line naming the seed and kind printed; a run output over 1 MiB is kept as its first and last 512 KiB around a
# `[... <n> bytes cut ...]` line. Prints counts: cases, compiled (the accept rate), runs, failures per kind.
# Exits 1 on any failure, a build failure or a byte difference.
# Disk (a 2,000-case run once filled 32 GB): after each case its build leaves the cache (<out>/cache/v1/programs; the
# runtime object stays) and a passing case's run outputs are removed. A build log or run output saying `No space left
# on device`, or under 64 MiB free under <out>, stops the run with exit 2 before the case is counted.
set -u
# Plan 033: the memory ceiling is off here (ASan+UBSan builds), so sanitizer overhead is not a failure.
export BAYAN_MAX_MEMORY=0
usage() {
    echo "usage: $0 <bayan> <seed> <count> [--tasks|region|narrowing|generators|fibers] [--family <f>] [--seeds <n>]" >&2
    exit 2
}
[ $# -ge 3 ] || usage
bayan=$1
seed=$2
count=$3
shift 3
family=region
tasks=""
seeds=8
while [ $# -gt 0 ]; do
    case $1 in
        --tasks) family=region; tasks=--tasks ;;
        --family) [ $# -ge 2 ] || usage; family=$2; shift ;;
        --seeds) [ $# -ge 2 ] || usage; seeds=$2; shift ;;
        region|narrowing|generators|fibers) family=$1 ;;
        *) usage ;;
    esac
    shift
done
case $bayan in /*) ;; *) bayan="$PWD/$bayan" ;; esac
case $family in
    region) out="$PWD/tmp/fuzz/$seed$([ -n "$tasks" ] && echo -tasks)" ;;
    narrowing|generators|fibers) out="$PWD/tmp/fuzz/$family-$seed" ;;
    *) echo "unknown family: $family" >&2; exit 2 ;;
esac
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out" "$out.again"
if ! "$bayan" run "$here/region-gen.byn" -- --family "$family" --seed "$seed" --count "$count" --out "$out" $tasks > "$out/gen.log" 2>&1; then
    echo "region-gen failed; see $out/gen.log" >&2
    exit 2
fi
if ! "$bayan" run "$here/region-gen.byn" -- --family "$family" --seed "$seed" --count "$count" --out "$out.again" $tasks > "$out.again/gen.log" 2>&1; then
    echo "region-gen failed; see $out.again/gen.log" >&2
    exit 2
fi
same=1
i=0
while [ "$i" -lt "$count" ]; do
    name=$(printf 'case-%04d/main.byn' "$i")
    if ! cmp -s "$out/$name" "$out.again/$name"; then
        same=0
        echo "byte difference: $out/$name" >&2
        break
    fi
    i=$((i + 1))
done
rm -rf "$out.again"

if [ "$family" = fibers ]; then
    to=$(command -v timeout || command -v gtimeout)
    if [ -z "$to" ]; then echo "no timeout command (coreutils)" >&2; exit 2; fi
    findings="$PWD/tmp/ifz-findings"
    wrap="$(cd "$here/../.." && pwd)/scripts/hardening/cc-wrap.sh"
    san="-O0 -fsanitize=address,undefined -fno-sanitize-recover=undefined"
    asan="detect_leaks=0:detect_stack_use_after_return=1:abort_on_error=0"
    sanre='ERROR: AddressSanitizer|runtime error:'
    stuck='which no running fiber can complete'
    compiled=0 runs=0 nbuild=0 nsan=0 ntime=0 nexit=0 nout=0 ndead=0 nfail=0
    firstbuild=""
    # nospace <files...>: true when one of them reports ENOSPC or <out>'s file system has under 64 MiB free
    nospace() {
        grep -qs 'No space left on device' "$@" && return 0
        free=$(df -Pk "$out" 2> /dev/null | awk 'NR == 2 { print $4 }')
        [ -n "$free" ] && [ "$free" -lt 65536 ]
    }
    stop() {
        echo "out of disk space under $out at case $i; stopping (free some space and rerun)" >&2
        exit 2
    }
    # keep <file> <dir>: a copy of <file> in <dir>, its middle cut past 1 MiB
    keep() {
        size=$(wc -c < "$1" | tr -d ' ')
        if [ "$size" -le 1048576 ]; then cp "$1" "$2/"; return; fi
        { head -c 524288 "$1"; printf '\n[... %s bytes cut ...]\n' $((size - 1048576)); tail -c 524288 "$1"; } > "$2/$(basename "$1")"
    }
    i=0
    while [ "$i" -lt "$count" ]; do
        dir=$(printf '%s/case-%04d' "$out" "$i")
        if ! (cd "$dir" && env BAYAN_CC="$wrap" HARDEN_CFLAGS="$san" BAYAN_CACHE="$out/cache" "$bayan" build main.byn -o exe > build.log 2>&1); then
            nospace "$dir/build.log" && stop
            rm -rf "$out/cache/v1/programs"
            nbuild=$((nbuild + 1))
            if [ -z "$firstbuild" ]; then firstbuild="$dir/main.byn"; fi
            i=$((i + 1))
            continue
        fi
        compiled=$((compiled + 1))
        bad=""
        s=0
        while [ "$s" -le "$seeds" ]; do
            v=$s
            [ "$s" -eq 0 ] && v=""
            (cd "$dir" && env BAYAN_SCHED_SEED="$v" ASAN_OPTIONS="$asan" UBSAN_OPTIONS=print_stacktrace=1 "$to" 60 ./exe > "run-$s.out" 2> "run-$s.err")
            rc=$?
            [ "$rc" -ne 0 ] || ! cmp -s "$dir/run-$s.out" "$dir/run-0.out" && nospace "$dir/run-$s.out" "$dir/run-$s.err" && stop
            runs=$((runs + 1))
            kind=""
            if grep -qE "$sanre" "$dir/run-$s.err"; then kind=sanitizer
            elif [ "$rc" -eq 124 ]; then kind=timeout
            elif [ "$s" -eq 0 ]; then rc0=$rc
            elif grep -q "$stuck" "$dir/run-$s.err" && ! grep -q "$stuck" "$dir/run-0.err"; then kind=deadlock
            elif [ "$rc" -ne "$rc0" ]; then kind=exit
            elif ! cmp -s "$dir/run-$s.out" "$dir/run-0.out"; then kind=stdout
            fi
            if [ -n "$kind" ]; then
                case $kind in
                    sanitizer) nsan=$((nsan + 1)) ;; timeout) ntime=$((ntime + 1)) ;; deadlock) ndead=$((ndead + 1)) ;;
                    exit) nexit=$((nexit + 1)) ;; stdout) nout=$((nout + 1)) ;;
                esac
                kept=$(printf '%s/fibers-%s-case-%04d' "$findings" "$seed" "$i")
                mkdir -p "$kept"
                cp "$dir/main.byn" "$kept/"
                for f in "$dir"/run-*.out "$dir"/run-*.err; do [ -f "$f" ] && keep "$f" "$kept"; done
                echo "finding: $kind under BAYAN_SCHED_SEED=${v:-unset}: $kept/main.byn"
                bad=1
                # An unseeded failure leaves nothing to compare the seeded runs with.
                [ "$s" -eq 0 ] && break
            fi
            s=$((s + 1))
        done
        [ -n "$bad" ] && nfail=$((nfail + 1))
        [ -n "$bad" ] || rm -f "$dir"/run-*.out "$dir"/run-*.err
        rm -f "$dir/exe"
        rm -rf "$out/cache/v1/programs"
        i=$((i + 1))
    done
    echo "family: fibers"
    echo "cases: $count"
    echo "byte-identical rerun: $([ "$same" -eq 1 ] && echo yes || echo no)"
    echo "compiled: $compiled"
    echo "build failures: $nbuild"
    echo "runs (unseeded and seeds 1..$seeds): $runs"
    echo "failing runs: sanitizer $nsan, timeout $ntime, deadlock $ndead, exit $nexit, stdout $nout"
    echo "failing cases: $nfail"
    if [ -n "$firstbuild" ]; then echo "first build failure: $firstbuild"; fi
    if [ "$nfail" -gt 0 ] || [ "$nbuild" -gt 0 ] || [ "$same" -eq 0 ]; then exit 1; fi
    exit 0
fi

codes="$out/codes.txt"
: > "$codes"
accepted=0
other=0
first=""
i=0
while [ "$i" -lt "$count" ]; do
    dir=$(printf '%s/case-%04d' "$out" "$i")
    (cd "$dir" && "$bayan" check main.byn > check.log 2>&1)
    rc=$?
    found=$(grep -oE '^(error|warning) BYN[0-9]+' "$dir/check.log" | awk '{print $2}' | sort -u)
    bad=0
    if [ -z "$found" ]; then
        if [ "$rc" -eq 0 ]; then accepted=$((accepted + 1)); else bad=1; fi
    else
        for c in $found; do
            case $family:$c in
                region:BYN3303|region:BYN3305|region:BYN3306|region:BYN3323|region:BYN3324|region:BYN3326|region:BYN3327) echo "$c" >> "$codes" ;;
                region:BYN6213|region:BYN6214|region:BYN6403) if [ -n "$tasks" ]; then echo "$c" >> "$codes"; else bad=1; fi ;;
                narrowing:BYN2300|narrowing:BYN2325|narrowing:BYN2705|narrowing:BYN2327|narrowing:BYN2921|narrowing:BYN3901) echo "$c" >> "$codes" ;;
                generators:BYN470[45678]|generators:BYN471[45]|generators:BYN921[345]) echo "$c" >> "$codes" ;;
                *) bad=1 ;;
            esac
        done
    fi
    if [ "$bad" -eq 1 ]; then
        other=$((other + 1))
        if [ -z "$first" ]; then first="$dir/main.byn"; fi
    fi
    i=$((i + 1))
done

echo "family: $family${tasks:+ (tasks)}"
echo "cases: $count"
echo "byte-identical rerun: $([ "$same" -eq 1 ] && echo yes || echo no)"
echo "accepted: $accepted"
rejected=$((count - accepted - other))
echo "rejected (>=1 expected code, no other code): $rejected"
sort "$codes" | uniq -c | while read -r n c; do echo "  $c: $n"; done
echo "other-code failures: $other"
if [ -n "$first" ]; then
    echo "first failing case: $first"
    exit 1
fi
if [ "$same" -eq 0 ]; then exit 1; fi
exit 0
