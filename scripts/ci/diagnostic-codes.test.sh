#!/usr/bin/env bash
# Ported from DiagnosticCodesTests (spec 019 T27), one check per [Fact]. The code table is the registered table of docs/DIAGNOSTICS.md,
# which scripts/docs/gen-diagnostics.sh makes from the self-hosted message tables (scripts/docs/check.sh fails when it is stale); the
# round-4 reserved numbers are the `round4` rows of scripts/docs/data/csharp-facts.tsv. A doc example is compiled as
# `bayan check --diagnostics json tmp/diagnostic-codes/run/<name>/<code>.byn`, its own directory, as the C# compiled it alone.
#   codes-are-unique-and-well-formed, every-code-has-an-embedded-explanation (`bayan explain`), every-doc-belongs-to-a-code,
#   every-code-appears-in-a-golden-case, no-live-code-reuses-a-reserved-number, skip-list-names-existing-docs-and-still-needs-it,
#   allowed-extras-name-live-docs-and-still-need-them, every-doc-example-reports-its-own-code, complete-fix-blocks-compile-clean,
#   precondition-docs-name-requires-and-expects-and-example-612-agrees-with-its-fix, no-doc-bayan-block-ends-a-line-with-a-semicolon.
# BAYAN_EXE: the self-hosted driver; unset, bootstrap/bayan.c is built with cc into tmp/. bash 3.2, no dotnet.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
export LC_ALL=C
fail() { echo "FAIL $1"; exit 1; }
# no-live-code-reuses-a-reserved-number, its facts half first: it needs no driver, so diagnostic-codes-dup.test.sh reaches it
# before any other check can fail
facts="${BAYAN_FACTS:-scripts/docs/data/csharp-facts.tsv}"
reserved="$(awk -F'\t' '$1 == "round4" { print $2 }' "$facts")"
[ -n "$reserved" ] || fail "no-live-code-reuses-a-reserved-number: no round4 rows in $facts"
[ -z "$(sort <<<"$reserved" | uniq -d)" ] || fail "no-live-code-reuses-a-reserved-number: a reserved number twice"
bayan="${BAYAN_EXE:-}"
if [ -z "$bayan" ]; then
  bayan="$root/tmp/diagnostic-codes-bayan"
  cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w bootstrap/bayan.c bootstrap/bayan-rt.c -lm -o "$bayan" || fail "cannot build bootstrap/bayan.c"
fi
docs=docs/diagnostics
work="$root/tmp/diagnostic-codes"; rm -rf "$work"; mkdir -p "$work"

# The C# skip lists (DiagnosticCodesTests.cs UncompilableExamples, StructuralExamples, AllowedExtras, CompleteFixBlocks); the reasons
# are in the C# file.
uncompilable="BYN1005 BYN1043 BYN1004 BYN1017 BYN1305 BYN1030 BYN1032 BYN1049 BYN2028 BYN2002 BYN2043 BYN2033 BYN1911 BYN1931 BYN1921 BYN1912
  BYN1913 BYN1901 BYN1922 BYN1932 BYN1923 BYN1941 BYN0204 BYN2026 BYN2053 BYN2012 BYN2113 BYN3116 BYN2224 BYN2247 BYN2307 BYN2322 BYN2707 BYN2762 BYN8004 BYN0100
  BYN0103 BYN0105 BYN0104 BYN0801 BYN3403 BYN2523 BYN2524 BYN6213 BYN3221 BYN9003 BYN9004 BYN9103 BYN9106 BYN6004 BYN9104 BYN6013
  BYN0401 BYN0403 BYN0404 BYN0405 BYN0413 BYN0412 BYN0414 BYN0415 BYN0402 BYN0406 BYN0423 BYN0424 BYN0432 BYN0431 BYN0433 BYN0434 BYN0435 BYN0443 BYN0441 BYN9105
  BYN0106 BYN0107 BYN5004 BYN5006 BYN2931"
