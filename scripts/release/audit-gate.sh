#!/usr/bin/env bash
# The audit release gate: fails while any audit report under <root>/docs/audits/ has an open HIGH finding.
# usage: audit-gate.sh <version> [--root <dir>]   (default root: BAYAN_RELEASE_ROOT, else this checkout)
# Open HIGH is a line starting with `- [ ] **HIGH`, or a table row with a HIGH cell and a cell starting with OPEN
# (docs/audits/per-minor-checklist.md). Every *.md is scanned: a HIGH left open in an earlier minor's report blocks too.
# Exit 0 none open, 1 open findings (each printed as file:line), 2 usage or no docs/audits.
set -euo pipefail
usage() { echo "usage: audit-gate.sh <version> [--root <dir>]" >&2; exit 2; }

version=""; root="${BAYAN_RELEASE_ROOT:-}"
while [ $# -gt 0 ]; do
  case "$1" in
    --root) [ $# -ge 2 ] || usage; root="$2"; shift 2 ;;
    -*) usage ;;
    *) [ -z "$version" ] || usage; version="$1"; shift ;;
  esac
done
[[ "$version" =~ ^([0-9]+\.[0-9]+)\.[0-9]+(-[0-9A-Za-z.]+)?$ ]] || usage
minor="${BASH_REMATCH[1]}"
[ -n "$root" ] || root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
[ -d "$root/docs/audits" ] || { echo "audit-gate: $root/docs/audits not found" >&2; exit 2; }

open="$(find "$root/docs/audits" -type f -name '*.md' -exec awk '
  function hit() { print FILENAME ":" FNR ": " $0 }
  /^[[:space:]]*[-*+] \[ \] \*\*HIGH/ { hit(); next }
  /^[[:space:]]*\|/ {
    high = 0; isopen = 0
    n = split($0, cell, "|")
    for (i = 1; i <= n; i++) {
      c = toupper(cell[i]); gsub(/[*`]/, "", c); gsub(/^[[:space:]]+|[[:space:]]+$/, "", c)
      if (c == "HIGH") high = 1
      if (c ~ /^OPEN([^A-Z]|$)/) isopen = 1
    }
    if (high && isopen) hit()
  }' {} +)"

if [ -n "$open" ]; then
  printf '%s\n' "$open" >&2
  echo "audit-gate: FAILED: open HIGH findings block $minor ($version)" >&2
  exit 1
fi
echo "audit-gate: PASS ($minor: no open HIGH findings)"
