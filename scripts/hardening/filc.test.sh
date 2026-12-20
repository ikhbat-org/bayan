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
if [ "$1" = test ]; then echo "$*" >>"${FAKE_ARGS:-/dev/null}"; if [ -n "$FAKE_GOLDEN" ]; then printf '%s\n' "$FAKE_GOLDEN"; exit "${FAKE_RC:-0}"; fi; echo "passed run/fake"; echo "failed run/extern-c-abs"; exit 0; fi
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
[ $rc = 0 ]; check "a fiber-stub case is visibly excluded and exits 0 by default" $?
grep -qx '  unchecked run/assert-values' <<<"$out"; check "excluded fiber-stub case is still listed as unchecked" $?
out=$(FAKE_GOLDEN='failed run/assert-values' FAKE_RC=1 BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/assert-values 2>&1); rc=$?
[ $rc = 0 ]; check "an unchecked case's golden failure (the stub's panic) is dropped and exits 0" $?
grep -q 'golden 0 passed, 0 failed;' <<<"$out"; check "an unchecked case's golden result is in no total" $?
grep -q 'golden failed run/assert-values' <<<"$out"; [ $? != 0 ]; check "an unchecked case is not listed as a golden failure" $?
out=$(BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --strict-fibers --only run/assert-values 2>&1); rc=$?
[ $rc = 3 ]; check "with --strict-fibers, a case expecting 134 that stopped at the fiber stub exits 3" $?
out=$(BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/assert-pass 2>&1); rc=$?
[ $rc = 0 ]; check "filc.sh exits 0 when every case built and none is a finding" $?
out=$(BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/extern-c- 2>&1); rc=$?
grep -qx '  excluded run/extern-c-abs (extern C asm labels)' <<<"$out"; check "an extern C case is named as excluded" $?
grep -q 'golden 1 passed, 0 failed;' <<<"$out"; check "an excluded case's golden result is not counted" $?
grep -qE 'golden failed run/extern-c-abs|unbuilt run/extern-c-|finding run/extern-c-' <<<"$out"; [ $? != 0 ]
check "an excluded case is neither a golden failure, unbuilt nor a finding" $?
out=$(BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/workers-percore 2>&1); rc=$?
grep -qx '  excluded run/workers-percore (no Fil-C fiber backend)' <<<"$out"; check "a case marked .filc-no-fibers is named as excluded" $?
grep -q 'excluded 1 (no Fil-C fiber backend:' <<<"$out"; check "the marked cases are counted on the excluded line" $?
grep -q 'golden 0 passed, 0 failed; findings 0; did not build 0; fibers unchecked 0$' <<<"$out"; check "a marked case is in no total and is not built" $?
[ $rc = 0 ]; check "a marked case does not fail the gate" $?
out=$(BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/leak-shape-map 2>&1); rc=$?
grep -qx '  excluded run/leak-shape-map (too slow under Fil-C: 2,000-iteration leak shape; covered by the ASan/LSan leak-shape gate)' <<<"$out"; check "a case marked .filc-slow is named as excluded with its reason" $?
grep -q 'golden 0 passed, 0 failed; findings 0; did not build 0; fibers unchecked 0$' <<<"$out"; check "a .filc-slow case is in no total and is not built" $?
out=$(FAKE_GOLDEN='passed run/stdin-ok
failed run/stdin-two-readers
timed out run/stdin-readline-then-readall' FAKE_RC=1 BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/stdin- 2>&1)
grep -q 'golden 1 passed, 0 failed;' <<<"$out"; check "a marked case the runner ran is not counted, whatever its result" $?
grep -qE 'golden (failed|timed out) run/stdin-' <<<"$out"; [ $? != 0 ]; check "a marked case the runner ran is not reported as a golden failure" $?
grep -qE 'finding run/stdin-two-readers|unbuilt run/stdin-two-readers' <<<"$out"; [ $? != 0 ]; check "a marked case is no finding or unbuilt case" $?
out=$(FAKE_GOLDEN='failed run/workers-percore' FAKE_RC=1 BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only workers-percore 2>&1); rc=$?
grep -q 'the golden runner did not run' <<<"$out"; [ $? != 0 ]; check "a filter selecting only marked cases is not 'did not run'" $?
grep -q 'golden 0 passed, 0 failed;' <<<"$out"; check "a filter selecting only marked cases counts nothing" $?
[ $rc = 0 ]; check "a filter selecting only marked cases exits 0" $?
out=$(FAKE_GOLDEN='boom' FAKE_RC=1 BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only workers-percore 2>&1); rc=$?
[ $rc = 1 ]; check "a runner that printed no result line and failed is 'did not run' (exit 1)" $?

# helpers (sourced): exact-name golden tally, --only overlap, reason labels
( source "$root/scripts/hardening/filc.sh" ) ; check "filc.sh can be sourced for its helpers" $?
source "$root/scripts/hardening/filc.sh"
g="$tmp/golden.log"
printf '%s\n' 'passed run/foo' 'passed run/foo-bar' 'passed run/fiber' 'passed run/fiber-sleep' 'failed run/a+b' 'failed run/axb' \
    'timed out run/foo.bar' 'timed out run/fooxbar' 'failed run/extern-c-abs' '    passed run/foo' 'failed diag/foo' >"$g"
printf '%s\n' run/foo run/fiber-sleep 'run/a+b' run/foo.bar >"$tmp/marked"
[ "$(filc_golden_tally "$g" "$tmp/marked" run/extern-c- count)" = "2 3" ]; check "marked names drop by exact name: prefix names stay counted" $?
filc_golden_tally "$g" "$tmp/marked" run/extern-c- failures >"$tmp/fail"
printf '%s\n' 'failed run/axb' 'timed out run/fooxbar' 'failed diag/foo' | cmp -s - "$tmp/fail"; check "regex metacharacters are literal and the prefix drops extern-c" $?
[ "$(filc_golden_tally "$g" /dev/null '' count)" = "4 6" ]; check "an empty exclusion list drops nothing" $?
mkdir -p "$tmp/cases"
printf 'run/fiber\nrun/fiber-sleep\n' >"$tmp/m2"
printf '%s\n' 'fiber /x/fiber.byn' 'fiber-sleep /x/fiber-sleep.byn' | filc_any_checked run/fiber "$tmp/m2"; [ $? = 1 ]
check "--only run/fiber with both marked is checked by nothing" $?
printf 'run/fiber-sleep\n' >"$tmp/m3"
printf '%s\n' 'fiber /x/fiber.byn' 'fiber-sleep /x/fiber-sleep.byn' | filc_any_checked run/fiber "$tmp/m3"; check "an unmarked case selected by the same substring is checked" $?
printf '%s\n' 'fiber-sleep /x/fiber-sleep.byn' | filc_any_checked run/fiber "$tmp/m3"; [ $? = 1 ]
check "a marked case selected only by substring overlap does not count as checked" $?
printf 'run/extern-c-abs\n' >"$tmp/e"; printf 'run/zz\n' >"$tmp/nf"
filc_excluded_lines "$tmp/e" "$tmp/nf" >"$tmp/ex"
printf '%s\n' '  excluded run/extern-c-abs (extern C asm labels)' '  excluded run/zz (no Fil-C fiber backend)' | cmp -s - "$tmp/ex"; check "each excluded case carries its reason" $?

# --compiler: a fake Fil-C clang writes a fake stage 0 whose behaviour $FAKE picks.
cat >"$tmp/filc-cc" <<'F'
#!/bin/sh
[ "$FAKE" = cc ] && { echo "clang: error: inline asm" >&2; exit 1; }
while [ $# -gt 0 ]; do [ "$1" = -o ] && out=$2; shift; done
cat >"$out" <<'D'
#!/bin/sh
if [ "$1" = build ]; then
    [ "$FAKE" = stage1 ] && { echo "filc panic: out of bounds in emit"; exit 1; }
    : >"$7"; exit 0
fi
[ "$1" = test ] || exit 2
[ "$BAYAN_EXE" = "$0" ] || { echo "BAYAN_EXE is not set: set it to the path of the bayan driver"; exit 1; }
[ "$4" = "$FAKE_ONLY" ] || { echo "wrong filter '$4'"; exit 1; }
echo "passed run/a"
case "$FAKE" in
    golden) echo "failed diag/b"; exit 1 ;;
    marker) echo "filc safety error: cannot read pointer"; exit 0 ;;
    fiber) echo "panic: fibers are not supported on this target"; exit 0 ;;
    none) exit 3 ;;