# Bayan only: BYN2931 (`params.resultStruct`) is a style lint off by default, so a lone example with no `package.byn` reports nothing.
# Bayan only: BYN5004 and BYN5006 are retired (Q1312, 0.5.9): a second unlabeled parameter is labeled by its own name.
# Bayan only: BYN0106, BYN0107 (plan 036) are `package.byn` diagnostics like BYN0100-BYN0105, BYN0801; their examples are manifests, not programs.
# Bayan only: BYN9105 (spec 031 D8) fires only on a compiler whose own machine is no Bayān target, so its example reports nothing
# on a supported host; tests/cases/diag/comptime-if-no-build-target.byn reaches it through an unknown `// target:`.
# Bayan only: BYN0401-BYN0443 (path dependencies, spec §19.2-19.3) need a package.byn and other directories, which a lone example file has not.
# Bayan only: BYN2247 is retired (plan 028, `take` on a narrowed optional returns the payload), so its example no longer reports it.
# Bayan only: BYN3221 (now NotSendable, BYN6403) and BYN6013 (027 T218-T219) are retired by phase 2 of the concurrency model.
structural="BYN1005 BYN1043 BYN1004 BYN1017 BYN1305 BYN1911 BYN1931 BYN1921 BYN1912 BYN1913 BYN1901 BYN1922 BYN1932 BYN1923 BYN1941 BYN2028 BYN2043
  BYN0204 BYN2053 BYN0100 BYN0103 BYN0105 BYN0104 BYN0801 BYN2523 BYN2524 BYN6213 BYN9003 BYN9004 BYN9103 BYN9106 BYN6004 BYN9104
  BYN0401 BYN0403 BYN0404 BYN0405 BYN0413 BYN0412 BYN0414 BYN0415 BYN0402 BYN0406 BYN0423 BYN0424 BYN0432 BYN0431 BYN0433 BYN0434 BYN0435 BYN0443 BYN0441
  BYN0106 BYN0107"
extras="BYN1833/BYN1103"
# Bayan only (BYN2037, Decision 2026-11-19): its doc example `G<i64> {}` also leaves the field `g` unset (BYN2203).
extras="$extras BYN2037/BYN2203"
no_entry=BYN0203
complete_fix="BYN2804 BYN2426 BYN2427 BYN7103 BYN7104 BYN4604"
in_list() { case " $(echo $2) " in (*" $1 "*) return 0 ;; (*) return 1 ;; esac; }

