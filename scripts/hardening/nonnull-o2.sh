#!/usr/bin/env bash
# Spec 032 R10: verify non-null pointer traps in emitted C survive C compiler optimization (`-O2`) under both
# `clang` and `gcc` in both `safe` and `fast` modes (no UB-based dead-code elimination of the NULL check).
# usage: BAYAN_EXE=<driver> bash scripts/hardening/nonnull-o2.sh [--require-both]
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
export LC_ALL=C

require_both=0
for arg in "$@"; do
  case "$arg" in
    (--require-both) require_both=1 ;;
    (*) echo "usage: nonnull-o2.sh [--require-both]" >&2; exit 2 ;;
  esac
done

bayan="${BAYAN_EXE:-}"
if [ -z "$bayan" ]; then
  bayan="$root/tmp/nonnull-o2-bayan"
  cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w bootstrap/bayan.c bootstrap/bayan-rt.c -lm -o "$bayan"
fi

compilers=()
if command -v clang >/dev/null 2>&1; then compilers+=(clang); fi
if command -v gcc >/dev/null 2>&1; then
  # On macOS, `gcc` is often an Apple clang shim; still test if genuine gcc or another compiler binary.
  if gcc --version 2>&1 | grep -qiE 'gcc|free software foundation'; then
    compilers+=(gcc)
  fi
fi
if [ "$require_both" -eq 1 ]; then
  if ! printf '%s\n' "${compilers[@]}" | grep -qx clang || ! printf '%s\n' "${compilers[@]}" | grep -qx gcc; then
    echo "FAIL: --require-both requires both clang and genuine gcc (found: ${compilers[*]:-none})" >&2
    exit 1
  fi
fi
if [ "${#compilers[@]}" -eq 0 ]; then
  echo "FAIL: neither clang nor gcc found" >&2
  exit 1
fi

cases=(
  "tests/cases/run/extern-c-null-trap.byn"
  "tests/cases/run/extern-c-layout-null-trap.byn"
  "tests/cases/run/extern-c-layout-pointer-null-trap.byn"
  "tests/cases/run/export-c-null-trap.byn"
)

work="$root/tmp/nonnull-o2"
rm -rf "$work"
mkdir -p "$work"
trap 'rm -rf "$work"' EXIT

passed=0
failed=0
for mode in safe fast; do
  for src in "${cases[@]}"; do
    name="$(basename "$src" .byn)"
    casedir="$work/case-${name}-${mode}"
    mkdir -p "$casedir"
    cp "$src" "$casedir/$name.byn"
    cfile="$work/${name}-${mode}.c"
    "$bayan" build --emit-c --mode "$mode" "$casedir/$name.byn" > "$cfile"
    # Verify the emitted C checks for NULL via BYN_UNLIKELY and does not attach __attribute__((nonnull)).
    if grep -qE '__attribute__\s*\(\(\s*nonnull' "$cfile"; then
      echo "FAIL: $name ($mode): emitted __attribute__((nonnull))" >&2
      failed=$((failed + 1))
      continue
    fi
    if ! grep -q "BYN_UNLIKELY(" "$cfile"; then
      echo "FAIL: $name ($mode): missing BYN_UNLIKELY NULL check in emitted C" >&2
      failed=$((failed + 1))
      continue
    fi
    for cc_bin in "${compilers[@]}"; do
      bin="$work/${name}-${mode}-${cc_bin}"
      "$cc_bin" -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w -I"$root/runtime" "$cfile" "$root/runtime/bayan-rt.c" -lm -o "$bin"
      set +e
      err="$("$bin" 2>&1 >/dev/null)"
      rc=$?
      set -e
      if [ "$rc" -eq 0 ]; then
        echo "FAIL: $name ($mode, $cc_bin -O2): exited 0 instead of trapping on NULL" >&2
        failed=$((failed + 1))
      elif ! printf '%s\n' "$err" | grep -q "C NULL"; then
        echo "FAIL: $name ($mode, $cc_bin -O2): unexpected stderr (rc=$rc): $err" >&2
        failed=$((failed + 1))
      else
        passed=$((passed + 1))
      fi
    done
  done
done

echo "nonnull-o2: $passed passed, $failed failed (compilers: ${compilers[*]})"
[ "$failed" -eq 0 ]
