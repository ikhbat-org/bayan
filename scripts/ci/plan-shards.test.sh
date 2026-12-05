#!/usr/bin/env bash
# tools/ci/plan-shards.byn (plan 024 step 2), which ci.yml's compiler-<rid> jobs run: its test blocks pass, a run writes the map
# golden.byn reads (header, then the groups in name order, shard from 1), and an n outside 1..64 is a usage error (exit 2).
# BAYAN_EXE: the self-hosted driver; unset, bootstrap/bayan.c is built with cc into tmp/.
set -uo pipefail
cd "$(dirname "$0")/../.."
fail() { echo "FAIL: $*" >&2; exit 1; }
bayan="${BAYAN_EXE:-}"
if [ -z "$bayan" ]; then
  bayan="$PWD/tmp/plan-shards-bayan"
  cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w bootstrap/bayan.c bootstrap/bayan-rt.c -lm -o "$bayan" || fail "cannot build bootstrap/bayan.c"
fi
"$bayan" test tools/ci/plan-shards.byn > /dev/null 2>&1 || fail "the test blocks of tools/ci/plan-shards.byn"
d=tmp/plan-shards-test; rm -rf "$d"; mkdir -p "$d"
printf 'lex/A/x\nlex/A/y\nrun/b\n' > "$d/list"
printf 'case\tlex/A/x\t4\ncase\trun/b\t9\n' > "$d/timings"
"$bayan" run tools/ci/plan-shards.byn -- "$d/timings" "$d/list" 2 "$d/map" > /dev/null 2>&1 || fail "a run exits non-zero"
[ "$(cat "$d/map")" = "$(printf 'shards\t2\nlex/A\t2\nrun/b\t1')" ] || fail "the map is $(cat "$d/map")"
"$bayan" run tools/ci/plan-shards.byn -- "$d/timings" "$d/list" 0 "$d/map" > /dev/null 2>&1; rc=$?
[ $rc = 2 ] || fail "n 0 exits $rc, not 2"
rm -rf "$d"
echo "plan-shards: ok"
