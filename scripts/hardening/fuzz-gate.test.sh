#!/usr/bin/env bash
# Tests scripts/hardening/fuzz-gate.sh on a stub bayan driver (no compiler, no sanitizer).
# Verifies: missing BAYAN_EXE and bad args exit 2; --dry-run prints fixed seed and all three campaigns;
# a clean run invokes owner-fuzz.byn and region-gen-check.sh (region and --tasks) with BAYAN_RESULT_CACHE=off and exits 0;
# an owner-fuzz finding (exit 1) fails the gate naming owner-fuzz; a region-gen failure fails the gate naming region-gen.
# Bash 3.2 safe.
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
gate="$root/scripts/hardening/fuzz-gate.sh"
mkdir -p "$root/tmp"
work="$(mktemp -d "$root/tmp/fuzz-gate-test.XXXXXX")"
trap 'rm -rf "$work"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }

# 1. Usage / missing BAYAN_EXE
rc=0; (unset BAYAN_EXE; bash "$gate" >/dev/null 2>&1) || rc=$?
[ "$rc" -eq 2 ] || fail "missing BAYAN_EXE exited $rc, want 2"

rc=0; bash "$gate" --bogus >/dev/null 2>&1 || rc=$?
[ "$rc" -eq 2 ] || fail "unknown flag exited $rc, want 2"

rc=0; bash "$gate" --owner-count 0 >/dev/null 2>&1 || rc=$?
[ "$rc" -eq 2 ] || fail "--owner-count 0 exited $rc, want 2"

# 2. --dry-run prints fixed defaults and all three campaigns
dry="$(bash "$gate" --dry-run)" || fail "--dry-run failed"
grep -q 'owner-fuzz: .*tools/fuzz/owner-fuzz\.byn -- --seed 7 --count 50 ' <<<"$dry" || fail "--dry-run missing owner-fuzz defaults: $dry"
grep -q 'region-gen: bash .*tools/fuzz/region-gen-check\.sh .* 7 200$' <<<"$dry" || fail "--dry-run missing region-gen defaults: $dry"
grep -q 'region-gen-tasks: bash .*tools/fuzz/region-gen-check\.sh .* 7 200 --tasks$' <<<"$dry" || fail "--dry-run missing region-gen-tasks defaults: $dry"

