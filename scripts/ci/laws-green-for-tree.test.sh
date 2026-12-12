#!/usr/bin/env bash
# Tests scripts/ci/laws-green-for-tree.sh against a fake gh on PATH: no artifact exits 1 with the message; one live artifact
# exits 0; one expired artifact exits 1; no argument exits 2.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
s="$root/scripts/ci/laws-green-for-tree.sh"
mkdir -p "$root/tmp"; t="$(mktemp -d "$root/tmp/laws-green-test.XXXXXX")"
trap 'rm -rf "$t"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
mkdir "$t/bin"
cat > "$t/bin/gh" <<'EOG'
#!/usr/bin/env bash
# fake gh: logs its arguments, prints $FAKE_JSON
printf '%s\n' "$*" >> "$FAKE_LOG"
printf '%s\n' "$FAKE_JSON"
EOG
chmod +x "$t/bin/gh"
run() { : > "$t/log"; rc=0; env PATH="$t/bin:$PATH" GITHUB_REPOSITORY=o/r FAKE_LOG="$t/log" "$@" > "$t/out" 2>&1 || rc=$?; }

run FAKE_JSON='{"total_count":0,"artifacts":[]}' bash "$s" abc123
[ $rc = 1 ] || fail "count 0 exited $rc"
grep -qx 'no green laws run for tree abc123: run the release dry run (PR into main or workflow_dispatch) first' "$t/out" || fail "no message: $(cat "$t/out")"
grep -qx 'api repos/o/r/actions/artifacts?name=laws-green-abc123' "$t/log" || fail "wrong query: $(cat "$t/log")"

run FAKE_JSON='{"total_count":1,"artifacts":[{"expired":false}]}' bash "$s" abc123
[ $rc = 0 ] || fail "live artifact exited $rc: $(cat "$t/out")"

run FAKE_JSON='{"total_count":1,"artifacts":[{"expired":true}]}' bash "$s" abc123
[ $rc = 1 ] || fail "expired artifact exited $rc"

run FAKE_JSON='{}' bash "$s"
[ $rc = 2 ] || fail "no argument exited $rc"
echo "laws-green-for-tree tests passed"
