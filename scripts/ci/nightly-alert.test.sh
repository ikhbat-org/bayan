#!/usr/bin/env bash
# Tests scripts/ci/nightly-alert.sh against a fake gh on PATH: an open issue with the workflow's title gets a comment holding the
# run URL and the failed jobs (a differently titled issue is left alone); no such issue opens one; a failing gh exits nonzero.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
s="$root/scripts/ci/nightly-alert.sh"
mkdir -p "$root/tmp"; t="$(mktemp -d "$root/tmp/nightly-alert-test.XXXXXX")"
trap 'rm -rf "$t"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
mkdir "$t/bin"
cat > "$t/bin/gh" <<'EOG'
#!/usr/bin/env bash
# fake gh: logs its arguments; `issue list` prints $FAKE_ISSUES (number, tab, title per line); FAKE_FAIL=1 fails every call
printf '%s\n' "$*" >> "$FAKE_LOG"
[ "${FAKE_FAIL:-}" != 1 ] || { echo "gh: boom" >&2; exit 1; }
if [ "$1 $2" = "issue list" ]; then printf '%b' "${FAKE_ISSUES:-}"; fi
EOG
chmod +x "$t/bin/gh"
run() { : > "$t/log"; rc=0; env PATH="$t/bin:$PATH" FAKE_LOG="$t/log" "$@" bash "$s" result-cache-nightly https://example.test/run/7 "record verify-golden" > "$t/out" 2>&1 || rc=$?; }

run FAKE_ISSUES='3\tsomething else\n12\tresult-cache-nightly is failing\n'
[ $rc = 0 ] || fail "open-issue case exited $rc: $(cat "$t/out")"
grep -q '^issue comment 12 --body .*https://example.test/run/7' "$t/log" || fail "no comment on issue 12 with the run URL: $(cat "$t/log")"
grep -q 'record verify-golden' "$t/log" || fail "the comment does not name the failed jobs"
! grep -q 'issue create' "$t/log" || fail "opened a new issue though one was open"
grep -qF -- '--search result-cache-nightly is failing in:title' "$t/log" || fail "missing --search title filter: $(cat "$t/log")"

run FAKE_ISSUES='3\tresult-cache-nightly is failing again\n'
[ $rc = 0 ] || fail "no-issue case exited $rc: $(cat "$t/out")"
grep -q '^issue create --title result-cache-nightly is failing --body .*https://example.test/run/7' "$t/log" || fail "no issue opened: $(cat "$t/log")"
! grep -q 'issue comment' "$t/log" || fail "commented on an issue with another title"

run FAKE_FAIL=1
[ $rc != 0 ] || fail "a failing gh exited 0"

# Spec 039 R5: separate suite and tracking failure sections when --suite / --tracking are passed.
: > "$t/log"; rc=0
env PATH="$t/bin:$PATH" FAKE_LOG="$t/log" FAKE_ISSUES='' \
  bash "$s" result-cache-nightly https://example.test/run/8 "verify-golden record" \
    --suite "record-golden-1 (scripts/test.sh exit 1)" \
    --tracking "verify-golden-2 (UNDECLARED/SOUNDNESS)" > "$t/out" 2>&1 || rc=$?
[ $rc = 0 ] || fail "bucketed alert exited $rc: $(cat "$t/out")"
grep -qF 'Suite failures: record-golden-1 (scripts/test.sh exit 1)' "$t/log" || fail "missing Suite failures section: $(cat "$t/log")"
grep -qF 'Tracking failures (UNDECLARED/SOUNDNESS): verify-golden-2 (UNDECLARED/SOUNDNESS)' "$t/log" || fail "missing Tracking failures section: $(cat "$t/log")"

# Empty suite with tracking failure explicitly reports `Suite failures: none`.
: > "$t/log"; rc=0
env PATH="$t/bin:$PATH" FAKE_LOG="$t/log" FAKE_ISSUES='' \
  bash "$s" result-cache-nightly https://example.test/run/9 "verify-golden" \
    --suite "" --tracking "verify-golden-1 (UNDECLARED/SOUNDNESS)" > "$t/out" 2>&1 || rc=$?
[ $rc = 0 ] || fail "tracking-only alert exited $rc: $(cat "$t/out")"
grep -qF 'Suite failures: none' "$t/log" || fail "missing 'Suite failures: none': $(cat "$t/log")"
grep -qF 'Tracking failures (UNDECLARED/SOUNDNESS): verify-golden-1 (UNDECLARED/SOUNDNESS)' "$t/log" || fail "missing tracking failure: $(cat "$t/log")"

# Unknown flag exits 2.
rc=0; env PATH="$t/bin:$PATH" FAKE_LOG="$t/log" bash "$s" a b c --bogus > /dev/null 2>&1 || rc=$?
[ $rc = 2 ] || fail "unknown flag exited $rc, not 2"
echo "nightly-alert tests passed"
