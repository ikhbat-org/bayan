#!/usr/bin/env bash
# Tests scripts/hardening/sanitize.sh against a fake bayan driver, a fake runtime/tests/run.sh and a fake setarch in a temporary
# directory under tmp/, with HARDEN_DIR there too. SANITIZE_SH overrides the script under test. The LeakSanitizer report parsing and
# ratchet (plan 035) are tested at the end through lsan-lib.sh, which the script sources, on fixture reports.
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
san="${SANITIZE_SH:-$root/scripts/hardening/sanitize.sh}"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/sanitize-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/bin" "$tmp/out"
export HARDEN_DIR="$tmp/out" HARDEN_RUNSH="$tmp/run.sh" HARDEN_CC=true
unset HARDEN_FSIZE HARDEN_SETARCH

# setarch: records its arguments, marks the environment and runs the command after <arch> -R.
cat >"$tmp/bin/setarch" <<STUB
#!/bin/sh
printf '%s\n' "\$*" >>"$tmp/setarch.args"
shift 2
SETARCH_SEEN=1 exec "\$@"
STUB
# The driver and run.sh record the file-size limit and whether they started under setarch.
cat >"$tmp/bayan" <<STUB
#!/usr/bin/env bash
# bash, as sanitize.sh: dash (Debian's sh) reports ulimit -f in 512-byte blocks, bash in 1024
echo "golden \$(ulimit -f) \${SETARCH_SEEN:-0}" >>"$tmp/seen"
echo "passed run/a"
STUB
cat >"$tmp/run.sh" <<STUB
echo "runtime \$(ulimit -f) \${SETARCH_SEEN:-0}" >>"$tmp/seen"
echo "ok a.c"
echo "FAIL b.c: differs"
STUB
chmod +x "$tmp/bin/setarch" "$tmp/bayan"
export BAYAN_EXE="$tmp/bayan"

pass=0; failed=0
check() { if [ "$2" = 0 ]; then pass=$((pass + 1)); else failed=$((failed + 1)); echo "FAIL: $1"; fi; }
has() { grep -qxF -- "$2" <<<"$1"; }

out=$(HARDEN_SETARCH="$tmp/bin/setarch" HARDEN_FSIZE=12345 bash "$san" --asan 2>&1); rc=$?
[ $rc = 0 ]; check "--asan exits 0" $?
has "$out" "asan: golden 1 passed, 0 failed; runtime 1 ok, 1 failed; findings 0"; check "counts per cell" $?
has "$out" "  runtime failed b.c"; check "names the failing runtime test" $?
has "$(cat "$tmp/seen")" "golden 12345 1"; check "the golden runner starts under setarch -R with the file-size cap" $?
has "$(cat "$tmp/seen")" "runtime 12345 1"; check "run.sh starts under setarch -R with the file-size cap (ASan DEADLYSIGNAL loop, 2026-11-27)" $?
grep -qx -- "$(uname -m) -R env.*" "$tmp/setarch.args"; check "setarch gets <arch> -R before the runner" $?

rm -f "$tmp/seen"
out=$(HARDEN_SETARCH="$tmp/no-such-setarch" bash "$san" --asan 2>&1); rc=$?
[ $rc = 0 ]; check "runs without setarch" $?
has "$(cat "$tmp/seen")" "golden 2000000 0"; check "no setarch: the golden runner runs plainly, default cap 2000000" $?
has "$(cat "$tmp/seen")" "runtime 2000000 0"; check "no setarch: run.sh runs plainly, default cap 2000000" $?

