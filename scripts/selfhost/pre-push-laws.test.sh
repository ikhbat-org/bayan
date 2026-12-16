#!/usr/bin/env bash
# Tests scripts/selfhost/pre-push-laws.sh against a fixture laws dir with stub check commands (the real laws are never run):
# BAYAN_LAW_TIER=full reaches the check, a failing check fails the gate and names the id, proposed and retired laws are not run,
# an enacted law with no check: line fails the gate and is named, a law in BAYAN_LAWS_LEFT is printed and not run, and an id
# there that is not an enacted law fails the gate.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/pre-push-laws-test"; rm -rf "$t"; mkdir -p "$t/laws"
law() { printf -- '---\nid: %s\nstatus: %s\n%stimeout: 60\n---\nbody\n' "$1" "$2" "${3:+check: $3
}" > "$t/laws/$4.md"; }
gate() { rc=0; out="$(bash "$root/scripts/selfhost/pre-push-laws.sh" "$t/laws" 2>&1)" || rc=$?; }

law L901 enacted "echo tier=\$BAYAN_LAW_TIER > '$t/tier'" 0901
law L902 proposed "touch '$t/ran-proposed'" 0902
law L903 retired "touch '$t/ran-retired'" 0903
gate
[ $rc = 0 ] || fail "passing laws exited $rc: $out"
[ "$(cat "$t/tier")" = tier=full ] || fail "BAYAN_LAW_TIER=full did not reach the check"
[ ! -e "$t/ran-proposed" ] && [ ! -e "$t/ran-retired" ] || fail "a proposed or retired law was run"
grep -qx '== L901 (full tier)' <<<"$out" || fail "no == L901 line"
grep -q 'All enacted laws hold' <<<"$out" || fail "no pass line"

law L904 enacted "exit 3" 0904
gate
[ $rc = 1 ] || fail "a failing check exited $rc"
grep -q 'LAWS FAILED (full tier): L904$' <<<"$out" || fail "the failing id is not named: $out"

law L904 enacted "" 0904
gate
[ $rc = 1 ] || fail "a missing check line exited $rc"
grep -q 'L904: no check: line' <<<"$out" || fail "the missing check is not named: $out"
grep -q 'LAWS FAILED (full tier): L904$' <<<"$out" || fail "the missing check did not fail the gate"

law L904 enacted "touch '$t/ran-left'" 0904
rc=0; out="$(BAYAN_LAWS_LEFT=L904 bash "$root/scripts/selfhost/pre-push-laws.sh" "$t/laws" 2>&1)" || rc=$?
[ $rc = 0 ] && [ ! -e "$t/ran-left" ] || fail "a law in BAYAN_LAWS_LEFT was run or failed the gate ($rc): $out"
grep -qx '== L904 left to another job (BAYAN_LAWS_LEFT)' <<<"$out" || fail "the left law is not printed: $out"
rc=0; out="$(BAYAN_LAWS_LEFT=L902 bash "$root/scripts/selfhost/pre-push-laws.sh" "$t/laws" 2>&1)" || rc=$?
[ $rc = 1 ] || fail "a BAYAN_LAWS_LEFT id that is not enacted exited $rc"
grep -q 'L902: in BAYAN_LAWS_LEFT but not an enacted law' <<<"$out" || fail "the stale left id is not named: $out"
echo "pre-push-laws.test: ok"
