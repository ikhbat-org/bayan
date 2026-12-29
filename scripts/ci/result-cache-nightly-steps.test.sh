#!/usr/bin/env bash
# Runs the run: bodies of .github/workflows/result-cache-nightly.yml's verify and shadow steps as GitHub runs a `shell: bash`
# step (bash --noprofile --norc -eo pipefail), with a fake $BAYAN_EXE in a scratch directory under tmp/ (spec 020 T15). A tool
# that prints an UNDECLARED:/SOUNDNESS: line and a `bar` row and exits 1 must leave the row in the step's bar file and fail the
# step with 1; one that passes leaves an empty bar file and exit 0. Shadow gets the newest units.tsv less its skip rows, sees
# BAYAN_TEST_SHARD under a golden shard and none for the other parts, and with no units.tsv exits 1 when the record step ran (success or failure) and 0 when it did not.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
wf="${1:-$root/.github/workflows/result-cache-nightly.yml}"
fail() { echo "FAIL: $1" >&2; exit 1; }
# body <job> <step name>: the step's `run: |` block, unindented, with the matrix expressions a golden shard 2 job sees.
body() {
  awk -v j="  $1:" -v s="      - name: $2" '$0 == j {inj=1; next} inj && /^  [^ #]/ {exit}
    inj && $0 == s {ins=1; next} ins && /^      - name:/ {exit} ins && /^        run: \|$/ {inr=1; next}
    inr && /^          / {print substr($0, 11); next} inr {exit}' "$wf" | sed 's/\${{ matrix.shard }}/2/g'
}
t="$root/tmp/result-cache-nightly-steps-test"; rm -rf "$t"; mkdir -p "$t"
fake="$t/bayan"
cat > "$fake" <<'EOF'
#!/usr/bin/env bash
# a fake bayan: $FAKE_MODE bar prints an UNDECLARED: (or SOUNDNESS:) line and a bar row, exit 1; pass prints a line, exit 0
printf '%s\n' "$*" >> "$FAKE_LOG"; printf 'shard=%s\n' "${BAYAN_TEST_SHARD-unset}" >> "$FAKE_LOG"
case "$*" in (*" shadow "*) cp "${@: -2:1}" "$FAKE_LOG.units" ;; esac
if [ "$FAKE_MODE" = bar ]; then
  echo "UNDECLARED: golden docs/notes.md read"; echo "SOUNDNESS: golden 1f2e: the cache would have reused it and the run ended fail"
  printf 'bar\tgolden\tread docs/notes.md outside the declared inputs\n'; exit 1
elif [ "$FAKE_MODE" = suite ]; then
  echo "test: golden FAIL 1s (exit 1)"; exit 1
fi
echo "verify: every read declared"
EOF
chmod +x "$fake"
# run <dir> <job> <step> [VAR=value...]: the step body under bash -eo pipefail in <dir>; prints its exit code
run() {
  local d=$1 j=$2 s=$3; shift 3; mkdir -p "$d"; body "$j" "$s" > "$d/step.sh"
  [ -s "$d/step.sh" ] || fail "no run: body for $j / $s"
  (cd "$d" && env -u BAYAN_TEST_SHARD BAYAN_EXE="$fake" FAKE_LOG="$d/fake.log" RUNNER_TEMP="$d/runner" "$@" bash --noprofile --norc -eo pipefail step.sh > out.txt 2>&1) && echo 0 || echo $?
}
row=$'bar\tgolden\tread docs/notes.md outside the declared inputs'

rc=$(run "$t/g" verify-golden "Verify golden \${{ matrix.shard }}/4" FAKE_MODE=bar)
[ "$rc" = 1 ] || fail "verify golden with a bar row exited $rc, not 1: $(cat "$t/g/out.txt")"
[ "$(cat "$t/g/tmp/nightly/bar/golden-2.txt" 2>/dev/null)" = "$row" ] || fail "verify golden did not write its bar row to tmp/nightly/bar/golden-2.txt"
grep -q '^tracking	verify-golden-2	' "$t/g/tmp/nightly/status/verify-golden-2.tsv" || fail "verify golden did not record tracking status row"
grep -q -- '--shard 2/4' "$t/g/fake.log" || fail "verify golden did not pass --shard 2/4"
rc=$(run "$t/gs" verify-golden "Verify golden \${{ matrix.shard }}/4" FAKE_MODE=suite)
[ "$rc" = 1 ] || fail "verify golden with a suite failure exited $rc, not 1: $(cat "$t/gs/out.txt")"
grep -q '^suite	verify-golden-2	' "$t/gs/tmp/nightly/status/verify-golden-2.tsv" || fail "verify golden did not record suite status row"
rc=$(run "$t/gp" verify-golden "Verify golden \${{ matrix.shard }}/4" FAKE_MODE=pass)
[ "$rc" = 0 ] && [ ! -s "$t/gp/tmp/nightly/bar/golden-2.txt" ] && [ ! -e "$t/gp/tmp/nightly/status/verify-golden-2.tsv" ] || fail "verify golden that passed exited $rc or wrote a bar/status row"

