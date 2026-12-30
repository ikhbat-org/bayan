#!/usr/bin/env bash
# Plan 006 W1: verifies `docs/security/runtime-libc-audit.md` against `runtime/libc-uses.txt`, `runtime/bayan-rt.h`,
# `runtime/bayan-rt.c`, and `.zig-version` (libc version pin, 0 `setlocale` calls, sentinel surface comments, and
# 100% coverage of `runtime/libc-uses.txt`).
# usage: bash scripts/ci/runtime-libc-audit.test.sh
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
export LC_ALL=C

audit="docs/security/runtime-libc-audit.md"
uses="runtime/libc-uses.txt"
rth="runtime/bayan-rt.h"
rtc="runtime/bayan-rt.c"

[ -f "$audit" ] || { echo "FAIL: missing $audit"; exit 1; }
[ -f "$uses" ] || { echo "FAIL: missing $uses"; exit 1; }

# 1. Zig / libc version pin check: recorded Zig pin in audit table must match `.zig-version`.
zig_pin="$(tr -d ' \t\r\n' < .zig-version)"
grep -qF "| Zig (\`zig cc\`) | \`$zig_pin\` |" "$audit" || {
  echo "FAIL: $audit Zig pin does not match .zig-version ($zig_pin); re-review musl/UCRT divergences and update $audit"
  exit 1
}

# 2. Zero `setlocale` calls in `runtime/bayan-rt.c` (Plan 006 W1 locale invariant).
if grep -qE '\bsetlocale\s*\(' "$rtc"; then
  echo "FAIL: setlocale() found in $rtc"
  exit 1
fi

# 3. Every sentinel-returning runtime declaration in `runtime/bayan-rt.h` names its Bayan surface in its comment.
check_surface() {
  local sym="$1"
  local pat="$2"
  local ctx
  ctx="$(grep -B3 -E "^int64_t ${sym}\(" "$rth" || true)"
  if [ -z "$ctx" ]; then
    echo "FAIL: $sym declaration not found in $rth"
    exit 1
  fi
  if ! printf '%s\n' "$ctx" | grep -qE "$pat"; then
    echo "FAIL: $sym comment in $rth does not name its Bayan surface ($pat)"
    exit 1
  fi
}
check_surface "byn_str_position" "position"
check_surface "byn_str_last_position" "lastPosition"
check_surface "byn_int_parse_at" "parse"
check_surface "byn_hex_decode" "Hex\.decode"
check_surface "byn_map_find" "Map\.tryGet"

# 4. 100% coverage of `runtime/libc-uses.txt` in section 6 of `docs/security/runtime-libc-audit.md`.
work="$root/tmp/runtime-libc-audit-check"
rm -rf "$work"
mkdir -p "$work"
trap 'rm -rf "$work"' EXIT

sort -u "$uses" | grep -v '^$' > "$work/uses.txt"
awk '/^## 6\./ { f = 1; next } f && /^\| `/ { split($0, a, "`"); print a[2] }' "$audit" | sort -u > "$work/audited.txt"

missing="$(comm -23 "$work/uses.txt" "$work/audited.txt")"
extra="$(comm -13 "$work/uses.txt" "$work/audited.txt")"
if [ -n "$missing" ]; then
  echo "FAIL: symbols in $uses missing from $audit:"
  printf '%s\n' "$missing"
  exit 1
fi
if [ -n "$extra" ]; then
  echo "FAIL: stale symbols in $audit not in $uses:"
  printf '%s\n' "$extra"
  exit 1
fi

count="$(wc -l < "$work/uses.txt" | tr -d ' ')"
echo "runtime-libc-audit: ok ($count symbols, zig $zig_pin, 0 setlocale, 5 sentinel surfaces)"
