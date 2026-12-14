#!/usr/bin/env bash
# Tests session-2026-12-14-wlt1.sh with a fake ssh that records the PowerShell body and exits with FAKE_RC.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd -P)"
root="$(cd "$here/../.." && pwd -P)"
t="$root/tmp/cleanup-test-1214w"
rm -rf "$t"; mkdir -p "$t"
cat > "$t/fake-ssh" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$@" > "$FAKE_LOG"
echo "** WARNING: connection is not using a post-quantum key exchange algorithm."
echo "would remove X"
exit "${FAKE_RC:-0}"
EOF
chmod +x "$t/fake-ssh"
export SESSION1214W_SSH="$t/fake-ssh" FAKE_LOG="$t/args"
s="$here/session-2026-12-14-wlt1.sh"
pass=0; fail=0
check() { if eval "$2"; then pass=$((pass+1)); else echo "FAIL: $1"; fail=$((fail+1)); fi; }

out=$(bash "$s" 2>&1) && rc=0 || rc=$?
check "dry run exit 0" '[ $rc = 0 ]'
check "dry run sends E=0" 'grep -q "^\$E=0;" "$t/args"'
check "default host wlt1" 'sed -n 2p "$t/args" | grep -qx wlt1'
check "loose files listed" 'grep -q "compiler.tar" "$t/args" && grep -q "wlt1-mutex.ps1" "$t/args"'
check "clone not sent without --release-clone" '! grep -q "bayan-rel055w" "$t/args"'
check "clone kept note" 'printf "%s" "$out" | grep -q "pass --release-clone"'
check "pq warning filtered" '! printf "%s" "$out" | grep -q post-quantum'

bash "$s" -e --release-clone >/dev/null 2>&1 && rc=0 || rc=$?
check "execute sends E=1" 'grep -q "^\$E=1;" "$t/args"'
check "release clone sent" 'grep -q "bayan-rel055w" "$t/args"'
check "execute success exit 0" '[ $rc = 0 ]'

FAKE_RC=1 bash "$s" -e >/dev/null 2>&1 && rc=0 || rc=$?
check "remote failure under -e: exit 1" '[ $rc = 1 ]'
FAKE_RC=1 bash "$s" >/dev/null 2>&1 && rc=0 || rc=$?
check "remote failure in dry run: exit 0" '[ $rc = 0 ]'

bash "$s" --host -x >/dev/null 2>&1 && rc=0 || rc=$?
check "host starting with - refused" '[ $rc = 2 ]'
bash "$s" --bogus >/dev/null 2>&1 && rc=0 || rc=$?
check "unknown flag refused" '[ $rc = 2 ]'

rm -rf "$t"
echo "$pass passed, $fail failed"
[ $fail = 0 ]
