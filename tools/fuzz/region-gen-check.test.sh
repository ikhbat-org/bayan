#!/usr/bin/env bash
# region-gen-check.sh's fibers family on a stub bayan (no compiler, no sanitizer): case 0 passes, case 1 prints 3 MiB
# and a seed-dependent last line (a stdout finding), case 2's build says `No space left on device`, case 3 passes.
# Checks: the run stops at case 2 with exit 2 naming it (case 3 is never built, case 2 is no build failure); each case's
# build is gone from the cache and the runtime stays; a passing case keeps no run outputs; a kept finding's outputs
# are cut to 1 MiB around a `bytes cut` line. Bash 3.2 safe. A `timeout` stub first on PATH runs the command without a
# limit, so the test needs no coreutils `timeout` (macOS has none by default; scripts/ci/script-tests.sh runs it there).
set -u
root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$root/tmp/region-gen-check-test"
rm -rf "$work" && mkdir -p "$work/bin" || exit 1
fail() { echo "FAIL: $*"; exit 1; }
printf '#!/bin/sh\nshift\nexec "$@"\n' > "$work/bin/timeout" && chmod +x "$work/bin/timeout" || exit 1
PATH="$work/bin:$PATH"
cat > "$work/bin/bayan" <<'STUB'
#!/usr/bin/env bash
# run <gen> -- ... --count <n> --out <dir>: one main.byn per case naming its kind; build: per case kind
if [ "$1" = run ]; then
    while [ $# -gt 0 ]; do case $1 in --count) n=$2; shift ;; --out) out=$2; shift ;; esac; shift; done
    kinds="ok big nospace ok"; i=0
    for k in $kinds; do [ "$i" -lt "$n" ] || break; d=$(printf '%s/case-%04d' "$out" "$i"); mkdir -p "$d"; echo "$k" > "$d/main.byn"; i=$((i + 1)); done
    exit 0
fi
kind=$(cat main.byn)
if [ "$kind" = nospace ]; then echo "error: cannot write: No space left on device" >&2; exit 1; fi
mkdir -p "$BAYAN_CACHE/v1/programs/$(basename "$PWD")" "$BAYAN_CACHE/v1/runtime/r"
echo build > "$BAYAN_CACHE/v1/programs/$(basename "$PWD")/exe"
if [ "$kind" = big ]; then
    printf '#!/bin/sh\nhead -c 3145728 /dev/zero | tr "\\0" x\necho "seed ${BAYAN_SCHED_SEED:-none}"\n' > exe
else
    printf '#!/bin/sh\necho ok\n' > exe
fi
chmod +x exe
STUB
chmod +x "$work/bin/bayan"
cd "$work" || exit 1
bash "$root/tools/fuzz/region-gen-check.sh" "$work/bin/bayan" 5 4 --family fibers --seeds 1 > out.txt 2> err.txt
rc=$?
out="$work/tmp/fuzz/fibers-5"
kept="$work/tmp/ifz-findings/fibers-5-case-0001"
[ "$rc" -eq 2 ] || fail "exit $rc, want 2: $(cat err.txt)"
grep -q "out of disk space under $out at case 2" err.txt || fail "no stop line naming case 2: $(cat err.txt)"
grep -q "^finding: stdout under BAYAN_SCHED_SEED=1: $kept/main.byn" out.txt || fail "no finding for case 1: $(cat out.txt)"
grep -q "^build failures" out.txt && fail "the stopped run printed counts: $(cat out.txt)"
[ -e "$out/case-0003/build.log" ] && fail "case 3 was built after the stop"
[ -d "$out/cache/v1/programs" ] && fail "case builds left in the cache: $(ls "$out/cache/v1/programs")"
[ -d "$out/cache/v1/runtime/r" ] || fail "the runtime left the cache"
ls "$out/case-0000"/run-* > /dev/null 2>&1 && fail "the passing case kept its run outputs"
[ -f "$out/case-0001/run-1.out" ] || fail "the failing case lost its run outputs"
for f in "$kept/run-0.out" "$kept/run-1.out"; do
    [ -f "$f" ] || fail "missing $f"
    size=$(wc -c < "$f" | tr -d ' ')
    [ "$size" -le 1048676 ] || fail "$f is $size bytes"
    grep -qE '^\[\.\.\. 20971[0-9]{2} bytes cut \.\.\.\]$' "$f" || fail "$f has no cut line"
done
[ "$(tail -c 7 "$kept/run-1.out")" = 'seed 1' ] || fail "the kept output lost its tail"
[ "$(wc -c < "$kept/run-0.err" | tr -d ' ')" -eq 0 ] || fail "a small output was changed"
rm -rf "$work"
echo "region-gen-check.test: ok"
