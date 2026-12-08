#!/usr/bin/env bash
# Tests scripts/hardening/filc.sh with a fake driver (`test` passes; `build` writes a shell program per case) and a fake compiler:
# a case is a finding when its exit differs from its expected one and its own stderr names Fil-C.
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/filc-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT

pass=0; failed=0
check() { if [ "$2" = 0 ]; then pass=$((pass + 1)); else failed=$((failed + 1)); echo "FAIL: $1"; fi; }

cat >"$tmp/driver" <<'F'
#!/bin/sh
if [ "$1" = test ]; then echo "passed run/fake"; exit 0; fi
# build --mode <m> -o <out> <src>
out=$5; src=$6
case "${src##*/}" in
    assert-or-skipped.byn) echo "Invalid directive: .text" >&2; exit 1 ;;
    assert-plain.byn) body='echo "filc panic: out of bounds" >&2; exit 1' ;;
    assert-pass.byn) body='echo "filc safety error: x" >&2; exit 0' ;;
    assert-side-effect.byn) body='echo "plain failure" >&2; exit 1' ;;
    assert-and-right.byn) body='echo "filc user error: abort() called" >&2; echo "[1] filc panic: user thwarted themselves." >&2; exit 133' ;;
    assert-nested.byn) body='echo "filc safety error: cannot read pointer with ptr < lower." >&2; echo "filc user error: abort() called" >&2; exit 133' ;;
    assert-values.byn) body='echo "panic: fibers are not supported on this target" >&2; echo "filc user error: abort() called" >&2; exit 133' ;;
    *) body='exit 0' ;;
esac
printf '#!/bin/sh\n%s\n' "$body" >"$out"; chmod +x "$out"
F
chmod +x "$tmp/driver"
printf '#!/bin/sh\nexit 0\n' >"$tmp/cc"; chmod +x "$tmp/cc"

out=$(BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/assert- 2>&1); rc=$?
[ $rc = 3 ]; check "filc.sh exits 3 when a case is a finding, did not build or is unchecked" $?
grep -qx '  unbuilt run/assert-or-skipped' <<<"$out"; check "a case Fil-C cannot build is listed" $?
grep -q 'did not build 1;' <<<"$out"; check "the unbuilt cases are counted" $?
grep -qx '  finding run/assert-plain' <<<"$out"; check "a failing program with the marker on stderr is a finding" $?
grep -q 'finding run/assert-pass' <<<"$out"; [ $? != 0 ]; check "the marker with the expected exit is not a finding" $?
grep -q 'finding run/assert-side-effect' <<<"$out"; [ $? != 0 ]; check "a failing program without the marker is not a finding" $?
grep -q 'finding run/assert-and-right' <<<"$out"; [ $? != 0 ]; check "Fil-C's abort() (exit 133) where 134 is expected is not a finding" $?
grep -qx '  finding run/assert-nested' <<<"$out"; check "exit 133 after a Fil-C safety error is a finding" $?
grep -q 'findings 2;' <<<"$out"; check "the findings are counted" $?
grep -qx '  unchecked run/assert-values' <<<"$out"; check "a case that stopped at the fiber stub is listed as unchecked" $?
grep -q 'finding run/assert-values' <<<"$out"; [ $? != 0 ]; check "an unchecked case is not also a finding" $?
grep -q 'fibers unchecked 1$' <<<"$out"; check "the unchecked cases are counted" $?

out=$(BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/assert-or-skipped 2>&1); rc=$?
[ $rc = 3 ]; check "every case failing to build exits 3, not a clean pass" $?
grep -q 'findings 0; did not build 1; fibers unchecked 0$' <<<"$out"; check "0 findings with an unbuilt case is reported as such" $?
out=$(BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/assert-values 2>&1); rc=$?
[ $rc = 3 ]; check "a case expecting 134 that stopped at the fiber stub exits 3, not through the abort exemption" $?
out=$(BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/assert-pass 2>&1); rc=$?
[ $rc = 0 ]; check "filc.sh exits 0 when every case built and none is a finding" $?

echo "$pass passed, $failed failed"
[ $failed = 0 ]
