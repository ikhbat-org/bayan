#!/usr/bin/env bash
# roadmap-check.sh: passes on the repo, then fails on a fixture copy with a forward dependency,
# a missing series file, and a mismatched compartment row.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
t="$(mktemp -d)"
trap 'rm -rf "$t"' EXIT
s="$root/scripts/docs/roadmap-check.sh"
fail() { echo "FAIL: $1" >&2; exit 1; }
run() { BAYAN_DOCS_ROOT="$1" bash "$s"; }
reset() {
  rm -rf "$t/repo" && mkdir -p "$t/repo/docs"
  cp -R "$root/docs/bayan-roadmap.md" "$root/docs/roadmap" "$t/repo/docs/"
}
# edit <file under docs> <sed script>
edit() { sed "$2" "$t/repo/docs/$1" > "$t/edit" && cp "$t/edit" "$t/repo/docs/$1"; }
# expect <what> <message fragment>: roadmap-check.sh must exit 1 and print the fragment.
expect() {
  local out rc=0
  out="$(run "$t/repo" 2>&1)" || rc=$?
  [ "$rc" = 1 ] || fail "$1: exit $rc: $out"
  grep -qF "$2" <<<"$out" || fail "$1: no '$2' in: $out"
  reset
}

run "$root" || fail "repo fails"
reset
run "$t/repo" || fail "clean fixture fails"

edit roadmap/0.7.md 's/^\*\*Needs:\*\* `0\.6\.5`/**Needs:** `0.8`/'
expect "forward dependency in series file" "docs/roadmap/0.7.md:4: 0.7 needs later 0.8"

edit bayan-roadmap.md 's/\*\*Needs:\*\* `0\.7` (derives/**Needs:** `0.10.0` (derives/'
expect "forward dependency in main file" "0.9 needs later 0.10.0"

rm "$t/repo/docs/roadmap/0.8.md"
expect "missing series file" "docs/roadmap/0.8.md is linked from docs/bayan-roadmap.md but is missing"

edit roadmap/0.7.md 's/\*\*0\.7\.8\*\*/**0.7.88**/'
expect "row only in series file" "release 0.7.88 is in docs/roadmap/0.7.md but not in docs/bayan-roadmap.md"

edit bayan-roadmap.md '/^| 0\.7\.8 |/s/0\.7\.8/0.7.87/'
expect "row only in main file" "release 0.7.87 is in docs/bayan-roadmap.md but not in docs/roadmap/0.7.md"

echo "PASS: roadmap-check"
