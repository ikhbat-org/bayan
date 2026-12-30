#!/usr/bin/env bash
# Tests scripts/release/selfhost-rss.sh: pass under cap, fail above +20% cap, fail on 0 KB peak, fail on non-zero exit.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
s="$root/scripts/release/selfhost-rss.sh"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/selfhost-rss-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

cat > "$tmp/fake-bayan" <<'SH'
#!/bin/sh
exit 0
SH
chmod +x "$tmp/fake-bayan"

cat > "$tmp/fake-peak.sh" <<'SH'
#!/bin/sh
res="$1"
echo "${FAKE_EXIT:-0} ${FAKE_PEAK:-1000000}" > "$res"
exit "${FAKE_EXIT:-0}"
SH
chmod +x "$tmp/fake-peak.sh"

# Under +20% cap (baseline 1000000 -> cap 1200000): passes at 1200000.
out="$(BAYAN_EXE="$tmp/fake-bayan" SELFHOST_RSS_PEAK_SCRIPT="$tmp/fake-peak.sh" SELFHOST_RSS_BASELINE_KB=1000000 FAKE_PEAK=1200000 bash "$s" 2>&1)" \
  || fail "under-cap run failed: $out"
grep -q "selfhost-rss: PASS" <<<"$out" || fail "missing PASS line: $out"

# Over +20% cap (1200001 > 1200000): fails.
if out="$(BAYAN_EXE="$tmp/fake-bayan" SELFHOST_RSS_PEAK_SCRIPT="$tmp/fake-peak.sh" SELFHOST_RSS_BASELINE_KB=1000000 FAKE_PEAK=1200001 bash "$s" 2>&1)"; then
  fail "over-cap run exited 0: $out"
fi
grep -q "exceeded +20% cap" <<<"$out" || fail "over-cap error message wrong: $out"

# Peak 0 KB: fails.
if out="$(BAYAN_EXE="$tmp/fake-bayan" SELFHOST_RSS_PEAK_SCRIPT="$tmp/fake-peak.sh" SELFHOST_RSS_BASELINE_KB=1000000 FAKE_PEAK=0 bash "$s" 2>&1)"; then
  fail "0 KB peak exited 0: $out"
fi
grep -q "peak RSS was 0 KB" <<<"$out" || fail "0 KB message wrong: $out"

# Non-zero build exit: fails.
if out="$(BAYAN_EXE="$tmp/fake-bayan" SELFHOST_RSS_PEAK_SCRIPT="$tmp/fake-peak.sh" SELFHOST_RSS_BASELINE_KB=1000000 FAKE_EXIT=1 FAKE_PEAK=500000 bash "$s" 2>&1)"; then
  fail "non-zero build exit passed: $out"
fi

echo "selfhost-rss.test.sh: ok"
