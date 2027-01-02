#!/usr/bin/env bash
# gen-status.sh on a fixture repo (test-fixture.sh): keyword kinds, stdlib receivers, the hand-kept text kept, the
# header rewritten, determinism, refusal of a missing marker.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
t="$root/tmp/docs-gen-status-test"
rm -rf "$t" && mkdir -p "$t"
trap 'rm -rf "$t"' EXIT
. "$root/scripts/docs/test-fixture.sh"
docs_fixture "$t/repo"
s="$t/repo/scripts/docs/gen-status.sh"; d="$t/repo/docs/STATUS.md"
fail() { echo "FAIL: $1" >&2; exit 1; }
has() { grep -qxF "$1" "$d" || fail "STATUS.md lacks: $1"; }

has '| `struct` | keyword | `src/lexer/tokens.byn:3` |'
has '| `error` | contextual | `src/lexer/tokens.byn:4` |'
has '| `actor` | reserved | `src/lexer/tokens.byn:6` |'
has '| Callbacks | `call` | static | `src/semantics/callbacks.byn:2` |'
has '| Callbacks | `reserve` | static | `src/semantics/callbacks.byn:2` |'
has '| File | `read` | method | `src/semantics/builtins.byn:29` |'
has '| Io | `open` | static | `src/semantics/builtins.byn:2` |'
has '| IoInput | `readAllBytes` | method | `src/semantics/builtins.byn:80` |'
has '| List | `append` | method | `src/semantics/builtins.byn:72` |'
has '| List | `where` | method | `src/semantics/listquery.byn:2` |'
has '| List<string> | `joined` | method | `src/semantics/builtins.byn:71` |'
has '| Reserved | `arm` | method | `src/semantics/callbacks.byn:7` |'
has '| Span<string> | `joined` | method | `src/semantics/builtins.byn:67` |'
has '| Text | `copy` | method | `src/semantics/builtins.byn:56` |'
has '| Text | `length` | property | `src/semantics/builtins.byn:41` |'
has '| Utf16 | `copy` | method | `src/semantics/builtins.byn:62` |'
has '| Utf8 | `decode` | static | `src/semantics/builtins.byn:18` |'
has '| rune | `value` | property | `src/semantics/builtins.byn:48` |'
has '| string | `length` | property | `src/semantics/builtins.byn:41` |'
has '| string | `utf16` | property | `src/semantics/builtins.byn:42` |'
for line in 'Hand-kept intro.' '| `then` | round 4 | proposed | none |' '| units | SPEC | spec-only | none |' 'Hand-kept tail.'; do has "$line"; done
[ "$(bash "$s")" = "$(cat "$d")" ] || fail "regenerating changed the output"

rm -f "$t/repo/scripts/docs/data/csharp-facts.tsv"
[ "$(bash "$s")" = "$(cat "$d")" ] || fail "gen-status.sh still depends on csharp-facts.tsv"

printf '# 0003 — Third\n' > "$t/repo/docs/revisions/0003-third.md"
sed -i.bak 's/^Version: .*/Version: 9.9.9 (matches `bayan --version`)/' "$d"
bash "$s" --write
has 'Version: 1.2.3-dev (matches `bayan --version`)'
has 'Revisions applied: 0001–0003'

grep -v '^<!-- end generated: stdlib -->$' "$d" > "$t/s" && cat "$t/s" > "$d"
out="$(bash "$s" 2>&1)" && fail "missing marker accepted"
grep -q "needs one '<!-- generated: stdlib -->'" <<<"$out" || fail "no marker message: $out"
echo PASS
