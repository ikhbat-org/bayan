#!/usr/bin/env bash
# Folds change fragments into the two shared history files, so concurrent branches never edit the same lines.
#   changelog.d/<YYYY-MM-DD>-<slug>.md   first line `section: Added|Changed|Fixed|Removed|…`, then the bullet(s);
#   changelog.d/summary.md   the release summary; left alone here, scripts/release/cut.sh puts it above the sections;
#   docs/progress-log.d/<YYYY-MM-DD>-<slug>.md   one progress-log entry, written as it should appear.
# usage: assemble-fragments.sh [--check | --write]   (default --check)
#   --check  validate fragment syntax only; prints one `fragments: …` line per problem and exits 1 on any.
#   --write  append each changelog fragment to its `### <section>` under `## [Unreleased]` (created at the end of
#            Unreleased when missing; existing order kept, fragments in file-name order), append the progress-log
#            fragments to the end of docs/bayan-progress-log.md in file-name (date) order, then delete the folded files.
# BAYAN_FRAGMENTS_ROOT overrides the repo root (tests).
set -euo pipefail
root="${BAYAN_FRAGMENTS_ROOT:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)}"
mode="${1:---check}"
case "$mode" in --check|--write) ;; *) echo "usage: assemble-fragments.sh [--check|--write]" >&2; exit 2 ;; esac
cld="$root/changelog.d"; pld="$root/docs/progress-log.d"
cl="$root/CHANGELOG.md"; pl="$root/docs/bayan-progress-log.md"
failed=0
bad() { echo "fragments: $*"; failed=1; }

list() { [ -d "$1" ] && find "$1" -maxdepth 1 -type f -name '*.md' ! -name 'README.md' ! -name 'summary.md' | LC_ALL=C sort || true; }
nameok() { [[ "$(basename "$1")" =~ ^[0-9]{4}-[0-9]{2}-[0-9]{2}-[A-Za-z0-9._-]+\.md$ ]]; }
# body <file>: the lines after the first, blank edges trimmed.
trim() { awk 'NF { last = NR } { l[NR] = $0 } END { for (i = 1; i <= last; i++) if (s || l[i] != "") { s = 1; print l[i] } }'; }

cfiles="$(list "$cld")"; pfiles="$(list "$pld")"
while IFS= read -r f; do
  [ -n "$f" ] || continue
  rel="${f#"$root"/}"
  nameok "$f" || bad "$rel: name is not <YYYY-MM-DD>-<slug>.md"
  first="$(head -n 1 "$f")"
  [[ "$first" =~ ^section:\ [A-Z][A-Za-z]*$ ]] || bad "$rel: first line is not 'section: <Added|Changed|Fixed|Removed|…>'"
  [ -n "$(tail -n +2 "$f" | trim)" ] || bad "$rel: no bullet after the section line"
done <<< "$cfiles"
while IFS= read -r f; do
  [ -n "$f" ] || continue
  rel="${f#"$root"/}"
  nameok "$f" || bad "$rel: name is not <YYYY-MM-DD>-<slug>.md"
  [ -n "$(trim < "$f")" ] || bad "$rel: empty"
done <<< "$pfiles"
[ "$failed" = 0 ] || exit 1
[ "$mode" = --write ] || exit 0
[ -n "$cfiles$pfiles" ] || exit 0

t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT
if [ -n "$cfiles" ]; then
  [ -f "$cl" ] && grep -qx '## \[Unreleased\]' "$cl" || { echo "fragments: CHANGELOG.md has no '## [Unreleased]' line"; exit 1; }
  : > "$t/map"; n=0
  while IFS= read -r f; do
    sec="$(head -n 1 "$f" | sed 's/^section: //')"
    idx="$(awk -F'\t' -v s="$sec" '$1 == s { print $2 }' "$t/map")"
    if [ -z "$idx" ]; then n=$((n + 1)); idx=$n; printf '%s\t%s\n' "$sec" "$idx" >> "$t/map"; : > "$t/s$idx"; fi
    tail -n +2 "$f" | trim >> "$t/s$idx"
  done <<< "$cfiles"
  awk -v dir="$t" '
    BEGIN { while ((getline l < (dir "/map")) > 0) { split(l, a, "\t"); idx[a[1]] = a[2]; order[++no] = a[1] } }
    function flush(   line) {
      if (cur in idx && !(cur in done)) {
        while ((getline line < (dir "/s" idx[cur])) > 0) print line
        close(dir "/s" idx[cur]); done[cur] = 1
      }
      lastblank = held > 0
      for (; held > 0; held--) print ""
    }
    function rest(   i, line) {
      for (i = 1; i <= no; i++) if (!(order[i] in done)) {
        if (!lastblank) print ""
        print "### " order[i]
        while ((getline line < (dir "/s" idx[order[i]])) > 0) print line
        close(dir "/s" idx[order[i]]); done[order[i]] = 1; print ""; lastblank = 1
      }
    }
    /^## \[Unreleased\]$/ { inU = 1; cur = ""; lastblank = 0; print; next }
    inU && /^## \[/ { flush(); rest(); inU = 0; print; next }
    inU && /^### / { flush(); cur = substr($0, 5); print; next }
    inU && $0 == "" { held++; next }
    inU { for (; held > 0; held--) print ""; print; next }
    { print }
    END { if (inU) { flush(); rest() } }
  ' "$cl" > "$t/cl"
  cat "$t/cl" > "$cl"
fi
if [ -n "$pfiles" ]; then
  [ -f "$pl" ] || { echo "fragments: docs/bayan-progress-log.md is missing"; exit 1; }
  [ -z "$(tail -c 1 "$pl")" ] || echo >> "$pl"
  while IFS= read -r f; do
    echo >> "$pl"
    trim < "$f" >> "$pl"
  done <<< "$pfiles"
fi
while IFS= read -r f; do [ -z "$f" ] || rm -f "$f"; done <<< "$cfiles
$pfiles"
