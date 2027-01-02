#!/usr/bin/env bash
# manifesto-examples.sh: passes on this repo, then on a fixture fails on a missing test path and on an empty or
# unclosed Bayan example.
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
reset() {
  : > "$t/repo/tests/cases/run/a.byn"
  echo '| I | `tests/cases/run/a.byn` |' > "$map"
  example '```csharp' 'let n = 3' '```'
}
# expect <what> <message fragment>: the script must fail and print the fragment.
expect() {
  local out
  out="$(BAYAN_DOCS_ROOT="$t/repo" bash "$s" 2>&1)" && fail "$1: passed"
  grep -qF "$2" <<<"$out" || fail "$1: no '$2' in: $out"
  reset
}

reset
BAYAN_DOCS_ROOT="$t/repo" bash "$s" >/dev/null || fail "clean fixture fails"
echo '| II | `tests/cases/run/missing.byn` |' >> "$map"
expect "missing test path" "tests/cases/run/missing.byn does not exist"
example '```csharp' '' '```'
expect "empty example" "empty Bayan example"
example '```csharp' 'let n = 3'
expect "unclosed example" "unclosed Bayan example"
example '```csharp' 'let n = 3' '' '```rust' '```'
expect "fence opened inside an example" "unclosed Bayan example"

echo "PASS: manifesto-examples.test.sh"