# blocks <file> <heading> <prefix>: the fenced blocks of the paragraph starting with <heading>, up to the next `**` line, as
# <prefix>1, <prefix>2, ...; prints the count
blocks() {
  awk -v h="$2" -v p="$3" '
    !at { if (index($0, h) == 1) at = 1; next }
    !open && /^\*\*/ { exit }
    /^```/ { if (open) { open = 0; close(f) } else { open = 1; n++; f = p n; printf "" > f } next }
    open { print > f }
    END { print n + 0 }' "$1"
}
# codes <file.byn>: `code severity` per diagnostic of `bayan check --diagnostics json`
codes() {
  "$bayan" check --diagnostics json "$1" 2>&1 | sed -nE 's/^\{"code":"([^"]*)","severity":"([^"]*)".*/\1 \2/p' || true
}
# compile <code> <source file> <name>: copies the source to its own directory as <code>.byn and prints its codes
compile() {
  local d="$work/run/$3"; mkdir -p "$d"; cp "$2" "$d/$1.byn"; codes "$d/$1.byn"
}

registered="$(awk '/^## Registered/ { f = 1; next } /^## / { f = 0 } f && /^\| \[?BYN/' docs/DIAGNOSTICS.md \
  | sed -E 's/^\| \[?(BYN[0-9]{4})[]| ].*/\1/')"
[ -n "$registered" ] || fail "no registered codes in docs/DIAGNOSTICS.md"

# codes-are-unique-and-well-formed
bad="$(grep -vE '^BYN[0-9]{4}$' <<<"$registered" || true)"; [ -z "$bad" ] || fail "codes-are-unique-and-well-formed: malformed $bad"
dup="$(sort <<<"$registered" | uniq -d)"; [ -z "$dup" ] || fail "codes-are-unique-and-well-formed: twice $dup"

# every-code-has-an-embedded-explanation
for c in $registered; do
  first="$("$bayan" explain "$c" 2>/dev/null | head -n 1 || true)"
  case "$first" in ("# $c:"*) ;; (*) fail "every-code-has-an-embedded-explanation: $c has no docs/diagnostics/$c.md in \`bayan explain\`" ;; esac
done

# every-doc-belongs-to-a-code
for f in "$docs"/*.md; do
  c="$(basename "$f" .md)"; grep -qxF "$c" <<<"$registered" || fail "every-doc-belongs-to-a-code: $f names no registered code"
done

# every-code-appears-in-a-golden-case: a retired code ("No longer reported") or a reserved one ("Not reported yet") cannot
expected="$work/expected.txt"
find tests/cases -type f ! -name '*.byn' ! -name '*.md' -exec cat {} + > "$expected"
missing=""
for c in $registered; do
  grep -qE 'No longer reported|Not reported yet' "$docs/$c.md" && continue
  grep -qF " $c:" "$expected" || missing="$missing $c"
done
[ -z "$missing" ] || fail "every-code-appears-in-a-golden-case: no golden case for$missing"

# no-live-code-reuses-a-reserved-number
reuse="$(comm -12 <(sort -u <<<"$reserved") <(sort -u <<<"$registered"))"
[ -z "$reuse" ] || fail "no-live-code-reuses-a-reserved-number: $reuse"

failures=""
# skip-list-names-existing-docs-and-still-needs-it
for c in $uncompilable $structural; do [ -f "$docs/$c.md" ] || failures="$failures
$c: skip entry names no doc"; done
for c in $structural; do in_list "$c" "$uncompilable" || failures="$failures
$c: structural entry is not in the skip list"; done
for c in $uncompilable; do
  in_list "$c" "$structural" && continue; [ -f "$docs/$c.md" ] || continue
  n="$(blocks "$docs/$c.md" "**Example" "$work/skip-$c-")"
  if [ "$n" = 0 ]; then failures="$failures
$c: the doc has no Bayan example block; add it to StructuralExamples"
  elif compile "$c" "$work/skip-$c-1" "skip-$c" | grep "^$c " >/dev/null; then failures="$failures
$c: the example now reports its own code; remove the skip entry"; fi
done
[ -z "$failures" ] || fail "skip-list-names-existing-docs-and-still-needs-it:$failures"

# allowed-extras-name-live-docs-and-still-need-them
for key in $extras; do
  c="${key%/*}"; x="${key#*/}"
  [ -f "$docs/$c.md" ] || { failures="$failures
$key: names no doc; remove the entry"; continue; }
  in_list "$c" "$uncompilable" && { failures="$failures
$key: the doc is in the skip list; remove the entry"; continue; }
  n="$(blocks "$docs/$c.md" "**Example" "$work/extra-$c-")"
  { [ "$n" != 0 ] && compile "$c" "$work/extra-$c-1" "extra-$c" | grep "^$x " >/dev/null; } || failures="$failures
$key: the example no longer reports $x; remove the entry"
done
[ -z "$failures" ] || fail "allowed-extras-name-live-docs-and-still-need-them:$failures"

# every-doc-example-reports-its-own-code
total="$(ls "$docs"/*.md | wc -l | tr -d ' ')"; skips="$(echo $uncompilable | wc -w | tr -d ' ')"
[ $((skips * 4)) -lt "$total" ] || fail "every-doc-example-reports-its-own-code: the skip list is over 25% of the docs"
for f in "$docs"/*.md; do
  c="$(basename "$f" .md)"; in_list "$c" "$uncompilable" && continue
  n="$(blocks "$f" "**Example" "$work/ex-$c-")"
  [ "$n" != 0 ] || { failures="$failures
$c: no example block"; continue; }
  b=1
  while [ "$b" -le "$n" ]; do
    at="$c"; [ "$n" = 1 ] || at="$c block $b"
    got="$(compile "$c" "$work/ex-$c-$b" "ex-$c-$b")"
    reported="$(cut -d' ' -f1 <<<"$got" | grep -v '^$' | awk '!s[$0]++' | tr '\n' ' ')"
    extra=""
    for e in $(awk '$2 == "error" { print $1 }' <<<"$got" | awk '!s[$0]++'); do
      [ "$e" = "$c" ] || [ "$e" = "$no_entry" ] || in_list "$c/$e" "$extras" || extra="$extra $e"
    done
    if ! grep -q "^$c " <<<"$got"; then failures="$failures
$at: reported [$reported]"
    elif [ -n "$extra" ]; then failures="$failures
$at: also reports [${extra# }]"; fi
    b=$((b + 1))
  done
done
[ -z "$failures" ] || fail "every-doc-example-reports-its-own-code:$failures"

# complete-fix-blocks-compile-clean
for c in $complete_fix; do
  n="$(blocks "$docs/$c.md" "**Fix" "$work/fix-$c-")"
  [ "$n" != 0 ] || { failures="$failures
$c: no fix block"; continue; }
  b=1
  while [ "$b" -le "$n" ]; do
    errs="$(compile "$c" "$work/fix-$c-$b" "fix-$c-$b" | awk -v ne="$no_entry" '$2 == "error" && $1 != ne { print $1 }' | awk '!s[$0]++' | tr '\n' ' ')"
    [ -z "$errs" ] || failures="$failures
$c: fix block $b reports [${errs% }]"
    b=$((b + 1))
  done
done
[ -z "$failures" ] || fail "complete-fix-blocks-compile-clean:$failures"

# precondition-docs-name-requires-and-expects-and-example-612-agrees-with-its-fix
for c in BYN7103 BYN7104; do
  grep -q requires "$docs/$c.md" && grep -q expects "$docs/$c.md" || fail "precondition-docs-name-requires-and-expects: $c"
done
blocks "$docs/BYN4604.md" "**Example" "$work/p612-ex-" >/dev/null; blocks "$docs/BYN4604.md" "**Fix" "$work/p612-fix-" >/dev/null
grep -qF "db.name" "$work/p612-fix-1" && grep -qF "string name" "$work/p612-ex-1" || fail "example-612-agrees-with-its-fix"

# no-doc-bayan-block-ends-a-line-with-a-semicolon: BYN1801 shows `;` on purpose in its first Example block; its fix blocks are checked
found="$(for f in "$docs"/*.md; do
  awk -v code="$(basename "$f" .md)" '
    !inb && /^\*\*Example/ { seen = 1 }
    /^```/ {
      inb = !inb; fence = $0; sub(/[ \t]+$/, "", fence)
      bayan = inb && (fence == "```" || fence == "```bayan" || fence == "```byn")
      if (inb) skipping = (code == "BYN1801" && seen); else if (skipping) { skipping = 0; seen = 0 }
      next }
    inb && bayan && !skipping && /;[ \t]*(\}|$)/ { print code ":" NR }' "$f"
