#!/usr/bin/env bash
# Tests scripts/selfhost/pre-push-laws.sh against a fixture laws dir with stub check commands (the real laws are never run):
# BAYAN_LAW_TIER=full reaches the check, a failing check fails the gate and names the id, proposed and retired laws are not run,
# an enacted law with no check: line fails the gate and is named, a law in BAYAN_LAWS_LEFT is printed and not run, an id
# there that is not an enacted law fails the gate, and --shard i/N + --list-enacted partition enacted laws deterministically
# so the union of shards equals every active enacted law once each with zero drops and zero duplicates.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
script="$root/scripts/selfhost/pre-push-laws.sh"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/pre-push-laws-test"; rm -rf "$t"; mkdir -p "$t/laws"
trap 'rm -rf "$t"' EXIT
law() {
  local id=$1 st=$2 chk=$3 file=$4 to=${5:-60}
  printf -- '---\nid: %s\nstatus: %s\n%stimeout: %s\n---\nbody\n' "$id" "$st" "${chk:+check: $chk
}" "$to" > "$t/laws/$file.md"
}
gate() { rc=0; out="$(bash "$script" "$t/laws" 2>&1)" || rc=$?; }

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
rc=0; out="$(BAYAN_LAWS_LEFT=L904 bash "$script" "$t/laws" 2>&1)" || rc=$?
[ $rc = 0 ] && [ ! -e "$t/ran-left" ] || fail "a law in BAYAN_LAWS_LEFT was run or failed the gate ($rc): $out"
grep -qx '== L904 left to another job (BAYAN_LAWS_LEFT)' <<<"$out" || fail "the left law is not printed: $out"
rc=0; out="$(BAYAN_LAWS_LEFT=L902 bash "$script" "$t/laws" 2>&1)" || rc=$?
[ $rc = 1 ] || fail "a BAYAN_LAWS_LEFT id that is not enacted exited $rc"
grep -q 'L902: in BAYAN_LAWS_LEFT but not an enacted law' <<<"$out" || fail "the stale left id is not named: $out"

# Argument validation for --shard and unknown flags.
for bad in "--shard" "--shard abc" "--shard 0/4" "--shard 5/4" "--shard 1/0" "--shard 1/a" "--unknown"; do
  rc=0; bash "$script" $bad "$t/laws" >/dev/null 2>&1 || rc=$?
  [ $rc = 2 ] || fail "'$bad' exited $rc, not 2"
done

# Deterministic LPT sharding & --list-enacted on a weighted fixture.
rm -rf "$t/shard-laws"; mkdir -p "$t/shard-laws"
slaw() {
  printf -- '---\nid: %s\nstatus: %s\ncheck: echo %s >> "%s/ran.txt"\ntimeout: %s\n---\n' "$1" "$2" "$1" "$t" "$4" > "$t/shard-laws/$3.md"
}
slaw L101 enacted 0101 1800
slaw L102 enacted 0102 60
slaw L103 proposed 0103 60
slaw L104 enacted 0104 1800
slaw L105 enacted 0105 1200
slaw L106 enacted 0106 900
slaw L107 enacted 0107 300
slaw L108 enacted 0108 300
slaw L109 enacted 0109 60
slaw L110 enacted 0110 60
slaw L111 enacted 0111 60

all_list="$(BAYAN_LAWS_LEFT=L111 bash "$script" --list-enacted "$t/shard-laws")"
want_all="$(printf '%s\n' L101 L102 L104 L105 L106 L107 L108 L109 L110)"
[ "$all_list" = "$want_all" ] || fail "--list-enacted mismatch: got '$all_list', want '$want_all'"
[ "$(BAYAN_LAWS_LEFT=L111 bash "$script" --list "$t/shard-laws")" = "$want_all" ] || fail "--list alias mismatch"

# Invalid BAYAN_LAWS_LEFT fails --list-enacted too.
rc=0; BAYAN_LAWS_LEFT=L103 bash "$script" --list-enacted "$t/shard-laws" >/dev/null 2>&1 || rc=$?
[ $rc = 1 ] || fail "--list-enacted accepted non-enacted BAYAN_LAWS_LEFT (exit $rc)"

# Heavy laws (L101=1800, L104=1800, L105=1200, L106=900) must land on 4 distinct shards.
heavy_shards=""
: > "$t/union.txt"
: > "$t/ran.txt"
for s in 1 2 3 4; do
  slist="$(BAYAN_LAWS_LEFT=L111 bash "$script" --shard "$s/4" --list-enacted "$t/shard-laws")"
  printf '%s\n' "$slist" >> "$t/union.txt"
  for h in L101 L104 L105 L106; do
    if grep -qx "$h" <<<"$slist"; then heavy_shards="$heavy_shards $h:$s"; fi
  done
  out="$(BAYAN_LAWS_LEFT=L111 bash "$script" --shard "$s/4" "$t/shard-laws" 2>&1)" || fail "shard $s/4 failed: $out"
  grep -q "All enacted laws hold (full tier, shard $s/4)." <<<"$out" || fail "shard $s/4 missing shard pass line: $out"
done
# Each heavy law sits on a unique shard (4 distinct shard numbers).
distinct_heavy="$(printf '%s\n' $heavy_shards | cut -d: -f2 | sort -u | wc -l | tr -d ' ')"
[ "$distinct_heavy" = 4 ] || fail "4 heaviest laws did not spread across 4 distinct shards: $heavy_shards"
# Union of shard lists equals --list-enacted with zero drops and zero duplicates.
[ "$(sort "$t/union.txt")" = "$(printf '%s\n' "$all_list" | sort)" ] || fail "shard union != full list"
[ -z "$(sort "$t/union.txt" | uniq -d)" ] || fail "duplicate law across shards: $(sort "$t/union.txt" | uniq -d)"
# Execution union: every active enacted law ran exactly once.
[ "$(sort "$t/ran.txt")" = "$(printf '%s\n' "$all_list" | sort)" ] || fail "executed shard union != full list"
[ -z "$(sort "$t/ran.txt" | uniq -d)" ] || fail "a law ran in more than one shard"

# Real docs/laws partition proof (listing only — never executes real law checks).
real_left="L043 L004 L011 L014"
real_all="$(BAYAN_LAWS_LEFT="$real_left" bash "$script" --list-enacted "$root/docs/laws")"
[ -n "$real_all" ] || fail "real docs/laws --list-enacted returned empty"
: > "$t/real-union.txt"
for s in 1 2 3 4; do
  slist="$(BAYAN_LAWS_LEFT="$real_left" bash "$script" --shard "$s/4" --list-enacted "$root/docs/laws")"
  [ -n "$slist" ] || fail "real docs/laws shard $s/4 is empty"
  printf '%s\n' "$slist" >> "$t/real-union.txt"
done
[ "$(sort "$t/real-union.txt")" = "$(printf '%s\n' "$real_all" | sort)" ] || fail "real docs/laws shard union != enacted laws outside BAYAN_LAWS_LEFT"
[ -z "$(sort "$t/real-union.txt" | uniq -d)" ] || fail "real docs/laws has duplicate law across shards"
for l in $real_left; do
  ! grep -qx "$l" "$t/real-union.txt" || fail "real docs/laws left law $l appeared in a shard"
done

echo "pre-push-laws.test: ok"
