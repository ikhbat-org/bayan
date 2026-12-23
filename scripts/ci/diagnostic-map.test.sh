#!/usr/bin/env bash
# The renumbering map of spec 038 (R6), before it is applied: docs/specs/038-diagnostic-codes/038-map.tsv against
# docs/DIAGNOSTICS.md and 038-groups.tsv. Prints `<rule>: <row>` per problem.
#   coverage   every code of DIAGNOSTICS.md is mapped once, retired ones to `retired`; no row names an unknown code
#   unique     no new number twice, none equal to a number that is retired today
#   group      the first three digits are a declared group
#   ones       in x0xx-x7xx (all of 9xxx), 1 is "no such X" and 2 is a duplicate or conflict, by name
#   lint       a live warning or note is in x9xx, and x9xx holds no live error (BYN5001 until task T2 makes it a lint)
# A new code gets its row in the map in the change that adds it.
# usage: diagnostic-map.test.sh
set -euo pipefail
export LC_ALL=C
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
run() {
  local r="$1" d="$1/docs/specs/038-diagnostic-codes"
  awk -F'\t' -v OFS='\t' '
    function bad(rule, what) { print rule ": " what; n++ }
    FNR == 1 { file++ }
    file == 1 {
      if (!/^\| \[?BYN[0-9][0-9][0-9][0-9]/) next
      match($0, /BYN[0-9]+/); c = substr($0, RSTART + 3, 4); split($0, a, / \| /)
      known[c] = 1; sev[c] = a[3]; status[c] = a[4]
      next
    }
    FNR == 1 { next }
    file == 2 { group[$1] = 1; next }
    {
      row = $1 " -> " $2 " " $3
      if (!($1 in known)) bad("coverage", row " (not in DIAGNOSTICS.md)")
      if ($1 in seen) bad("coverage", row " (mapped twice)")
      seen[$1] = 1
      if ($2 == "retired") { retired[$1] = 1; next }
      if ($2 !~ /^[0-9][0-9][0-9][0-9]$/) { bad("unique", row " (not four digits)"); next }
      if ($2 in taken) bad("unique", row " (also " taken[$2] ")")
      taken[$2] = $1
      if (!(substr($2, 1, 3) in group)) bad("group", row)
      k = substr($2, 1, 1); h = substr($2, 2, 1); o = substr($2, 4, 1)
      plain = k != "9" && (h == "8" || h == "9")
      if (!plain && o == "1" && $3 !~ /Unknown|Undefined|NotFound/) bad("ones", row)
      if (!plain && o == "2" && $3 !~ /Duplicate|Repeated|Conflict|Ambiguous|Two/) bad("ones", row)
      if (plain && o == "0") bad("ones", row)
      if (status[$1] == "live" && k != "9" && $1 != "5001" && (h == "9") != (sev[$1] != "Error")) bad("lint", row " (" sev[$1] ")")
    }
    END {
      for (c in known) if (!(c in seen)) bad("coverage", c " has no row")
      for (c in retired) if (c in taken) bad("unique", taken[c] " -> " c " (retired today)")
      exit n > 0
    }' "$r/docs/DIAGNOSTICS.md" "$d/038-groups.tsv" "$d/038-map.tsv"
}
out="$(run "$root")" || { echo "$out"; echo "diagnostic-map: FAILED"; exit 1; }
# each rule can fail: one broken row per case, on a copy
t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT
s="docs/specs/038-diagnostic-codes"; mkdir -p "$t/$s"
cp "$root/docs/DIAGNOSTICS.md" "$t/docs/"; cp "$root/$s/038-groups.tsv" "$t/$s/"
expect() { # expect <rule> <sed script>
  sed "$2" "$root/$s/038-map.tsv" > "$t/$s/038-map.tsv"
  cmp -s "$t/$s/038-map.tsv" "$root/$s/038-map.tsv" && { echo "FAIL: '$2' changes nothing"; exit 1; }
  out="$(run "$t")" && { echo "FAIL: $1 accepted '$2'"; exit 1; }
  grep -q "^$1: " <<<"$out" || { echo "FAIL: '$2' did not report $1: $out"; exit 1; }
}
tab="$(printf '\t')"
expect coverage "/^2202$tab/d"
expect unique "s/^2202${tab}2300/2202${tab}2001/"
expect group "s/^2202${tab}2300/2202${tab}2195/"
expect ones "s/^2202${tab}2300/2202${tab}2301/"
expect lint "s/^2202${tab}2300/2202${tab}2915/"
echo "diagnostic-map: ok"