esac
exit 0
D
chmod +x "$out"
F
chmod +x "$tmp/filc-cc"
fc() { out=$(FAKE=$1 FAKE_ONLY=$2 BOOTSTRAP_ZIG_ANY=1 FILC_CC="$tmp/filc-cc" env -u BAYAN_EXE bash "$root/scripts/hardening/filc.sh" --compiler $3 2>&1); rc=$?; }

fc ok ""; [ $rc = 0 ]; check "--compiler exits 0 when both stages built and every golden case passed" $?
grep -q 'compiler golden 1 passed, 0 failed; Fil-C or fiber-stub lines 0$' <<<"$out"; check "--compiler reports the golden counts" $?
fc ok diag/ "--only diag/"; [ $rc = 0 ]; check "--compiler passes --only to the golden run" $?
fc cc ""; [ $rc = 3 ]; check "--compiler exits 3 when bayan.c does not build under Fil-C" $?
grep -q 'compiler did not build under Fil-C: bootstrap-build.sh: stage 0 failed' <<<"$out"; check "a stage-0 failure is named" $?
fc stage1 ""; [ $rc = 3 ]; check "--compiler exits 3 when the Fil-C compiler cannot build src/driver" $?
grep -qx '  filc panic: out of bounds in emit' <<<"$out"; check "the Fil-C line from the self-build is shown" $?
fc golden ""; [ $rc = 3 ]; check "--compiler exits 3 on a failed golden case" $?
grep -qx '  golden failed diag/b' <<<"$out"; check "the failed golden case is listed" $?
fc marker ""; [ $rc = 3 ]; check "--compiler exits 3 on a Fil-C safety line even when every case passed" $?
grep -q 'Fil-C or fiber-stub lines 1$' <<<"$out"; check "the Fil-C lines are counted" $?
fc fiber ""; [ $rc = 3 ]; check "--compiler exits 3 when the compiler reached the fiber stub" $?
fc none ""; [ $rc = 3 ]; check "--compiler exits 3 when the golden runner ran no case" $?

out=$(FAKE_GOLDEN='failed run/assert-pass' FAKE_RC=1 BAYAN_EXE="$tmp/driver" FILC_CC="$tmp/cc" bash "$root/scripts/hardening/filc.sh" --only run/assert-pass 2>&1); rc=$?
[ $rc = 3 ]; check "a golden failure alone (no finding, built, no unchecked) exits 3" $?

echo "$pass passed, $failed failed"
[ $failed = 0 ]
