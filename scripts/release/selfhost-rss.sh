#!/usr/bin/env bash
# Measures peak RSS of a selfhost build of `src/driver` via scripts/release/peak-rss.sh and fails if it rises more than
# +20% above the per-OS baseline (docs/memory-leaks.md *Release gate*, Wave 2.2).
#   BAYAN_EXE=<driver> bash scripts/release/selfhost-rss.sh [--report]
# With `--report`: report-only mode (no baseline gate). Prints `<name> <exit> <peakKB>` for the selfhost build of
# `src/driver`, cold `$BAYAN_EXE check src/driver`, and any `SELFHOST_RSS_STAGES` driver builds (`stage1`, `stage2`, ...).
# Exits 0 unless a measured command failed (1) or `BAYAN_EXE` is unset (2).
# Overrides (for tests or tuning):
#   SELFHOST_RSS_BASELINE_KB  baseline peak RSS in KB (default: Linux 2700000, macOS 3300000, Windows 3600000)
#   SELFHOST_RSS_PCT          allowed percent above baseline (default: 20)
#   SELFHOST_RSS_PEAK_SCRIPT  path to peak-rss.sh (default: scripts/release/peak-rss.sh)
#   SELFHOST_RSS_STAGES       space-separated bootstrap stage driver paths for `--report`
set -euo pipefail

report=0
if [ "${1:-}" = "--report" ]; then
  report=1
  shift
fi

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root"
peak_sh="${SELFHOST_RSS_PEAK_SCRIPT:-$root/scripts/release/peak-rss.sh}"
bayan="${BAYAN_EXE:-}"
[ -n "$bayan" ] || { echo "selfhost-rss: BAYAN_EXE is not set" >&2; exit 2; }

os="$(uname -s)"
case "$os" in
  Linux) default_base=2700000 ;;
  Darwin) default_base=3300000 ;;
  MINGW*|MSYS*|CYGWIN*) default_base=3600000 ;;
  *) default_base=2000000 ;;
esac

base_kb="${SELFHOST_RSS_BASELINE_KB:-$default_base}"
pct="${SELFHOST_RSS_PCT:-20}"
cap_kb=$(( base_kb + (base_kb * pct + 99) / 100 ))

mkdir -p "$root/tmp/selfhost-rss"
work="$(mktemp -d "$root/tmp/selfhost-rss/run.XXXXXX")"
trap 'rm -rf "$work"' EXIT
res="$work/rss.txt"
out_bin="$work/bayan"
case "$os" in MINGW*|MSYS*|CYGWIN*) out_bin="$work/bayan.exe" ;; esac

if [ "$report" -eq 1 ]; then
  failed=0
  measure() {
    local name="$1"; shift
    local mres="$work/rss-${name}.txt"
    local mrc=0 mcode=0 mpeak=0
    set +e
    BAYAN_CACHE="$work/cache-${name}" sh "$peak_sh" "$mres" "$root" "$@"
    mrc=$?
    set -e
    if [ -s "$mres" ]; then
      read -r mcode mpeak < "$mres"
    else
      mcode="${mrc:-1}"
      mpeak=0
    fi
    echo "$name $mcode $mpeak"
    if [ "$mcode" != 0 ] || [ "$mrc" != 0 ]; then
      failed=1
    fi
  }

  measure selfhost "$bayan" build --mode safe --package src -o "$out_bin" src/driver
  measure check "$bayan" check --package src src/driver
  if [ -n "${SELFHOST_RSS_STAGES:-}" ]; then
    idx=0
    for stage_bin in $SELFHOST_RSS_STAGES; do
      idx=$((idx + 1))
      stage_out="$work/bayan-stage${idx}"
      case "$os" in MINGW*|MSYS*|CYGWIN*) stage_out="$work/bayan-stage${idx}.exe" ;; esac
      measure "stage${idx}" "$stage_bin" build --mode safe --package src -o "$stage_out" src/driver
    done
  fi
  exit "$failed"
fi

set +e
BAYAN_CACHE="$work/cache" sh "$peak_sh" "$res" "$root" "$bayan" build --mode safe --package src -o "$out_bin" src/driver
rc=$?
set -e

if [ ! -s "$res" ]; then
  echo "selfhost-rss: FAIL (no peak RSS result written; exit $rc)" >&2
  exit 1
fi
read -r code peak_kb < "$res"
echo "selfhost-rss: os=$os exit=$code peak=${peak_kb}KB baseline=${base_kb}KB cap=${cap_kb}KB (+${pct}%)"
if [ "$code" != 0 ] || [ "$rc" != 0 ]; then
  echo "selfhost-rss: FAIL (selfhost build exited $code)" >&2
  exit 1
fi
case "$peak_kb" in
  ''|*[!0-9]*) echo "selfhost-rss: FAIL (invalid peak '$peak_kb')" >&2; exit 1 ;;
esac
if [ "$peak_kb" -le 0 ]; then
  echo "selfhost-rss: FAIL (peak RSS was 0 KB)" >&2
  exit 1
fi
if [ "$peak_kb" -gt "$cap_kb" ]; then
  echo "selfhost-rss: FAIL (peak ${peak_kb}KB exceeded +${pct}% cap ${cap_kb}KB over baseline ${base_kb}KB)" >&2
  exit 1
fi
echo "selfhost-rss: PASS"
