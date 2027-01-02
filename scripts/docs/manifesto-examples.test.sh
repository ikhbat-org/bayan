#!/usr/bin/env bash
# manifesto-examples.sh: passes on this repo, then on a fixture verifies missing test paths, Axioms I–X coverage,
# empty/unclosed examples, and --compile mode (with a mock BAYAN_EXE) for standalone main() and rejected blocks.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
s="$root/scripts/docs/manifesto-examples.sh"
mkdir -p "$root/tmp"
t="$(mktemp -d "$root/tmp/manifesto-test.XXXXXX")"
trap 'rm -rf "$t"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

BAYAN_DOCS_ROOT="$root" bash "$s" || fail "real repo fails"

mkdir -p "$t/repo/docs/manifesto" "$t/repo/tests/cases/run"
doc="$t/repo/docs/manifesto/bayan-manifesto.md"
map="$t/repo/docs/manifesto/axiom-to-test.md"
# example <line>...: a manifesto holding one *Bayān* marker, then the given lines.
example() { printf '%s\n' '*Bayān*' '' "$@" > "$doc"; }
write_axioms() {
  : > "$map"
  for rom in I II III IV V VI VII VIII IX X; do
    printf '| %s. Axiom | desc | `tests/cases/run/a.byn` |\n' "$rom" >> "$map"
  done
}
reset() {
  : > "$t/repo/tests/cases/run/a.byn"
  write_axioms
  example '```csharp' 'let n = 3' '```'
}
# expect <what> <message fragment> [extra args...]: the script must fail and print the fragment.
expect() {
  local what="$1" frag="$2"; shift 2
  local out
  out="$(BAYAN_DOCS_ROOT="$t/repo" bash "$s" "$@" 2>&1)" && fail "$what: passed"
  grep -qF "$frag" <<<"$out" || fail "$what: no '$frag' in: $out"
  reset
}

reset
BAYAN_DOCS_ROOT="$t/repo" bash "$s" >/dev/null || fail "clean fixture fails"
echo '| X. Extra | desc | `tests/cases/run/missing.byn` |' >> "$map"
expect "missing test path" "tests/cases/run/missing.byn does not exist"
grep -v '^| VII\.' "$map" > "$t/map.tmp" && mv "$t/map.tmp" "$map"
expect "missing axiom VII" "axiom-to-test.md: missing Axiom VII"
sed 's/^| IX\..*/| IX. Axiom | desc | none |/' "$map" > "$t/map.tmp" && mv "$t/map.tmp" "$map"
expect "axiom without test path" "axiom-to-test.md: Axiom IX maps to no test path"
example '```csharp' '' '```'
expect "empty example" "empty Bayan example"
example '```csharp' 'let n = 3'
expect "unclosed example" "unclosed Bayan example"
example '```csharp' 'let n = 3' '' '```rust' '```'
expect "fence opened inside an example" "unclosed Bayan example"

# --compile with a mock BAYAN_EXE: passes when file does NOT contain FAIL_CHECK, fails when it contains FAIL_CHECK.
mock="$t/mock-bayan"
cat > "$mock" <<'EOF'
#!/usr/bin/env bash
[ "${1:-}" = "check" ] || { echo "mock-bayan: unexpected subcommand: ${1:-}" >&2; exit 2; }
if grep -qF "FAIL_CHECK" "$2"; then
  echo "mock error: FAIL_CHECK" >&2
  exit 1
fi
exit 0
EOF
chmod +x "$mock"

# Clean --compile: standalone main() passes and rejected block fails check.
printf '%s\n' \
  '*Bayān*' '' '```csharp' 'void main() { let n = 1 }' '```' '' \
  '*Bayān (rejected by the compiler)*' '' '```csharp' 'FAIL_CHECK' '```' > "$doc"
out="$(BAYAN_DOCS_ROOT="$t/repo" BAYAN_EXE="$mock" bash "$s" --compile 2>&1)" || fail "clean --compile failed: $out"
grep -qF "compile: checked 1 standalone main() and 1 rejected examples" <<<"$out" || fail "unexpected compile summary: $out"

# Standalone main() failing check must fail --compile.
printf '%s\n' '*Bayān*' '' '```csharp' 'void main() { FAIL_CHECK }' '```' > "$doc"
out="$(BAYAN_DOCS_ROOT="$t/repo" BAYAN_EXE="$mock" bash "$s" --compile 2>&1)" && fail "failing main() passed --compile"
grep -qF "bayan check failed" <<<"$out" || fail "failing main() missing error: $out"

# Rejected block passing check must fail --compile.
printf '%s\n' '*Bayān (rejected by the compiler)*' '' '```csharp' 'let ok = 1' '```' > "$doc"
out="$(BAYAN_DOCS_ROOT="$t/repo" BAYAN_EXE="$mock" bash "$s" --compile 2>&1)" && fail "passing rejected block passed --compile"
grep -qF "rejected example unexpectedly passed bayan check" <<<"$out" || fail "passing rejected block missing error: $out"

# Explicit non-existent BAYAN_EXE must fail --compile rather than silently skipping.
reset
out="$(BAYAN_DOCS_ROOT="$t/repo" BAYAN_EXE="$t/no-such-bayan" bash "$s" --compile 2>&1)" && fail "bad BAYAN_EXE passed --compile"
grep -qF "is not executable" <<<"$out" || fail "bad BAYAN_EXE missing error: $out"

echo "PASS: manifesto-examples.test.sh"
