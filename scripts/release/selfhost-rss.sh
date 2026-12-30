#!/usr/bin/env bash
# Measures peak RSS of a selfhost build of `src/driver` via scripts/release/peak-rss.sh and fails if it rises more than
# +20% above the per-OS baseline (docs/memory-leaks.md *Release gate*, Wave 2.2).
#   BAYAN_EXE=<driver> bash scripts/release/selfhost-rss.sh
# Overrides (for tests or tuning):
#   SELFHOST_RSS_BASELINE_KB  baseline peak RSS in KB (default: Linux 1750000, macOS 1730000, Windows 2200000)
#   SELFHOST_RSS_PCT          allowed percent above baseline (default: 20)
#   SELFHOST_RSS_PEAK_SCRIPT  path to peak-rss.sh (default: scripts/release/peak-rss.sh)
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root"
peak_sh="${SELFHOST_RSS_PEAK_SCRIPT:-$root/scripts/release/peak-rss.sh}"
bayan="${BAYAN_EXE:-}"
[ -n "$bayan" ] || { echo "selfhost-rss: BAYAN_EXE is not set" >&2; exit 2; }

os="$(uname -s)"
case "$os" in
  Linux) default_base=1750000 ;;
  Darwin) default_base=1730000 ;;
  MINGW*|MSYS*|CYGWIN*) default_base=2200000 ;;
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
