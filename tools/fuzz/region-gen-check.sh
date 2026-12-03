#!/usr/bin/env bash
# Plan 023 step 1: generate <count> cases from <seed> with region-gen.byn and `check` each alone.
#
# Usage: tools/fuzz/region-gen-check.sh <bayan> <seed> <count>
#
# Cases go to tmp/fuzz/<seed>/case-NNNN/main.byn, each with its check output in check.log beside it. Prints counts
# only: cases, accepted (no diagnostic), rejected per region/borrow code (BYN3001-BYN3006), and other-code failures
# (any other diagnostic or a check failure without one) with the first failing case path. Exits 1 on any other-code
# failure. Bash 3.2 safe.
set -u
if [ $# -ne 3 ]; then
    echo "usage: $0 <bayan> <seed> <count>" >&2
    exit 2
fi
bayan=$1
seed=$2
count=$3
case $bayan in /*) ;; *) bayan="$PWD/$bayan" ;; esac
here=$(cd "$(dirname "$0")" && pwd)
out="$PWD/tmp/fuzz/$seed"
mkdir -p "$out"
if ! "$bayan" run "$here/region-gen.byn" -- --seed "$seed" --count "$count" --out "$out" > "$out/gen.log" 2>&1; then
    echo "region-gen failed; see $out/gen.log" >&2
    exit 2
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
                BYN300[1-6]) echo "$c" >> "$codes" ;;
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
if [ -n "$first" ]; then
    echo "first failing case: $first"
    exit 1
fi
exit 0
