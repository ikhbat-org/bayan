#!/bin/bash
# the delete loop must survive an empty list under set -u on macOS bash 3.2 (second run after a successful one)
d=$(cd "$(dirname "$0")" && pwd)
loop=$(grep -m1 'for b in .*del' "$d/023-github-stale-branches.sh") || { echo "FAIL: delete loop not found"; exit 1; }
out=$(/bin/bash -c "set -euo pipefail; del=(); ${loop%%; do*}; do echo \"\$b\"; done; echo done" 2>&1)
[ "$out" = "done" ] || { echo "FAIL: empty delete list: $out"; exit 1; }
out=$(/bin/bash -c "set -euo pipefail; del=(a b); ${loop%%; do*}; do echo \"\$b\"; done" 2>&1)
[ "$out" = "$(printf 'a\nb')" ] || { echo "FAIL: two-item delete list: $out"; exit 1; }
echo "ok"