rc=$(run "$t/o" verify-others "Verify bayan, parity, scripts, runtime" FAKE_MODE=bar)
[ "$rc" = 1 ] || fail "verify others with a bar row exited $rc, not 1: $(cat "$t/o/out.txt")"
[ "$(cat "$t/o/tmp/nightly/bar/bayan.txt" 2>/dev/null)" = "$row" ] || fail "verify others did not write its bar row to tmp/nightly/bar/bayan.txt"
grep -q '^tracking	verify-others/bayan	' "$t/o/tmp/nightly/status/verify-others.tsv" || fail "verify others did not record tracking status row"
[ ! -e "$t/o/tmp/nightly/parity.log" ] || fail "verify others went on after a part with a bar row"
rc=$(run "$t/os" verify-others "Verify bayan, parity, scripts, runtime" FAKE_MODE=suite)
[ "$rc" = 1 ] || fail "verify others with a suite failure exited $rc, not 1: $(cat "$t/os/out.txt")"
grep -q '^suite	verify-others/bayan	' "$t/os/tmp/nightly/status/verify-others.tsv" || fail "verify others did not record suite status row"
rc=$(run "$t/op" verify-others "Verify bayan, parity, scripts, runtime" FAKE_MODE=pass)
[ "$rc" = 0 ] && [ -e "$t/op/tmp/nightly/runtime.log" ] && [ ! -e "$t/op/tmp/nightly/status/verify-others.tsv" ] || fail "verify others that passed exited $rc or did not reach runtime"

mkdir -p "$t/s/tmp/test.aaaaaa"
printf 'golden\tfail\t3\t12\nbayan\tskip\t0\t0\nparity\tskip\t0\t0\n' > "$t/s/tmp/test.aaaaaa/units.tsv"
rc=$(run "$t/s" record "Shadow the copy" FAKE_MODE=bar RECORD=failure SHARD=2/4 SLICE=golden-2)
[ "$rc" = 1 ] || fail "shadow with a SOUNDNESS: line exited $rc, not 1: $(cat "$t/s/out.txt")"
[ "$(cat "$t/s/tmp/nightly/bar/shadow-golden-2.txt" 2>/dev/null)" = "$row" ] || fail "shadow did not write its bar row to tmp/nightly/bar/shadow-golden-2.txt"
grep -q '^tracking	shadow-golden-2	' "$t/s/tmp/nightly/status/shadow-golden-2.tsv" || fail "shadow did not record tracking status row"
[ "$(cat "$t/s/fake.log.units")" = $'golden\tfail\t3\t12' ] || fail "shadow was handed the skip rows: $(cat "$t/s/fake.log.units")"
grep -qx 'shard=2/4' "$t/s/fake.log" || fail "shadow under golden shard 2/4 did not see BAYAN_TEST_SHARD=2/4"
mkdir -p "$t/so/tmp/test.bbbbbb"; printf 'golden\tskip\t0\t0\nbayan\tfail\t9\t40\n' > "$t/so/tmp/test.bbbbbb/units.tsv"
rc=$(run "$t/so" record "Shadow the copy" FAKE_MODE=pass RECORD=success SHARD= SLICE=others)
[ "$rc" = 0 ] || fail "shadow that found nothing exited $rc: $(cat "$t/so/out.txt")"
grep -qx "shard=unset" "$t/so/fake.log" || fail "shadow for the other parts set a shard"
rc=$(run "$t/sn" record "Shadow the copy" FAKE_MODE=bar RECORD=success SHARD= SLICE=others)
[ "$rc" = 1 ] && grep -q 'left no tmp/test' "$t/sn/out.txt" && [ ! -e "$t/sn/fake.log" ] || fail "shadow with no units.tsv after record passed exited $rc or ran: $(cat "$t/sn/out.txt")"
rc=$(run "$t/sc" record "Shadow the copy" FAKE_MODE=bar RECORD=cancelled SHARD= SLICE=others)
[ "$rc" = 0 ] && grep -q 'nothing to compare' "$t/sc/out.txt" && [ ! -e "$t/sc/fake.log" ] || fail "shadow with no units.tsv after a cancelled record exited $rc or ran: $(cat "$t/sc/out.txt")"
rm -rf "$t"
echo "result-cache-nightly step tests passed"