# --tsan: the fake driver writes a report to TSAN_OPTIONS' log_path when $tmp/race exists.
cat >"$tmp/tsan-bayan" <<STUB
#!/usr/bin/env bash
printf '%s\n' "\$*" >"$tmp/tsan.args"
log=\${TSAN_OPTIONS#*log_path=}; log=\${log%%:*}
[ ! -f "$tmp/race" ] || echo "WARNING: ThreadSanitizer: data race (pid=1)" >"\$log.run_alpha.1"
echo "passed run/alpha"
STUB
chmod +x "$tmp/tsan-bayan"
# the fake run.sh skips the ASan build only when told why, as runtime/tests/run.sh does for sched-seed.c
printf '%s\n' 'echo "ok a.c"' '[ -z "${BAYAN_RT_NO_ASAN:-}" ] || echo "skip sched-seed.c sanitizers: $BAYAN_RT_NO_ASAN"' >"$tmp/tsan-run.sh"
out=$(BAYAN_EXE="$tmp/tsan-bayan" HARDEN_RUNSH="$tmp/tsan-run.sh" bash "$san" --tsan 2>&1); rc=$?
[ $rc = 0 ]; check "--tsan exits 0 without a report" $?
has "$out" "tsan: golden 1 passed, 0 failed; runtime 1 ok, 0 failed; findings 0"; check "--tsan counts" $?
has "$out" "  runtime skipped sched-seed.c sanitizers: TSan cannot be combined with ASan"; check "--tsan drops the ASan build and says why" $?
grep -q -- '--only run/compute-' "$tmp/tsan.args" && ! grep -qE -- '--only run/( |$)' "$tmp/tsan.args"; check "--tsan selects the threaded cases" $?
: >"$tmp/race"
out=$(BAYAN_EXE="$tmp/tsan-bayan" HARDEN_RUNSH="$tmp/tsan-run.sh" bash "$san" --tsan 2>&1); rc=$?
[ $rc = 3 ]; check "--tsan exits 3 on a race report" $?
has "$out" "  finding alpha: WARNING: ThreadSanitizer: data race (pid=1)"; check "--tsan names the racing case" $?
bash "$san" --tsan --asan >/dev/null 2>&1; [ $? = 2 ]; check "--tsan is not combined with another mode" $?

# LeakSanitizer parsing and ratchet (plan 035): lsan-lib.sh sourced, no compiler.
. "$root/scripts/hardening/lsan-lib.sh"
# leak <dir> <file name> <bytes>: a leak report; asan <dir> <file name>: a heap-use-after-free report.
leak() { printf '==1==ERROR: LeakSanitizer: detected memory leaks\n\nDirect leak of %s byte(s)\n\nSUMMARY: AddressSanitizer: %s byte(s) leaked in 2 allocation(s).\n' "$3" "$3" > "$1/$2"; }
asan() { printf '==1==ERROR: AddressSanitizer: heap-use-after-free on address 0x1\n\nSUMMARY: AddressSanitizer: heap-use-after-free x.c:1 in f\n' > "$1/$2"; }
fresh() { rm -rf "$tmp/d"; mkdir -p "$tmp/d"; d="$tmp/d"; r="$tmp/ratchet.tsv"; printf '# comment one\n# comment two\n' > "$r"; }

fresh; leak "$d" san.run_alpha.100 40
out=$(lsan_report "$d" "$r"); rc=$?
has "$out" "leaking 1 keys, 40 bytes; over ratchet 1"; check "one report: bytes counted" $?
has "$out" "  leak alpha: 40 bytes (ratchet 0)"; check "one report: a key with no row is over 0" $?
[ $rc = 3 ]; check "one report over the ratchet exits 3" $?

fresh; leak "$d" san.run_alpha.100 40; leak "$d" san.run_alpha.101 2; leak "$d" san.run_beta.102 5
printf 'alpha\t42\nbeta\t5\n' >> "$r"
out=$(lsan_report "$d" "$r"); rc=$?
has "$out" "leaking 2 keys, 47 bytes; over ratchet 0"; check "two reports of one program are summed" $?
[ $rc = 0 ]; check "equal to the ratchet is fine (exit 0)" $?
[ "$(printf '%s\n' "$out" | wc -l | tr -d ' ')" = 1 ]; check "equal to the ratchet prints no leak or lower line" $?

fresh; leak "$d" san.run_alpha.100 40; printf 'alpha\t39\n' >> "$r"
out=$(lsan_report "$d" "$r"); rc=$?
has "$out" "  leak alpha: 40 bytes (ratchet 39)"; check "one byte over the row is a finding" $?
[ $rc = 3 ]; check "a key over its row exits 3" $?

fresh; leak "$d" san.run_alpha.100 40; printf 'alpha\t100\n' >> "$r"
out=$(lsan_report "$d" "$r"); rc=$?
has "$out" "  lower alpha: 40 bytes (ratchet 100)"; check "a key under its row prints lower" $?
[ $rc = 0 ]; check "lower is not a finding (exit 0)" $?

fresh; asan "$d" san.run_gamma.100
out=$(lsan_report "$d" "$r"); rc=$?
has "$out" "leaking 0 keys, 0 bytes; over ratchet 0"; check "an ASan error alone leaks no bytes" $?
has "$out" "  finding gamma: ==1==ERROR: AddressSanitizer: heap-use-after-free on address 0x1"; check "an ASan error alone is a finding" $?
[ $rc = 3 ]; check "an ASan error alone exits 3" $?

fresh; leak "$d" san.worker.exe.100 8; leak "$d" san.run_alpha.100 1; printf 'alpha\t1\n' >> "$r"
out=$(lsan_report "$d" "$r"); rc=$?
has "$out" "  leak runtime/worker: 8 bytes (ratchet 0)"; check "a runtime program is keyed runtime/<name>" $?

fresh; leak "$d" san.run_alpha.100 10; printf 'alpha\t30\ngone\t7\nzeta\t9\n' >> "$r"
lsan_report "$d" "$r" 1 >/dev/null
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|10 " ]; check "--lsan-update lowers a row and drops a key that leaks 0" $?
[ "$(grep -c '^# comment' "$r")" = 2 ] && [ "$(sed -n 1p "$r")" = "# comment one" ]; check "--lsan-update keeps the comment lines" $?

fresh; leak "$d" san.run_alpha.100 50; leak "$d" san.run_beta.101 60; printf 'alpha\t30\nbeta\t70\n' >> "$r"
out=$(lsan_report "$d" "$r" 1); rc=$?
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|30 beta|70 " ]; check "--lsan-update with a leak over its row writes nothing" $?
has "$out" "  leak alpha: 50 bytes (ratchet 30)"; check "the row over stays a finding" $?
has "$out" "  update refused: the run has a finding, the ratchet is unchanged"; check "--lsan-update with a finding says it refused" $?
[ $rc = 3 ]; check "--lsan-update with a row over exits 3" $?

fresh; leak "$d" san.run_alpha.100 10; asan "$d" san.run_gamma.101; printf 'alpha\t30\n' >> "$r"
out=$(lsan_report "$d" "$r" 1); rc=$?
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|30 " ]; check "--lsan-update with an ASan finding writes nothing" $?
[ $rc = 3 ]; check "--lsan-update with an ASan finding exits 3" $?

fresh; leak "$d" san.run_alpha.100 10; printf 'alpha\t30\ngone\t7\n' >> "$r"
out=$(lsan_report "$d" "$r" 1 0); rc=$?
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|30 gone|7 " ]; check "--lsan-update on an incomplete run writes nothing" $?
has "$out" "  update refused: the run has a failed or unrun case, the ratchet is unchanged"; check "--lsan-update on an incomplete run says it refused" $?
fresh; leak "$d" san.run_alpha.100 10; printf 'alpha\t30\ngone\t7\n' >> "$r"
lsan_report "$d" "$r" 2 0 >/dev/null
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|30 gone|7 " ]; check "--lsan-seed on an incomplete run writes nothing" $?

fresh; leak "$d" san.run_alpha.100 10; printf 'alpha\t30\ngone\t7\n' >> "$r"
out=$(lsan_report "$d" "$r" 0 0)
has "$out" "  lower alpha: 10 bytes (ratchet 30)"; check "a partial run still reports the keys that ran" $?
! grep -q 'gone' <<<"$out"; check "a partial run does not report a row with no report as lower 0" $?
out=$(lsan_report "$d" "$r")
has "$out" "  lower gone: 0 bytes (ratchet 7)"; check "a complete run reports a row with no report as lower 0" $?

fresh; leak "$d" san.run_alpha.100 10; printf '==1==LeakSanitizer has encountered a fatal error.\n' > "$d/san.run_beta.101"
out=$(lsan_report "$d" "$r"); rc=$?
has "$out" "  harness beta: LeakSanitizer has encountered a fatal error"; check "an LSan fatal error report is named as a harness failure" $?
[ $rc = 1 ]; check "an LSan fatal error report exits 1" $?

out=$(lsan_harness 3 0 2 0 1); rc=$?
[ $rc = 0 ] && [ -z "$out" ]; check "a clean cell has no harness failure" $?
out=$(lsan_harness 3 1 2 0 1); rc=$?
has "$out" "  harness: 1 golden case(s) failed or timed out"; check "a golden failure is a harness failure" $?
[ $rc = 1 ]; check "a golden failure returns 1" $?
out=$(lsan_harness 3 0 2 1 1)
has "$out" "  harness: 1 runtime test(s) failed"; check "a runtime failure is a harness failure" $?
out=$(lsan_harness 3 0 0 0 0)
has "$out" "  harness: the runtime runner is missing"; check "a missing runner is a harness failure" $?
out=$(lsan_harness 0 0 0 0 1); rc=$?
has "$out" "  harness: no program ran"; check "zero programs is a harness failure" $?
[ $rc = 1 ]; check "zero programs returns 1" $?

out=$(lsan_harness 5 0 0 0 1); rc=$?
[ $rc = 1 ] && has "$out" "  harness: runtime/tests/run.sh printed no result line"; check "run.sh with no result line is a harness failure" $?
out=$(lsan_harness 5 0 2 0 1 137); rc=$?
[ $rc = 1 ] && has "$out" "  harness: runtime/tests/run.sh exited 137"; check "run.sh dying on a signal is a harness failure" $?
out=$(lsan_harness 5 0 2 0 1 1 152); rc=$?
[ $rc = 1 ] && has "$out" "  harness: the golden runner exited 152"; check "a golden runner exit other than 0 or 1 is a harness failure" $?
out=$(lsan_harness 0 0 5 0 1 0 1); rc=$?
[ $rc = 1 ] && has "$out" "  harness: the golden runner printed no result line"; check "a golden runner with no result line is a harness failure" $?
out=$(lsan_harness 5 0 2 0 1 1 1); [ $? = 0 ]; check "runner exits 0 and 1 with result lines are complete" $?

fresh; printf '==1==ERROR: LeakSanitizer: detected memory leaks\n\nDirect leak of 9 byte(s)\n' > "$d/san.run_alpha.100"; printf 'alpha\t30\n' >> "$r"
out=$(lsan_report "$d" "$r" 1); rc=$?
[ $rc = 1 ] && has "$out" "  harness alpha: leak report without a SUMMARY line (truncated)"; check "a leak report with no SUMMARY line is a harness failure, not 0 bytes" $?
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|30 " ]; check "--lsan-update with a truncated leak report writes nothing" $?

fresh; printf 'alpha\t30\nbeta\t5\nalpha\t7\n' >> "$r"
out=$(lsan_check_ratchet "$r"); rc=$?
[ $rc = 1 ] && grep -q "line 5: duplicate key alpha" <<<"$out"; check "a ratchet file with a duplicate key is rejected naming the key" $?
fresh; leak "$d" san.run_alpha.100 10; printf 'alpha\t30\nalpha\t7\n' >> "$r"
lsan_report "$d" "$r" >/dev/null; [ $? = 1 ]; check "lsan_report rejects a duplicate ratchet key before comparing" $?

fresh; leak "$d" san.run_alpha.100 10; printf 'alpha 30\n' >> "$r"
out=$(lsan_report "$d" "$r"); rc=$?
[ $rc = 1 ] && grep -q "line 3: .*alpha 30" <<<"$out"; check "a ratchet row with spaces instead of a tab is a harness error naming the line" $?
fresh; leak "$d" san.run_alpha.100 10; printf 'alpha\t-3\n' >> "$r"
lsan_report "$d" "$r" >/dev/null; [ $? = 1 ]; check "a ratchet row with a non-integer byte count is a harness error" $?

[ "$(lsan_path '/usr/bin:/mnt/c/Program Files/x y:/opt/mnt/c:/mnt/d:/mnt/data/bin:/bin')" = "/usr/bin:/opt/mnt/c:/mnt/data/bin:/bin" ]; check "the Windows directories WSL adds are taken out of PATH, nothing else" $?

# sanitize.sh --lsan end to end on a fake Linux: the fake run.sh has a FAIL line, so the cell is a harness failure; --all keeps --lsan.
cat >"$tmp/bin/uname" <<'STUB'
#!/bin/sh
if [ "$1" = -s ]; then echo Linux; else exec /usr/bin/uname "$@"; fi
STUB
chmod +x "$tmp/bin/uname"
out=$(PATH="$tmp/bin:$PATH" HARDEN_LSAN_RATCHET="$tmp/none.tsv" bash "$san" --lsan 2>&1); rc=$?
[ $rc = 1 ]; check "sanitize.sh --lsan with a failed runtime test exits 1" $?
grep -q "  harness: 1 runtime test(s) failed" <<<"$out"; check "sanitize.sh --lsan names the harness failure" $?
# --leak-shapes on the fake Linux: a compiler that cannot build, or whose program cannot run, fails the gate; it is no skip.
printf '#!/bin/sh\necho "no -fsanitize=address here" >&2\nexit 1\n' >"$tmp/no-asan-cc"
printf '#!/bin/sh\nwhile [ $# -gt 0 ]; do [ "$1" = -o ] && o=$2; shift; done\nprintf "#!/bin/sh\\nexit 1\\n" >"$o"; chmod +x "$o"\n' >"$tmp/dead-asan-cc"
printf '#!/bin/sh\nshift\nexec "$@"\n' >"$tmp/bin/timeout"
chmod +x "$tmp/no-asan-cc" "$tmp/dead-asan-cc" "$tmp/bin/timeout"
for c in no-asan-cc dead-asan-cc; do
    rm -f "$tmp/seen"
    out=$(PATH="$tmp/bin:$PATH" HARDEN_SETARCH="$tmp/no-such-setarch" HARDEN_CC="$tmp/$c" bash "$san" --leak-shapes 2>&1); rc=$?
    [ $rc = 1 ]; check "--leak-shapes on Linux with $c exits 1" $?
    grep -q "^leak-shapes: FAILED (" <<<"$out"; check "--leak-shapes on Linux with $c says why" $?
    [ ! -e "$tmp/seen" ]; check "--leak-shapes on Linux with $c runs no golden case" $?
done
printf '#!/bin/sh\n[ "$1" = -s ] && echo Darwin\n' >"$tmp/bin/uname"
out=$(PATH="$tmp/bin:$PATH" bash "$san" --leak-shapes 2>&1); rc=$?
[ $rc = 0 ] && has "$out" "leak-shapes: skipped (LeakSanitizer needs Linux)"; check "--leak-shapes off Linux is a skip" $?
printf '#!/bin/sh\nif [ "$1" = -s ]; then echo Linux; else exec /usr/bin/uname "$@"; fi\n' >"$tmp/bin/uname"
printf 'exit 137\n' >"$tmp/dead-run.sh"
fresh; printf 'alpha\t30\n' >> "$r"
out=$(PATH="$tmp/bin:$PATH" HARDEN_RUNSH="$tmp/dead-run.sh" HARDEN_LSAN_RATCHET="$r" bash "$san" --lsan --lsan-update 2>&1); rc=$?
[ $rc = 1 ]; check "--lsan with run.sh dying before any line exits 1, not 3" $?
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|30 " ]; check "--lsan-update with run.sh dying before any line writes nothing" $?
printf 'echo "ok x"\nexit 137\n' >"$tmp/sig-run.sh"
out=$(PATH="$tmp/bin:$PATH" HARDEN_RUNSH="$tmp/sig-run.sh" HARDEN_LSAN_RATCHET="$tmp/none.tsv" bash "$san" --lsan 2>&1); rc=$?
grep -q "  harness: runtime/tests/run.sh exited 137" <<<"$out"; check "sanitize.sh --lsan passes run.sh's exit status to the harness check" $?
out=$(PATH="$tmp/bin:$PATH" HARDEN_LSAN_RATCHET="$tmp/none.tsv" bash "$san" --lsan --all 2>&1)
grep -q '^lsan: golden' <<<"$out"; check "--lsan --all keeps the lsan cell" $?

# `# skip <key>`: ignored by the compare, the count and the update; the comment survives.
fresh; leak "$d" san.run_alpha.100 40; leak "$d" san.run_big.101 9000; printf '# skip big\nalpha\t50\nbig\t5\n' >> "$r"
out=$(lsan_report "$d" "$r"); rc=$?
! grep -q 'big' <<<"$out"; check "a skipped key has no leak or lower line" $?
has "$out" "leaking 1 keys, 40 bytes; over ratchet 0"; check "a skipped key is not in the leaking count" $?
has "$out" "  lower alpha: 40 bytes (ratchet 50)"; check "a key beside a skipped one is still compared" $?
fresh; leak "$d" san.run_alpha.100 40; leak "$d" san.run_big.101 9000; printf '# skip big\nalpha\t50\n' >> "$r"
lsan_report "$d" "$r" 2 >/dev/null
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|40 " ]; check "--lsan-seed never writes a skipped key" $?
grep -q '^# skip big$' "$r"; check "--lsan-seed keeps the skip comment" $?
fresh; leak "$d" san.run_alpha.100 40; leak "$d" san.run_big.101 9000; printf '# skip big\nalpha\t50\nbig\t5\n' >> "$r"
lsan_report "$d" "$r" 1 >/dev/null
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|40 " ]; check "--lsan-update never writes a skipped key" $?
fresh; printf '# skip big\nalpha\t3\n' >> "$r"; lsan_check_ratchet "$r" >/dev/null; check "a skip comment passes the ratchet check" $?

# sanitize.sh --lsan writes the measured table even when the run is over its ratchet.
cat >"$tmp/leak-bayan" <<STUB
#!/usr/bin/env bash
mkdir -p "$tmp/out/lsan/log"
printf '==1==ERROR: LeakSanitizer: detected memory leaks\n\nSUMMARY: AddressSanitizer: 77 byte(s) leaked in 1 allocation(s).\n' > "$tmp/out/lsan/log/san.run_zed.1"
echo "passed run/zed"
STUB
chmod +x "$tmp/leak-bayan"
printf 'echo "ok z"\n' >"$tmp/ok-run.sh"; rm -f "$tmp/measured.tsv"
out=$(PATH="$tmp/bin:$PATH" BAYAN_EXE="$tmp/leak-bayan" HARDEN_RUNSH="$tmp/ok-run.sh" HARDEN_LSAN_RATCHET="$tmp/none.tsv" HARDEN_LSAN_MEASURED="$tmp/measured.tsv" bash "$san" --lsan 2>&1); rc=$?
[ $rc = 3 ]; check "sanitize.sh --lsan over the ratchet exits 3" $?
[ "$(cat "$tmp/measured.tsv" 2>/dev/null)" = "$(printf 'zed\t77')" ]; check "sanitize.sh --lsan writes the measured table when over the ratchet" $?

for a in "--asan --all" "--all --asan" "--ubsan --all" "--all --all"; do
    out=$(bash "$san" $a 2>&1)
    [ "$(grep -c '^asan: golden' <<<"$out")" = 1 ] && [ "$(grep -c '^ubsan-wrapv: golden' <<<"$out")" -le 1 ]; check "$a runs each cell once (asan)" $?
done
out=$(bash "$san" --ubsan --all 2>&1)
[ "$(grep -c '^ubsan-wrapv: golden' <<<"$out")" = 1 ] && [ "$(grep -c '^ubsan-nowrapv: golden' <<<"$out")" = 1 ]; check "--ubsan --all runs the ubsan cells once" $?

fresh; leak "$d" san.run_alpha.100 50
lsan_report "$d" "$r" 1 >/dev/null
[ -z "$(grep -v '^#' "$r")" ]; check "--lsan-update on a ratchet with no rows adds none (a zero ratchet stays zero)" $?

fresh; leak "$d" san.run_alpha.100 50; leak "$d" san.worker.exe.101 8; printf 'alpha\t30\n' >> "$r"
out=$(lsan_report "$d" "$r" 2); rc=$?
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|50 runtime/worker|8 " ]; check "--lsan-seed writes every measured key, raised rows included" $?
[ "$(grep -c '^# comment' "$r")" = 2 ]; check "--lsan-seed keeps the comment lines" $?
[ $rc = 0 ]; check "--lsan-seed compares against the seeded file (exit 0)" $?

fresh; rm -f "$r"; leak "$d" san.run_alpha.100 50
out=$(lsan_report "$d" "$r" 2); rc=$?
[ "$(grep -v '^#' "$r" | tr '\n\t' ' |')" = "alpha|50 " ]; check "--lsan-seed creates a missing ratchet file" $?
[ $rc = 0 ]; check "--lsan-seed on a missing ratchet file exits 0" $?

fresh; rm -f "$r"; leak "$d" san.run_alpha.100 40
out=$(lsan_report "$d" "$r"); rc=$?
has "$out" "  leak alpha: 40 bytes (ratchet 0)"; check "a missing ratchet file: every leak is over 0 (Neon 035 HIGH)" $?
[ $rc = 3 ]; check "a missing ratchet file with a leak exits 3" $?

fresh; : > "$r"; leak "$d" san.run_alpha.100 40
out=$(lsan_report "$d" "$r"); rc=$?
has "$out" "  leak alpha: 40 bytes (ratchet 0)"; check "an empty ratchet file: every leak is over 0" $?
[ $rc = 3 ]; check "an empty ratchet file with a leak exits 3" $?

BAYAN_EXE=/usr/bin/true bash "$root/scripts/hardening/sanitize.sh" --lsan --lsan-update --only run/x >/dev/null 2>&1
[ $? = 2 ]; check "--lsan-update with --only is refused (exit 2)" $?
BAYAN_EXE=/usr/bin/true bash "$root/scripts/hardening/sanitize.sh" --lsan --lsan-seed --only run/x >/dev/null 2>&1
[ $? = 2 ]; check "--lsan-seed with --only is refused (exit 2)" $?

rel="$root/.github/workflows/release.yml"
grep -Eq '^    needs: \[.*leak-check' "$rel"; check "release.needs lists leak-check" $?
grep -Eq "needs\.leak-check\.result == 'success'" "$rel"; check "release if: requires leak-check success" $?

# --tools: instruments bayan, bayan-lsp, and bayan-mcp through cc-wrap.sh; checks ASan errors and Linux LSan ratchet.
printf '#!/bin/sh\nwhile [ $# -gt 0 ]; do [ "$1" = -o ] && o=$2; shift; done\nprintf "#!/bin/sh\\nexit 0\\n" >"$o"; chmod +x "$o"\n' >"$tmp/ok-asan-cc"
chmod +x "$tmp/ok-asan-cc"
cat >"$tmp/tools-bayan" <<STUB
#!/usr/bin/env bash
out=""
while [ \$# -gt 0 ]; do
    [ "\$1" = -o ] && { out=\$2; shift; }
    shift
done
cat >"\$out" <<BIN
#!/usr/bin/env bash
log=\\\${ASAN_OPTIONS#*log_path=}; log=\\\${log%%:*}
name=\\\$(basename "\\\$0")
[ ! -f "$tmp/tools-asan" ] || printf '==1==ERROR: AddressSanitizer: heap-use-after-free on address 0x1\\n' >"\\\$log.\\\$name.1"
[ ! -f "$tmp/tools-leak" ] || printf '==1==ERROR: LeakSanitizer: detected memory leaks\\n\\nSUMMARY: AddressSanitizer: 64 byte(s) leaked in 1 allocation(s).\\n' >"\\\$log.\\\$name.2"
exit 0
BIN
chmod +x "\$out"
STUB
chmod +x "$tmp/tools-bayan"
rm -f "$tmp/tools-asan" "$tmp/tools-leak" "$tmp/tools-ratchet.tsv" "$tmp/tools-measured.tsv"
out=$(PATH="$tmp/bin:$PATH" HARDEN_CC="$tmp/ok-asan-cc" BAYAN_EXE="$tmp/tools-bayan" HARDEN_SETARCH="$tmp/no-such-setarch" HARDEN_TOOLS_LSAN_RATCHET="$tmp/tools-ratchet.tsv" HARDEN_TOOLS_LSAN_MEASURED="$tmp/tools-measured.tsv" bash "$san" --tools 2>&1); rc=$?
[ $rc = 0 ]; check "--tools clean run on fake Linux exits 0" $?
has "$out" "tools: built 3/3, smoke 3/3; leaking 0 keys, 0 bytes (unratcheted); findings 0"; check "--tools builds and smokes all three tools" $?
: >"$tmp/tools-leak"
out=$(PATH="$tmp/bin:$PATH" HARDEN_CC="$tmp/ok-asan-cc" BAYAN_EXE="$tmp/tools-bayan" HARDEN_SETARCH="$tmp/no-such-setarch" HARDEN_TOOLS_LSAN_RATCHET="$tmp/tools-ratchet.tsv" HARDEN_TOOLS_LSAN_MEASURED="$tmp/tools-measured.tsv" bash "$san" --tools 2>&1); rc=$?
[ $rc = 0 ] && grep -q 'tools/bayan-lsp	64' "$tmp/tools-measured.tsv"; check "--tools unratcheted writes tools-lsan-measured.tsv with tools/<name> keys" $?
printf 'tools/bayan\t64\ntools/bayan-lsp\t32\ntools/bayan-mcp\t64\n' >"$tmp/tools-ratchet.tsv"
out=$(PATH="$tmp/bin:$PATH" HARDEN_CC="$tmp/ok-asan-cc" BAYAN_EXE="$tmp/tools-bayan" HARDEN_SETARCH="$tmp/no-such-setarch" HARDEN_TOOLS_LSAN_RATCHET="$tmp/tools-ratchet.tsv" HARDEN_TOOLS_LSAN_MEASURED="$tmp/tools-measured.tsv" bash "$san" --tools 2>&1); rc=$?
[ $rc = 3 ] && grep -q '  leak tools/bayan-lsp: 64 bytes (ratchet 32)' <<<"$out"; check "--tools with ratchet fails exit 3 when a tool exceeds its row" $?
rm -f "$tmp/tools-leak" "$tmp/tools-ratchet.tsv"; : >"$tmp/tools-asan"
out=$(PATH="$tmp/bin:$PATH" HARDEN_CC="$tmp/ok-asan-cc" BAYAN_EXE="$tmp/tools-bayan" HARDEN_SETARCH="$tmp/no-such-setarch" HARDEN_TOOLS_LSAN_RATCHET="$tmp/tools-ratchet.tsv" HARDEN_TOOLS_LSAN_MEASURED="$tmp/tools-measured.tsv" bash "$san" --tools 2>&1); rc=$?
[ $rc = 3 ] && grep -q '  finding tools/bayan:' <<<"$out"; check "--tools fails exit 3 on an ASan finding even without a ratchet" $?
bash "$san" --tools --asan >/dev/null 2>&1; [ $? = 2 ]; check "--tools is not combined with another mode" $?

ci="$root/.github/workflows/ci.yml"
grep -q '^  leak-shapes-linux-x64:' "$ci"; check "ci.yml has leak-shapes-linux-x64 job" $?
grep -q 'sanitize\.sh --leak-shapes' "$ci"; check "ci.yml runs sanitize.sh --leak-shapes" $?
grep -q 'sanitize\.sh --tools' "$ci"; check "ci.yml runs sanitize.sh --tools" $?

echo "$pass passed, $failed failed"
[ $failed = 0 ]
