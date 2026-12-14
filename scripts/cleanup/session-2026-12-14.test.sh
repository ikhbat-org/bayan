#!/usr/bin/env bash
# Tests section 1 of session-2026-12-14.sh (installs) against a fake HOME.
set -euo pipefail
export SESSION1214_INSTALLS_ONLY=1
here="$(cd "$(dirname "$0")" && pwd -P)"
root="$(cd "$here/../.." && pwd -P)"
t="$root/tmp/cleanup-test-1214"
rm -rf "$t"; mkdir -p "$t/.local/opt" "$t/.local/bin"
for v in 0.4.4 0.5.4 0.5.5 0.5.10; do mkdir "$t/.local/opt/bayan-$v-macos-arm64"; done
touch "$t/.local/opt/bayan-0.5.4-macos-arm64/bayan" "$t/.local/opt/bayan-0.5.4-macos-arm64/bayan-lsp"
ln -s "$t/.local/opt/bayan-0.5.4-macos-arm64/bayan" "$t/.local/bin/bayan"
(cd "$t/.local/bin" && ln -s ../opt/bayan-0.5.4-macos-arm64/bayan-lsp bayan-lsp)
pass=0; fail=0
check() { if eval "$2"; then pass=$((pass+1)); else echo "FAIL: $1"; fail=$((fail+1)); fi; }

out=$(HOME="$t" bash "$here/session-2026-12-14.sh" 2>&1 || true)
check "dry run removes nothing" '[ -d "$t/.local/opt/bayan-0.4.4-macos-arm64" ]'
check "dry run names the old install" 'printf "%s" "$out" | grep -q "would remove $t/.local/opt/bayan-0.4.4-macos-arm64"'

HOME="$t" bash "$here/session-2026-12-14.sh" -e >/dev/null 2>&1 || true
check "older install removed" '[ ! -e "$t/.local/opt/bayan-0.4.4-macos-arm64" ]'
check "linked install kept" '[ -d "$t/.local/opt/bayan-0.5.4-macos-arm64" ]'
check "newer unlinked install kept" '[ -d "$t/.local/opt/bayan-0.5.5-macos-arm64" ]'
check "version sort, not text sort" '[ -d "$t/.local/opt/bayan-0.5.10-macos-arm64" ]'

rm -f "$t/.local/bin/bayan"
out=$(HOME="$t" bash "$here/session-2026-12-14.sh" -e 2>&1) && rc=0 || rc=$?
check "no link: refuses" 'printf "%s" "$out" | grep -q "refuse: ~/.local/bin/bayan"'
check "no link: exit 1 under -e" '[ $rc = 1 ]'
check "no link: installs untouched" '[ -d "$t/.local/opt/bayan-0.5.5-macos-arm64" ]'

mkdir -p "$t/dev/bin"; touch "$t/dev/bin/bayan"; ln -s "$t/dev/bin/bayan" "$t/.local/bin/bayan"
out=$(HOME="$t" bash "$here/session-2026-12-14.sh" -e 2>&1) && rc=0 || rc=$?
check "dev-build link: refuses" 'printf "%s" "$out" | grep -q "refuse: ~/.local/bin/bayan"'
check "dev-build link: installs untouched" '[ -d "$t/.local/opt/bayan-0.5.5-macos-arm64" ]'

rm -rf "$t/.local/opt"/* "$t/.local/bin/bayan"
for v in 0.5.4 0.5.5-rc1 0.5.5; do mkdir "$t/.local/opt/bayan-$v-macos-arm64"; done
touch "$t/.local/opt/bayan-0.5.5-rc1-macos-arm64/bayan"
ln -s "$t/.local/opt/bayan-0.5.5-rc1-macos-arm64/bayan" "$t/.local/bin/bayan"
HOME="$t" bash "$here/session-2026-12-14.sh" -e >/dev/null 2>&1 || true
check "rc linked: final release of the same version kept" '[ -d "$t/.local/opt/bayan-0.5.5-macos-arm64" ]'
check "rc linked: older release removed" '[ ! -e "$t/.local/opt/bayan-0.5.4-macos-arm64" ]'

rm -rf "$t"
echo "$pass passed, $fail failed"
[ $fail = 0 ]