done)"
[ -z "$found" ] || fail "no-doc-bayan-block-ends-a-line-with-a-semicolon: \`;\` ends a statement in a Bayan block: $(tr '\n' ' ' <<<"$found")"

# every-skill-example-compiles: the ```bayan blocks of skills/bayan/SKILL.md, the guide for an agent that writes Bayān. A block
# whose declarations stand alone (its tests) has no entry point.
n="$(awk -v p="$work/skill-" '
  /^```bayan$/ { open = 1; n++; f = p n; printf "" > f; next }
  /^```/ { if (open) { open = 0; close(f) } next }
  open { print > f }
  END { print n + 0 }' skills/bayan/SKILL.md)"
[ "$n" -gt 0 ] || fail "every-skill-example-compiles: skills/bayan/SKILL.md has no example"
b=1
while [ "$b" -le "$n" ]; do
  errs="$(compile main "$work/skill-$b" "skill-$b" | awk -v ne="$no_entry" '$1 != ne { print $1 }' | tr '\n' ' ')"
  [ -z "$errs" ] || failures="$failures
skills/bayan/SKILL.md block $b reports [${errs% }]"
  b=$((b + 1))
done
[ -z "$failures" ] || fail "every-skill-example-compiles:$failures"

echo "diagnostic-codes: ok ($(wc -w <<<"$registered" | tr -d ' ') codes, $total docs)"
