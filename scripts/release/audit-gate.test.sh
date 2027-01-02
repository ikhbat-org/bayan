#!/usr/bin/env bash
# Tests scripts/release/audit-gate.sh: the checkout passes for 0.6.2 and fails for an unaudited minor (0.99.0);
# in a fixture tree an open HIGH (checkbox or table row) fails with file:line, a closed HIGH or open MEDIUM passes,
# both docs/audits/<date>-<slug>/summary.md and docs/audits/<date>-X.Y-audit.md satisfy the minor report check,
# and a missing/mismatched minor report fails.
set -euo pipefail
unset BAYAN_RELEASE_ROOT
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
gate="$root/scripts/release/audit-gate.sh"
tmp="$(mktemp -d "${TMPDIR:-/tmp}/audit-gate-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

bash "$gate" 0.6.2 >/dev/null || fail "the checkout does not pass for 0.6.2"
rc=0; bash "$gate" 0.99.0 > "$tmp/out" 2>&1 || rc=$?
[ "$rc" = 1 ] && grep -qF "no audit report found for 0.99" "$tmp/out" || fail "checkout passed for unaudited minor 0.99.0 (rc=$rc)"

# Roadmap layout: docs/audits/<YYYY-MM-DD>-<slug>/summary.md with Release: 0.6.0 satisfies 0.6.2.
report="$tmp/docs/audits/2027-01-01-full codebase/summary.md"
mkdir -p "$tmp/docs/audits/2027-01-01-full codebase"
# expect <exit> <line>: the gate's status on a report holding <line> on line 3.
expect() {
  local rc=0
  printf '# Audit 0.6\nRelease: 0.6.0\n%s\n' "$2" > "$report"
  bash "$gate" 0.6.2 --root "$tmp" > "$tmp/out" 2>&1 || rc=$?
  [ "$rc" = "$1" ] || fail "exit $rc, want $1, for: $2"
  [ "$1" != 1 ] || grep -qF "$report:3: " "$tmp/out" || fail "no file:line for: $2"
}
expect 1 '- [ ] **HIGH:** use after free'
expect 0 '- [x] **HIGH:** use after free'
expect 0 '- [ ] **MEDIUM:** slow path'
expect 1 '| HIGH | OPEN |'
expect 0 '| HIGH | FIXED |'
expect 1 '| A1 | **HIGH** | `src/x.byn` | Open (tracked) |'
expect 0 'The marker is `- [ ] **HIGH:**`.'

# Minor mismatch: a 0.6 report must not satisfy 0.7.0 or 0.60.0.
printf '# Audit 0.6\nRelease: 0.6.0\n- [x] **HIGH:** done\n' > "$report"
for ver in 0.7.0 0.60.0; do
  rc=0; bash "$gate" "$ver" --root "$tmp" > "$tmp/out" 2>&1 || rc=$?
  [ "$rc" = 1 ] && grep -qF "no audit report found" "$tmp/out" || fail "0.6 report satisfied $ver (rc=$rc)"
done

# A non-summary file inside a dated subdir does NOT satisfy the minor report requirement, but its open HIGH still blocks.
rm -f "$report"
wave="$tmp/docs/audits/2027-01-01-full codebase/wave1.md"
printf '# Wave 1\nRelease: 0.6.2\n- [x] **HIGH:** ok\n' > "$wave"
rc=0; bash "$gate" 0.6.2 --root "$tmp" > "$tmp/out" 2>&1 || rc=$?
[ "$rc" = 1 ] && grep -qF "no audit report found for 0.6" "$tmp/out" || fail "non-summary wave1.md satisfied minor report check (rc=$rc)"

# Single-file legacy/checklist layout: docs/audits/<YYYY-MM-DD>-0.6-audit.md passes even without a Release: line.
single="$tmp/docs/audits/2027-01-02-0.6-audit.md"
printf '# Audit 0.6\n- [x] **HIGH:** closed\n' > "$single"
bash "$gate" 0.6.2 --root "$tmp" >/dev/null || fail "single-file 2027-01-02-0.6-audit.md did not satisfy 0.6.2"
# An open HIGH in wave1.md still blocks even when single-file minor report is clean.
printf '# Wave 1\nRelease: 0.5.11\n- [ ] **HIGH:** old finding\n' > "$wave"
rc=0; bash "$gate" 0.6.2 --root "$tmp" > "$tmp/out" 2>&1 || rc=$?
[ "$rc" = 1 ] && grep -qF "$wave:3: " "$tmp/out" || fail "open HIGH in earlier minor wave1.md did not block (rc=$rc)"
rm -f "$wave"

# A single-file report whose Release: header says unscheduled must NOT satisfy the minor check even if filename has 0.6.
printf '# Audit 0.6\nRelease: unscheduled\n' > "$single"
rc=0; bash "$gate" 0.6.2 --root "$tmp" > "$tmp/out" 2>&1 || rc=$?
[ "$rc" = 1 ] && grep -qF "no audit report found for 0.6" "$tmp/out" || fail "Release: unscheduled satisfied 0.6.2 (rc=$rc)"

# BAYAN_RELEASE_ROOT is honoured.
printf '# Audit 0.6\nRelease: 0.6.2\n- [ ] **HIGH:** x\n' > "$single"
rc=0; BAYAN_RELEASE_ROOT="$tmp" bash "$gate" 0.6.2 >/dev/null 2>&1 || rc=$?
[ "$rc" = 1 ] || fail "BAYAN_RELEASE_ROOT is not honoured"
echo "audit-gate.test: PASS"
