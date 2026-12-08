#!/usr/bin/env bash
# Plan 023 step 1: generate <count> cases from <seed> with region-gen.byn and `check` each alone.
#
# Usage: tools/fuzz/region-gen-check.sh <bayan> <seed> <count> [--tasks|region|narrowing|generators]
#
# Cases go to tmp/fuzz/<seed>/case-NNNN/main.byn (tmp/fuzz/<family>-<seed>/ for a non-region family), each with its
# check output in check.log beside it. The generator runs twice and the two outputs must be byte-identical. Prints
# counts only: cases, accepted (no diagnostic), rejected per expected code, and other-code failures (any other
# diagnostic or a check failure without one) with the first failing case path. Expected codes: region BYN3001-BYN3007;
# narrowing BYN2202, BYN2211, BYN2740 and the codes the diag/narrow* and diag/if-let* cases use (BYN2246, warnings
# BYN2248, BYN2311); generators BYN2840-BYN2849. `note` and `hint` lines (style, e.g. BYN1072, BYN1080) are not
# diagnostics here: only `error` and `warning` lines count. Exits 1 on any other-code failure or a byte difference.
# Bash 3.2 safe.
#
# Plan 023 step 5: --tasks is the region family with the task functions added (cases in tmp/fuzz/<seed>-tasks);
# BYN3217 and BYN3220 count as region codes too.
set -u
if [ $# -ne 3 ] && [ $# -ne 4 ]; then
    echo "usage: $0 <bayan> <seed> <count> [--tasks|region|narrowing|generators]" >&2
    exit 2
fi
bayan=$1
seed=$2
count=$3
family=${4:-region}
tasks=""
if [ "$family" = "--tasks" ]; then family=region; tasks=--tasks; fi
case $bayan in /*) ;; *) bayan="$PWD/$bayan" ;; esac
case $family in
    region) out="$PWD/tmp/fuzz/$seed$([ -n "$tasks" ] && echo -tasks)" ;;
    narrowing|generators) out="$PWD/tmp/fuzz/$family-$seed" ;;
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
                region:BYN300[1-7]) echo "$c" >> "$codes" ;;
                region:BYN3217|region:BYN3220) if [ -n "$tasks" ]; then echo "$c" >> "$codes"; else bad=1; fi ;;
                narrowing:BYN2202|narrowing:BYN2211|narrowing:BYN2740|narrowing:BYN2246|narrowing:BYN2248|narrowing:BYN2311) echo "$c" >> "$codes" ;;
                generators:BYN284[0-9]) echo "$c" >> "$codes" ;;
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
