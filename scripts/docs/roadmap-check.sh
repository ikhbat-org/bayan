#!/usr/bin/env bash
# Roadmap guard: no **Needs:** clause points at a later series or release than the one declaring it,
# every linked series file exists, and the release rows of docs/roadmap/X.Y.md match the main roadmap
# (0.6 and up). One line per problem; exit 1 on any.
# Usage: roadmap-check.sh   (BAYAN_DOCS_ROOT overrides the repo root)
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
root="${BAYAN_DOCS_ROOT:-$here}"
main="$root/docs/bayan-roadmap.md"
rel() { echo "${1#"$root"/}"; }
bad=0

[ -f "$main" ] || { echo "$(rel "$main") is missing"; exit 1; }

# Release IDs in the first cell of table rows; the main file writes 1.0.0-rc.N as rc.N.
releases() {
  sed -nE -e 's/^\| *\**(rc\.[0-9]+)\** *\|.*/1.0.0-\1/p' \
    -e 's/^\| *\**([0-9]+\.[0-9]+\.[0-9]+(-rc\.[0-9]+)?)\** *\|.*/\1/p' "$1"
}

# A Needs clause is the first sentence after **Needs:**. It is declared by its release row,
# else by the series of its file or of the enclosing `## X.Y` heading.
needs() {
  awk -v file="$(rel "$1")" -v series="$2" '
    function key(v, p) { split(v, p, "."); return p[1] * 1000000 + p[2] * 1000 + p[3] }
    /^## / && FILENAME ~ /bayan-roadmap\.md$/ {
      series = ""
      if (match($0, /^## [0-9]+\.[0-9]+/)) series = substr($0, 4, RLENGTH - 3)
    }
    {
      at = index($0, "**Needs:**")
      if (!at) next
      decl = series; isrow = 0
      if (match($0, /^\| *\**[0-9]+\.[0-9]+\.[0-9]+/)) {
        decl = substr($0, 1, RLENGTH); gsub(/[| *]/, "", decl); isrow = 1
      }
      if (decl == "") { print file ":" FNR ": **Needs:** outside a series section"; bad = 1; next }
      text = substr($0, at + 10)
      gsub(/[Nn]othing from `[0-9.]+`/, "", text)
      sub(/\. .*/, "", text)
      while (match(text, /`[0-9]+\.[0-9]+(\.[0-9]+)?`/)) {
        dep = substr(text, RSTART + 1, RLENGTH - 2)
        text = substr(text, RSTART + RLENGTH)
        later = isrow ? key(dep) > key(decl) : int(key(dep) / 1000) > int(key(decl) / 1000)
        # A row needing only its own series is not a forward dependency.
        if (later) { print file ":" FNR ": " decl " needs later " dep; bad = 1 }
      }
    }
    END { exit bad }
  ' "$1"
}

needs "$main" "" || bad=1

for link in $(grep -oE '\]\(roadmap/[0-9]+\.[0-9]+\.md' "$main" | sed 's/^](//' | sort -u); do
  if [ ! -f "$root/docs/$link" ]; then
    echo "docs/$link is linked from $(rel "$main") but is missing"
    bad=1
  fi
done

main_ids="$(releases "$main")"
file_ids=""
for f in "$root"/docs/roadmap/[0-9]*.md; do
  [ -e "$f" ] || continue
  name="$(basename "$f" .md)"
  # Skips the history file.
  [[ "$name" =~ ^[0-9]+\.[0-9]+$ ]] || continue
  needs "$f" "$name" || bad=1
  ids="$(releases "$f")"
  file_ids="$file_ids$ids"$'\n'
  for id in $ids; do
    if ! grep -qxF "$id" <<<"$main_ids"; then
      echo "release $id is in $(rel "$f") but not in $(rel "$main")"
      bad=1
    fi
  done
done

for id in $main_ids; do
  minor="${id#*.}"
  minor="${minor%%.*}"
  # 0.1 to 0.5 are history, with no compartment files.
  [ "${id%%.*}" = 0 ] && [ "$minor" -lt 6 ] && continue
  if ! grep -qxF "$id" <<<"$file_ids"; then
    echo "release $id is in $(rel "$main") but not in docs/roadmap/${id%%.*}.$minor.md"
    bad=1
  fi
done

exit "$bad"
