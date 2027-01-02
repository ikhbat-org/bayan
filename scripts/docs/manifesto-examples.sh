#!/usr/bin/env bash
# Checks the manifesto against the repo. Prints one line per failure and exits 1 on any:
#   (a) every tests/cases/ path in docs/manifesto/axiom-to-test.md exists, and every Axiom I–X is present
#       and maps to at least one tests/cases/ path;
#   (b) every Bayan example in docs/manifesto/bayan-manifesto.md (a ```csharp block after a *Bayān* or *Bayān (…)*
#       line) is closed, and non-empty unless it is planned or rejected.
# --compile also runs `$BAYAN_EXE check` (default: bayan on PATH, BAYAN_MAX_MEMORY=512M) on each runnable example
# that has its own main() (must pass) and on each `(rejected by the compiler)` example (must fail).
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

awk '
  BEGIN {
    n_req = split("I II III IV V VI VII VIII IX X", req, " ")
  }
  /^[[:space:]]*\|/ {
    split($0, c, "|")
    first = c[2]
    gsub(/^[[:space:]]+|[[:space:]]+$/, "", first)
    if (match(first, /^(X|IX|VIII|VII|VI|IV|V|III|II|I)(\.|[[:space:]]|$)/)) {
      rom = substr(first, RSTART, RLENGTH)
      sub(/[^IVX]+$/, "", rom)
      seen[rom] = 1
      rest = substr($0, index($0, "|") + 1)
      sub(/^[^|]*\|/, "", rest)
      if (rest ~ /tests\/cases\/[A-Za-z0-9_.\/-]+/) has_test[rom] = 1
    }
  }
  END {
    err = 0
    for (i = 1; i <= n_req; i++) {
      r = req[i]
      if (!seen[r]) {
        print "manifesto-examples: axiom-to-test.md: missing Axiom " r
        err = 1
      } else if (!has_test[r]) {
        print "manifesto-examples: axiom-to-test.md: Axiom " r " maps to no test path"
        err = 1
      }
    }
    exit err
  }
' "$map" || failed=1

# (b) Writes each runnable block to $work/<line>.byn and each rejected block to $work/rejected-<line>.byn.
awk -v work="$work" '
  function bad(msg) { print "manifesto-examples: bayan-manifesto.md:" start ": " msg; errors = 1 }
  fence && /^```/ {
    if ($0 ~ /^```[ \t]*$/) {
      if (kind == "runnable") {
        if (!lines) bad("empty Bayan example")
        else close(out)
      } else if (kind == "rejected" && lines) {
        close(out)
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
      if (marker ~ /\(rejected by the compiler\)/) { kind = "rejected"; rejected++; out = work "/rejected-" NR ".byn" }
      else if (marker ~ /\(planned\)/) { kind = "planned"; planned++ }
      else { kind = "runnable"; runnable++; out = work "/" NR ".byn" }
    }
    marker = ""
    next
  }
  fence {
    if (kind == "runnable" || kind == "rejected") { print > out; if ($0 ~ /[^ \t]/) lines++ }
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
  bayan_exe="${BAYAN_EXE:-bayan}"
  if [ -n "${BAYAN_EXE:-}" ] && ! command -v "$bayan_exe" >/dev/null 2>&1; then
    fail "BAYAN_EXE '$bayan_exe' is not executable"
  elif command -v "$bayan_exe" >/dev/null 2>&1; then
    checked=0
    for f in "$work"/[0-9]*.byn; do
      [ -f "$f" ] && grep -qE '(^|[^A-Za-z0-9_.])main[[:space:]]*\(' "$f" || continue
      checked=$((checked + 1))
      line="$(basename "$f" .byn)"
      BAYAN_MAX_MEMORY=512M "$bayan_exe" check "$f" || fail "bayan-manifesto.md:$line: bayan check failed"
    done
    rejected_checked=0
    for f in "$work"/rejected-*.byn; do
      [ -f "$f" ] || continue
      rejected_checked=$((rejected_checked + 1))
      line="${f##*/rejected-}"; line="${line%.byn}"
      if BAYAN_MAX_MEMORY=512M "$bayan_exe" check "$f" >/dev/null 2>&1; then
        fail "bayan-manifesto.md:$line: rejected example unexpectedly passed bayan check"
      fi
    done
    echo "compile: checked $checked standalone main() and $rejected_checked rejected examples"
  else
    echo "compile: skipped, no bayan compiler on PATH"
  fi
fi

[ "$failed" = 0 ] && echo "manifesto-examples: ok"
exit "$failed"
