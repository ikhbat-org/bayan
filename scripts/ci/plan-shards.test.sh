#!/usr/bin/env bash
# tools/ci/plan-shards.byn (plan 024 step 2), which ci.yml's compiler-<rid> jobs run: its test blocks pass, a run writes the map
# golden.byn reads (header, then the groups in name order, shard from 1), and an n outside 1..64 is a usage error (exit 2).
set -uo pipefail
cd "$(dirname "$0")/../.."
: "${BAYAN_EXE:?BAYAN_EXE names the driver}"
fail() { echo "FAIL: $*" >&2; exit 1; }
"$BAYAN_EXE" test tools/ci/plan-shards.byn > /dev/null 2>&1 || fail "the test blocks of tools/ci/plan-shards.byn"
d=tmp/plan-shards-test; rm -rf "$d"; mkdir -p "$d"
printf 'lex/A/x\nlex/A/y\nrun/b\n' > "$d/list"
printf 'case\tlex/A/x\t4\ncase\trun/b\t9\n' > "$d/timings"
"$BAYAN_EXE" run tools/ci/plan-shards.byn -- "$d/timings" "$d/list" 2 "$d/map" > /dev/null 2>&1 || fail "a run exits non-zero"
[ "$(cat "$d/map")" = "$(printf 'shards\t2\nlex/A\t2\nrun/b\t1')" ] || fail "the map is $(cat "$d/map")"
"$BAYAN_EXE" run tools/ci/plan-shards.byn -- "$d/timings" "$d/list" 0 "$d/map" > /dev/null 2>&1; rc=$?
[ $rc = 2 ] || fail "n 0 exits $rc, not 2"
rm -rf "$d"
echo "plan-shards: ok"
