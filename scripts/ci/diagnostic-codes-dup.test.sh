#!/usr/bin/env bash
# The duplicate-reserved-number check of scripts/ci/diagnostic-codes.test.sh must fail on a facts file that lists a round4 number twice.
# BAYAN_EXE as there; unset, that script builds bootstrap/bayan.c.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
mkdir -p tmp
facts="$root/tmp/diagnostic-codes-dup.tsv"; trap 'rm -f "$facts"' EXIT
{ cat scripts/docs/data/csharp-facts.tsv; awk -F'\t' '$1 == "round4" { print; exit }' scripts/docs/data/csharp-facts.tsv; } > "$facts"
# the facts check comes before anything that needs the driver: a driver that cannot run must not matter
rc=0; out="$(BAYAN_FACTS="$facts" BAYAN_EXE=/nonexistent/bayan bash scripts/ci/diagnostic-codes.test.sh 2>&1)" || rc=$?
if [ "$rc" = 0 ] || ! grep -q 'a reserved number twice' <<<"$out"; then
  first="$(grep -m1 '^FAIL' <<<"$out" || true)"
  if [ -n "$first" ]; then echo "FAIL diagnostic-codes.test.sh failed before its duplicate check: $first"
  else echo "FAIL duplicate reserved number not caught: $out"; fi
  exit 1
fi
echo "diagnostic-codes-dup.test: ok"
