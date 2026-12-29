#!/usr/bin/env bash
# Plan 062 Stage 0.4: seeded release gate for tools/fuzz/owner-fuzz.byn and tools/fuzz/region-gen.byn.
#
# Usage:
#   BAYAN_EXE=<stage-1 driver> bash scripts/hardening/fuzz-gate.sh [--seed <u64>] [--owner-count <n>] [--region-count <n>] [--out <dir>] [--dry-run]
#
# Runs three deterministic, fixed-seed campaigns against $BAYAN_EXE (default seed 7):
#   1. owner-fuzz:       tools/fuzz/owner-fuzz.byn (--seed <seed> --count <owner-count>, default 50) under ASan (and LSan on Linux)
#                        with the ownership verifier enabled; requires 0 findings and 0 harness failures.
#   2. region-gen:       tools/fuzz/region-gen-check.sh <bayan> <seed> <region-count> (default 200); checks byte-identical rerun
#                        and that every generated case produces only expected region diagnostics or passes cleanly.
#   3. region-gen-tasks: tools/fuzz/region-gen-check.sh <bayan> <seed> <region-count> --tasks; same check with task-escape functions.
#
# Run on a Linux test host under a memory cap (e.g. systemd-run --user --scope -p MemoryMax=4G), never on the working machine.
# Exit 0 when every campaign passes, 1 on any finding or unexpected diagnostic, 2 on usage or missing BAYAN_EXE. Bash 3.2 safe.
set -uo pipefail
# Spec 020 R13: a release gate never reuses cached test results.
export BAYAN_RESULT_CACHE=off
# Plan 033: ASan shadow overhead in owner-fuzz and region-gen-check exceeds the default 4 GiB cap.
export BAYAN_MAX_MEMORY=0

usage() {
  echo "usage: BAYAN_EXE=<driver> $0 [--seed <u64>] [--owner-count <n>] [--region-count <n>] [--out <dir>] [--dry-run]" >&2
  exit 2
}

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
seed="${FUZZ_GATE_SEED:-7}"
owner_count="${FUZZ_GATE_OWNER_COUNT:-50}"
region_count="${FUZZ_GATE_REGION_COUNT:-200}"
out="${FUZZ_GATE_OUT:-$root/tmp/hardening/fuzz-gate}"
dry=0

while [ $# -gt 0 ]; do
  case "$1" in
    (--seed) [ $# -ge 2 ] || usage; seed=$2; shift 2 ;;
    (--owner-count) [ $# -ge 2 ] || usage; owner_count=$2; shift 2 ;;
    (--region-count) [ $# -ge 2 ] || usage; region_count=$2; shift 2 ;;
    (--out) [ $# -ge 2 ] || usage; out=$2; shift 2 ;;
    (--dry-run) dry=1; shift ;;
    (*) usage ;;
  esac
done

case "$seed" in (''|*[!0-9]*) usage ;; esac
case "$owner_count" in (''|*[!0-9]*|0) usage ;; esac
case "$region_count" in (''|*[!0-9]*|0) usage ;; esac

if [ "$dry" -eq 1 ]; then
  bayan="${BAYAN_EXE:-<stage-1 driver>}"
  echo "owner-fuzz: BAYAN_EXE=$bayan $bayan run $root/tools/fuzz/owner-fuzz.byn -- --seed $seed --count $owner_count --out $out/owner-fuzz"
  echo "region-gen: bash $root/tools/fuzz/region-gen-check.sh $bayan $seed $region_count"
  echo "region-gen-tasks: bash $root/tools/fuzz/region-gen-check.sh $bayan $seed $region_count --tasks"
  exit 0
fi

[ -n "${BAYAN_EXE:-}" ] || { echo "fuzz-gate: BAYAN_EXE is unset" >&2; usage; }
case "$BAYAN_EXE" in (/*) ;; (*) BAYAN_EXE="$PWD/$BAYAN_EXE" ;; esac
[ -x "$BAYAN_EXE" ] || { echo "fuzz-gate: BAYAN_EXE ($BAYAN_EXE) is not executable" >&2; exit 2; }
export BAYAN_EXE

mkdir -p "$out/owner-fuzz" || exit 2
cd "$root" || exit 2

failed=()
run_step() {
  local name=$1; shift
  local rc=0
  echo "fuzz-gate: $name start"
  "$@" || rc=$?
  if [ "$rc" -eq 0 ]; then
    echo "fuzz-gate: $name PASS"
  else
    echo "fuzz-gate: $name FAIL (exit $rc)" >&2
    failed+=("$name")
  fi
}

run_step owner-fuzz "$BAYAN_EXE" run "$root/tools/fuzz/owner-fuzz.byn" -- --seed "$seed" --count "$owner_count" --out "$out/owner-fuzz"
run_step region-gen bash "$root/tools/fuzz/region-gen-check.sh" "$BAYAN_EXE" "$seed" "$region_count"
run_step region-gen-tasks bash "$root/tools/fuzz/region-gen-check.sh" "$BAYAN_EXE" "$seed" "$region_count" --tasks

if [ "${#failed[@]}" -gt 0 ]; then
  printf 'fuzz-gate: FAILED: %s\n' "${failed[@]}" >&2
  exit 1
fi
echo "fuzz-gate: PASS (seed=$seed owner=$owner_count region=$region_count tasks=$region_count)"
exit 0
