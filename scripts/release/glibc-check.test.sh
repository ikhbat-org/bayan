#!/usr/bin/env bash
# Tests scripts/release/glibc-check.sh and glibc-cc.sh with a stub objdump (no ELF needed), and that release.yml wires both.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
chk="$root/scripts/release/glibc-check.sh"; cc="$root/scripts/release/glibc-cc.sh"; wf="$root/.github/workflows/release.yml"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/glibc-check-test.XXXXXX")"; mkdir -p "$tmp/bin"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
# the stub prints the file's content for `objdump -T <file>`
printf '#!/bin/sh\n[ "$1" = -T ] && cat "$2"\n' > "$tmp/bin/objdump"; chmod +x "$tmp/bin/objdump"
run() { PATH="$tmp/bin:$PATH" bash "$chk" "$@"; }
printf '0000 g DF .text 0 GLIBC_2.2.5 memcpy\n0000 g DF .text 0 GLIBC_2.28 fcntl64\n0000 g DF .text 0 GLIBC_2.17 dlopen\n' > "$tmp/ok"
printf '0000 g DF .text 0 GLIBC_2.2.5 memcpy\n0000 g DF .text 0 (GLIBC_2.39) pidfd_spawn\n0000 g DF .text 0 GLIBC_2.9 x\n' > "$tmp/bad"
printf '0000 g DF .text 0 *UND* strlen\n' > "$tmp/none"
out=$(run "$tmp/ok") || fail "2.28 and below refused"
grep -q 'GLIBC_2.28' <<<"$out" || fail "versions not listed"
# 2.9 < 2.17 numerically, not as text
[ "$(grep -c '^  GLIBC_' <<<"$(run "$tmp/bad" 2.99 2>&1 || true)")" = 3 ] || fail "versions not listed one per line"
if out=$(run "$tmp/bad" 2>&1); then fail "GLIBC_2.39 accepted at max 2.28"; fi
grep -q 'GLIBC_2.39  ABOVE 2.28' <<<"$out" || fail "the offending version is not named"
grep -q 'GLIBC_2.9$' <<<"$out" || fail "2.9 flagged or missing (version sort)"
run "$tmp/bad" 2.39 >/dev/null || fail "max 2.39 refused 2.39"
if run "$tmp/ok" 2.17 >/dev/null 2>&1; then fail "2.28 accepted at max 2.17"; fi
run "$tmp/none" >/dev/null || fail "a binary with no GLIBC symbols refused"
set +e; run "$tmp/missing" >/dev/null 2>&1; [ $? = 2 ] || fail "missing file is not exit 2"; run >/dev/null 2>&1; [ $? = 2 ] || fail "no args is not exit 2"
run "$tmp/ok" abc >/dev/null 2>&1; [ $? = 2 ] || fail "bad max is not exit 2"; set -e
# glibc-cc.sh
[ "$(bash "$cc" linux-x64 /opt/zig/zig)" = "/opt/zig/zig cc -target x86_64-linux-gnu.2.28 -mcpu=baseline" ] || fail "x64 BAYAN_CC"
[ "$(bash "$cc" linux-arm64 /opt/zig/zig)" = "/opt/zig/zig cc -target aarch64-linux-gnu.2.28 -mcpu=baseline" ] || fail "arm64 BAYAN_CC"
if bash "$cc" osx-arm64 /z >/dev/null 2>&1; then fail "non-Linux rid accepted"; fi
if bash "$cc" linux-x64 zig >/dev/null 2>&1; then fail "relative zig accepted"; fi
# release.yml: BAYAN_CC for the Linux stage 2 and the check after the Linux build
grep -q 'bash scripts/release/glibc-cc.sh' "$wf" || fail "release.yml does not use glibc-cc.sh"
grep -q 'bash scripts/release/glibc-check.sh "$f" 2.28' "$wf" || fail "release.yml does not run glibc-check.sh on the binaries"
echo "ok"
