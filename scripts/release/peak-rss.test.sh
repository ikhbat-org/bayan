#!/usr/bin/env bash
# Tests scripts/release/peak-rss.sh: a process that allocates and exits before the first 10 ms sample still has its peak,
# and the command's stdout and exit code pass through.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
s="$root/scripts/release/peak-rss.sh"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/peak-rss-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

# (a) holds 50 MB in one string, then exits within a few samples
sh "$s" "$tmp/a" "$tmp" perl -e '$x = "a" x 52428800; print length($x), "\n"' > "$tmp/a.out" || fail "(a) exited nonzero"
read -r code kb < "$tmp/a"
[ "$code" = 0 ] || fail "(a) result exit $code"
[ "$kb" -ge 40000 ] || fail "(a) peak $kb KB, want >= 40000"

# (b) exit code and stdout pass through
rc=0; out=$(sh "$s" "$tmp/b" "$tmp" sh -c 'echo hi; exit 3') || rc=$?
[ "$rc" = 3 ] || fail "(b) script exit $rc, want 3"
[ "$out" = hi ] || fail "(b) stdout '$out', want hi"
read -r code kb < "$tmp/b"
[ "$code" = 3 ] && [ "$kb" -ge 0 ] || fail "(b) result '$code $kb'"
echo "peak-rss.test.sh: ok"
