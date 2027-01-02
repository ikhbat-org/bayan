#!/usr/bin/env bash
# Checks the manifesto against the repo. Prints one line per failure and exits 1 on any:
#   (a) every tests/cases/ path in docs/manifesto/axiom-to-test.md exists;
#   (b) every Bayan example in docs/manifesto/bayan-manifesto.md (a ```csharp block after a *Bayān* or *Bayān (…)*
#       line) is closed, and non-empty unless it is planned or rejected.
# --compile also runs `bayan check` (BAYAN_MAX_MEMORY=512M) on each runnable example that has its own main().
# Usage: scripts/docs/manifesto-examples.sh [--compile]
set -uo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
root="${BAYAN_DOCS_ROOT:-$here}"
compile=0
case "${1:-}" in
  "") ;;
  --compile) compile=1 ;;
  *) echo "usage: manifesto-examples.sh [--compile]" >&2; exit 2 ;;
esac
doc="$root/docs/manifesto/bayan-manifesto.md"
map="$root/docs/manifesto/axiom-to-test.md"
for f in "$doc" "$map"; do
  [ -f "$f" ] || { echo "manifesto-examples: missing $f"; exit 1; }
done
mkdir -p "$here/tmp"
work="$(mktemp -d "$here/tmp/manifesto-examples.XXXXXX")" || exit 1
trap 'rm -f "$work"/*; rmdir "$work"' EXIT
failed=0
fail() { echo "manifesto-examples: $*"; failed=1; }

# (a)
grep -oE 'tests/cases/[A-Za-z0-9_./-]+' "$map" | sed 's/\.$//' | sort -u > "$work/paths"
[ -s "$work/paths" ] || fail "axiom-to-test.md names no test path"
while IFS= read -r p; do
  [ -e "$root/$p" ] || fail "axiom-to-test.md: $p does not exist"
done < "$work/paths"

# (b) Writes each runnable block to $work/<line>.byn.
awk -v work="$work" '
  function bad(msg) { print "manifesto-examples: bayan-manifesto.md:" start ": " msg; errors = 1 }
  fence && /^```/ {
    if ($0 ~ /^```[ \t]*$/) {
      if (kind == "runnable") {
        if (!lines) bad("empty Bayan example")
        else close(out)
      }
      fence = 0; kind = ""
      next
    }
    # A fence with an info string inside an example: the example never closed. It opens the next block.
    if (kind != "") { bad("unclosed Bayan example"); fence = 0; kind = "" }
  }
  !fence && /^```/ {
    fence = 1; start = NR; lines = 0
    if (marker != "" && $0 ~ /^```csharp[ \t]*$/) {
      total++
      if (marker ~ /\(rejected by the compiler\)/) { kind = "rejected"; rejected++ }
      else if (marker ~ /\(planned\)/) { kind = "planned"; planned++ }
      else { kind = "runnable"; runnable++; out = work "/" NR ".byn" }
    }
    marker = ""
    next
  }
  fence {
    if (kind == "runnable") { print > out; if ($0 ~ /[^ \t]/) lines++ }
    next
  }
  /^\*Bayān( \(.*\))?\*[ \t]*$/ { marker = $0; next }
  /[^ \t]/ { marker = "" }
  END {
    if (fence) bad(kind != "" ? "unclosed Bayan example" : "unclosed code block")
    if (!total) { print "manifesto-examples: no Bayan examples found"; errors = 1 }
    printf "Bayan examples: total %d, runnable %d, rejected %d, planned %d\n", total, runnable, rejected, planned
    exit errors
  }
' "$doc" || failed=1

if [ "$compile" = 1 ]; then
  if command -v bayan >/dev/null 2>&1; then
    checked=0
    for f in "$work"/*.byn; do
      [ -f "$f" ] && grep -qE '(^|[^A-Za-z0-9_.])main[[:space:]]*\(' "$f" || continue
      checked=$((checked + 1))
      line="$(basename "$f" .byn)"
      BAYAN_MAX_MEMORY=512M bayan check "$f" || fail "bayan-manifesto.md:$line: bayan check failed"
    done
    echo "compile: checked $checked standalone main() examples"
  else
    echo "compile: skipped, no bayan compiler on PATH"
  fi
fi

[ "$failed" = 0 ] && echo "manifesto-examples: ok"
exit "$failed"
