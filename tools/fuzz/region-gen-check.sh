#!/usr/bin/env bash
# Plan 023 step 1: generate <count> cases from <seed> with region-gen.byn and `check` each alone.
#
# Usage: tools/fuzz/region-gen-check.sh <bayan> <seed> <count> [--tasks]
#
# Cases go to tmp/fuzz/<seed>/case-NNNN/main.byn, each with its check output in check.log beside it. Prints counts
# only: cases, accepted (no diagnostic), rejected per region/borrow code (BYN3001-BYN3007), and other-code failures
# (any other diagnostic or a check failure without one) with the first failing case path. Exits 1 on any other-code
# failure. Bash 3.2 safe.
#
# Plan 023 step 5: with --tasks, the cases (in tmp/fuzz/<seed>-tasks) add the task functions, BYN3217 and BYN3220 count
# as region codes too, and a second generation into again/ must be byte-identical (exits 1 if not).
set -u
if [ $# -ne 3 ] && { [ $# -ne 4 ] || [ "$4" != "--tasks" ]; }; then
    echo "usage: $0 <bayan> <seed> <count> [--tasks]" >&2
    exit 2
fi
bayan=$1
seed=$2
count=$3
tasks=${4:-}
case $bayan in /*) ;; *) bayan="$PWD/$bayan" ;; esac
here=$(cd "$(dirname "$0")" && pwd)
out="$PWD/tmp/fuzz/$seed"
if [ -n "$tasks" ]; then out="$PWD/tmp/fuzz/$seed-tasks"; fi
mkdir -p "$out"
if ! "$bayan" run "$here/region-gen.byn" -- --seed "$seed" --count "$count" --out "$out" $tasks > "$out/gen.log" 2>&1; then
    echo "region-gen failed; see $out/gen.log" >&2
    exit 2
fi
same=""
if [ -n "$tasks" ]; then
    mkdir -p "$out/again"
    if ! "$bayan" run "$here/region-gen.byn" -- --seed "$seed" --count "$count" --out "$out/again" $tasks > "$out/again.log" 2>&1; then
        echo "region-gen failed; see $out/again.log" >&2
        exit 2
    fi
    same=yes
    i=0
    while [ "$i" -lt "$count" ]; do
        name=$(printf 'case-%04d/main.byn' "$i")
        if ! cmp -s "$out/$name" "$out/again/$name"; then
            same=no
            echo "not deterministic: $out/$name differs from $out/again/$name"
            break
        fi
        i=$((i + 1))
    done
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
            case $c in
                BYN300[1-7]) echo "$c" >> "$codes" ;;
                BYN3217 | BYN3220) if [ -n "$tasks" ]; then echo "$c" >> "$codes"; else bad=1; fi ;;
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

echo "cases: $count"
echo "accepted: $accepted"
rejected=$((count - accepted - other))
echo "rejected (>=1 region/borrow code, no other code): $rejected"
sort "$codes" | uniq -c | while read -r n c; do echo "  $c: $n"; done
echo "other-code failures: $other"
if [ -n "$same" ]; then echo "same seed, byte-identical: $same"; fi
if [ -n "$first" ]; then
    echo "first failing case: $first"
    exit 1
fi
if [ "$same" = "no" ]; then exit 1; fi
exit 0
