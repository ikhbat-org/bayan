#!/usr/bin/env bash
# The audit release gate: verifies that an audit report exists for the current minor X.Y under <root>/docs/audits/
# and fails while any audit report under <root>/docs/audits/ has an open HIGH finding.
# usage: audit-gate.sh <version> [--root <dir>]   (default root: BAYAN_RELEASE_ROOT, else this checkout)
# Minor report: a non-empty docs/audits/<YYYY-MM-DD>-<slug>/summary.md (docs/bayan-roadmap.md) or top-level
# docs/audits/<YYYY-MM-DD>-*.md whose Release: header matches X.Y (or, if no Release: header is present, whose path
# names X.Y).
# Open HIGH is a line starting with `- [ ] **HIGH`, or a table row with a HIGH cell and a cell starting with OPEN
# (docs/audits/per-minor-checklist.md). Every *.md is scanned: a HIGH left open in an earlier minor's report blocks too.
# Exit 0 report present and none open, 1 missing minor report or open findings (each printed as file:line),
# 2 usage or no docs/audits.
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

minor_re="$(printf '%s' "$minor" | sed 's/\./\\./g')"
report_found=""
while IFS= read -r f; do
  [ -s "$f" ] || continue
  rel="${f#"$root/docs/audits/"}"
  case "$rel" in
    [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]-*/summary.md) ;;
    [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]-*.md)
      case "$rel" in */*) continue ;; esac ;;
    *) continue ;;
  esac
  rel_hdr="$(awk 'NR <= 15 && /^Release:/ { print; exit }' "$f")"
  if [ -n "$rel_hdr" ]; then
    if printf '%s\n' "$rel_hdr" | grep -Eq "^Release:[[:space:]]*v?${minor_re}(\.[0-9]+)?([[:space:](-]|$)"; then
      report_found="$rel"
      break
    fi
  elif printf '%s\n' "$rel" | grep -Eq "(^|[^0-9])${minor_re}(\.[0-9]+)?([^0-9]|$)"; then
    report_found="$rel"
    break
  fi
done < <(find "$root/docs/audits" -maxdepth 2 -type f -name '*.md' | LC_ALL=C sort)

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

failed=0
if [ -n "$open" ]; then
  printf '%s\n' "$open" >&2
  echo "audit-gate: FAILED: open HIGH findings block $minor ($version)" >&2
  failed=1
fi
if [ -z "$report_found" ]; then
  echo "audit-gate: FAILED: no audit report found for $minor ($version) under $root/docs/audits (expected docs/audits/<YYYY-MM-DD>-<slug>/summary.md or docs/audits/<YYYY-MM-DD>-${minor}-audit.md with Release: $minor)" >&2
  failed=1
fi
[ "$failed" = 0 ] || exit 1
echo "audit-gate: PASS ($minor: $report_found, no open HIGH findings)"
