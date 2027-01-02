#!/usr/bin/env bash
# Tests scripts/release/audit-gate.sh: the checkout passes for 0.6.2; in a fixture tree an open HIGH (checkbox or
# table row) fails with file:line, and a closed HIGH or an open MEDIUM passes.
set -euo pipefail
unset BAYAN_RELEASE_ROOT
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
gate="$root/scripts/release/audit-gate.sh"
tmp="$(mktemp -d "${TMPDIR:-/tmp}/audit-gate-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

bash "$gate" 0.6.2 >/dev/null || fail "the checkout does not pass for 0.6.2"

report="$tmp/docs/audits/sub dir/2027-01-01-audit.md"
mkdir -p "$tmp/docs/audits/sub dir"
# expect <exit> <line>: the gate's status on a report holding <line> on line 2.
expect() {
  local rc=0
  printf '# Audit 0.6\n%s\n' "$2" > "$report"
  bash "$gate" 0.6.2 --root "$tmp" > "$tmp/out" 2>&1 || rc=$?
  [ "$rc" = "$1" ] || fail "exit $rc, want $1, for: $2"
  [ "$1" != 1 ] || grep -qF "$report:2: " "$tmp/out" || fail "no file:line for: $2"
}
expect 1 '- [ ] **HIGH:** use after free'
expect 0 '- [x] **HIGH:** use after free'
expect 0 '- [ ] **MEDIUM:** slow path'
expect 1 '| HIGH | OPEN |'
expect 0 '| HIGH | FIXED |'
expect 1 '| A1 | **HIGH** | `src/x.byn` | Open (tracked) |'
expect 0 'The marker is `- [ ] **HIGH:**`.'

printf -- '- [ ] **HIGH:** x\n' > "$report"
rc=0; BAYAN_RELEASE_ROOT="$tmp" bash "$gate" 0.6.2 >/dev/null 2>&1 || rc=$?
[ "$rc" = 1 ] || fail "BAYAN_RELEASE_ROOT is not honoured"
echo "audit-gate.test: PASS"