# Stub bayan driver: handles `run <owner-fuzz.byn|region-gen.byn> -- ...` and `check main.byn`
mkdir -p "$work/bin"
cat > "$work/bin/bayan" <<'STUB'
#!/usr/bin/env bash
printf '%s | cache=%s | mem=%s\n' "$*" "${BAYAN_RESULT_CACHE:-}" "${BAYAN_MAX_MEMORY:-}" >> "$STUB_LOG"
if [ "$1" = run ]; then
  case "$2" in
    (*owner-fuzz.byn)
      exit "${STUB_OWNER_RC:-0}"
      ;;
    (*region-gen.byn)
      count=0; out=""; tasks=0
      shift 2
      while [ $# -gt 0 ]; do
        case "$1" in
          (--count) count=$2; shift 2 ;;
          (--out) out=$2; shift 2 ;;
          (--tasks) tasks=1; shift ;;
          (*) shift ;;
        esac
      done
      i=0
      while [ "$i" -lt "$count" ]; do
        d=$(printf '%s/case-%04d' "$out" "$i")
        mkdir -p "$d"
        echo "case $i tasks=$tasks" > "$d/main.byn"
        i=$((i + 1))
      done
      exit 0
      ;;
  esac
elif [ "$1" = check ]; then
  if [ "${STUB_REGION_FAIL:-0}" = 1 ]; then
    echo "error BYN2001: unexpected diagnostic" >&2
    exit 1
  fi
  exit 0
fi
exit 0
STUB
chmod +x "$work/bin/bayan"

# 3. Clean run exits 0 and runs all three campaigns with BAYAN_RESULT_CACHE=off
export STUB_LOG="$work/calls.log"
: > "$STUB_LOG"
out="$(BAYAN_EXE="$work/bin/bayan" BAYAN_RESULT_CACHE=on bash "$gate" --seed 11 --owner-count 3 --region-count 2 --out "$work/out" 2>&1)"
rc=$?
[ "$rc" -eq 0 ] || fail "clean run exited $rc: $out"
grep -q 'fuzz-gate: PASS (seed=11 owner=3 region=2 tasks=2)' <<<"$out" || fail "missing PASS line: $out"
grep -q "owner-fuzz.byn -- --seed 11 --count 3 --out $work/out/owner-fuzz | cache=off | mem=0" "$STUB_LOG" \
  || fail "owner-fuzz invocation mismatch: $(cat "$STUB_LOG")"
grep -q "region-gen.byn -- --family region --seed 11 --count 2 --out .*/tmp/fuzz/11 | cache=off | mem=0" "$STUB_LOG" \
  || fail "region-gen invocation mismatch: $(cat "$STUB_LOG")"
grep -q "region-gen.byn -- --family region --seed 11 --count 2 --out .*/tmp/fuzz/11-tasks --tasks | cache=off | mem=0" "$STUB_LOG" \
  || fail "region-gen-tasks invocation mismatch: $(cat "$STUB_LOG")"
rm -rf "$root/tmp/fuzz/11" "$root/tmp/fuzz/11-tasks"

# 4. owner-fuzz finding (exit 1) fails the gate and names owner-fuzz
: > "$STUB_LOG"
rc=0
out="$(STUB_OWNER_RC=1 BAYAN_EXE="$work/bin/bayan" bash "$gate" --seed 11 --owner-count 2 --region-count 1 --out "$work/out2" 2>&1)" || rc=$?
[ "$rc" -eq 1 ] || fail "owner-fuzz failure exited $rc, want 1: $out"
grep -q 'fuzz-gate: FAILED: owner-fuzz' <<<"$out" || fail "owner-fuzz not named in failure: $out"
rm -rf "$root/tmp/fuzz/11" "$root/tmp/fuzz/11-tasks"

# 5. region-gen unexpected diagnostic fails the gate and names region-gen
: > "$STUB_LOG"
rc=0
out="$(STUB_REGION_FAIL=1 BAYAN_EXE="$work/bin/bayan" bash "$gate" --seed 11 --owner-count 2 --region-count 1 --out "$work/out3" 2>&1)" || rc=$?
[ "$rc" -eq 1 ] || fail "region-gen failure exited $rc, want 1: $out"
grep -q 'fuzz-gate: FAILED: region-gen' <<<"$out" || fail "region-gen not named in failure: $out"
rm -rf "$root/tmp/fuzz/11" "$root/tmp/fuzz/11-tasks"

# 6. --only-shape-matrix runs shape-matrix unit tests and matrix with --safety-only
dry_s="$(bash "$gate" --only-shape-matrix --shape-only s1- --dry-run)" || fail "--only-shape-matrix --dry-run failed"
! grep -q 'owner-fuzz:' <<<"$dry_s" || fail "--only-shape-matrix should skip owner-fuzz: $dry_s"
grep -q 'shape-matrix-test: .*tools/fuzz/shape-matrix\.byn$' <<<"$dry_s" || fail "--only-shape-matrix missing test step: $dry_s"
grep -q 'shape-matrix: .*tools/fuzz/shape-matrix\.byn -- --safety-only --out .*/shape-matrix --only s1-$' <<<"$dry_s" \
  || fail "--only-shape-matrix missing run step: $dry_s"

: > "$STUB_LOG"
out="$(BAYAN_EXE="$work/bin/bayan" bash "$gate" --only-shape-matrix --shape-only q1439- --out "$work/out4" 2>&1)"
rc=$?
[ "$rc" -eq 0 ] || fail "--only-shape-matrix clean run exited $rc: $out"
grep -q 'fuzz-gate: PASS (shape-matrix=on only=q1439-)' <<<"$out" || fail "missing shape-matrix PASS line: $out"
grep -q "test .*tools/fuzz/shape-matrix.byn | cache=off | mem=0" "$STUB_LOG" || fail "shape-matrix test not invoked: $(cat "$STUB_LOG")"
grep -q "run .*tools/fuzz/shape-matrix.byn -- --safety-only --out $work/out4/shape-matrix --only q1439- | cache=off | mem=0" "$STUB_LOG" \
  || fail "shape-matrix run not invoked: $(cat "$STUB_LOG")"

echo "fuzz-gate.test: ok"
