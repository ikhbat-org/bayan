#!/usr/bin/env bash
# gen-diagnostics.sh on a fixture repo (test-fixture.sh): rows per status, counts, escaping, page links, determinism,
# --write, refusals of a bad hand-kept line and of a plan code that has a descriptor.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
t="$root/tmp/docs-gen-diagnostics-test"
rm -rf "$t" && mkdir -p "$t"
trap 'rm -rf "$t"' EXIT
. "$root/scripts/docs/test-fixture.sh"
docs_fixture "$t/repo"
sed -i.bak 's|^    gamma$|    gamma // target: 0xxx project|' "$t/repo/src/semantics/codes.byn" && rm "$t/repo/src/semantics/codes.byn.bak"
grep -q 'gamma // target' "$t/repo/src/semantics/codes.byn" || { echo "FAIL: fixture: gamma has no trailing comment" >&2; exit 1; }
bash "$t/repo/scripts/docs/gen-diagnostics.sh" --write
s="$t/repo/scripts/docs/gen-diagnostics.sh"; d="$t/repo/docs/DIAGNOSTICS.md"; h="$t/repo/docs/diagnostics-allocated.txt"
fail() { echo "FAIL: $1" >&2; exit 1; }
has() { grep -qxF "$1" "$d" || fail "DIAGNOSTICS.md lacks: $1"; }

has 'Version: 1.2.3-dev (matches `bayan --version`)'
has 'Revisions applied: 0001–0002'
has '| [BYN1005](diagnostics/BYN1005.md) | Alpha | Error | live | alpha `{0}` | characters and encoding |'
has '| BYN2021 | Gamma | Warning | live | a \| b needs "quotes" | members, `this`, visibility |'
has '| BYN1300 | RetiredBeta | Error | retired | retired: beta | expressions |'
has '| BYN3323 | Delta | Error | reserved | delta | change while borrowed |'
has '| BYN3326 | Old | Error | retired | old | change while borrowed |'
has '### BYN33xx: borrows and captures'
has '| BYN4903 | UnlikelyOnErrorReturn | Warning: redundant. |'
has '| BYN1813 | NegatedIsInput | `!(x is .s)`. // target: 19xx input form | `DiagnosticCodes.cs` round-4 block |'
has '| BYN8106 | - | a layer-2 sink | `docs/diagnostics-allocated.txt` |'
has '| BYN3326 | Old | retired in its page only | `docs/diagnostics-allocated.txt` |'
for row in '| live | 2 |' '| plan | 1 |' '| reserved | 3 |' '| retired | 2 |' '| total | 8 |'; do has "$row"; done
grep -q 'second form' "$d" && fail "the new(...) second form became a row"
[ "$(bash "$s")" = "$(cat "$d")" ] || fail "stdout differs from the --write output"
[ "$(bash "$s")" = "$(bash "$s")" ] || fail "output not deterministic"

cp "$h" "$t/h"
echo 'planned BYN9999 X note' >> "$h"
out="$(bash "$s" 2>&1)" && fail "bad status accepted"
grep -q "each line is" <<<"$out" || fail "no bad-line message: $out"
cp "$t/h" "$h"; echo 'plan BYN1005 Alpha note' >> "$h"
out="$(bash "$s" 2>&1)" && fail "plan code with a descriptor accepted"
grep -q "have a descriptor: BYN1005" <<<"$out" || fail "no clash message: $out"
cp "$t/h" "$h"; echo 'reserved BYN1813 X note' >> "$h"
out="$(bash "$s" 2>&1)" && fail "code listed twice accepted"
grep -q "listed twice" <<<"$out" || fail "no listed-twice message: $out"
cp "$t/h" "$h"
echo PASS
