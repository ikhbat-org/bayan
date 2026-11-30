#!/usr/bin/env bash
# Static checks of .github/workflows/result-cache-nightly.yml (spec 020 T15; a workflow cannot be run here): contents: read at
# the top and contents: write on the bar job alone; BAYAN_RESULT_CACHE never on, record only on the record step; the bar step
# runs scripts/ci/result-cache-bar.sh, whose commit names result-cache.tsv alone; every artifact kept 14 days; the triggers;
# the golden shards and result-record's --shard agree; record needs the verify jobs and runs after their failure; the store
# saved with actions/cache/save@v4 under if: always().
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
wf="${1:-$root/.github/workflows/result-cache-nightly.yml}"; bar="$root/scripts/ci/result-cache-bar.sh"
fail() { echo "FAIL: $1" >&2; exit 1; }
job() { awk -v j="  $1:" '$0 == j {f=1; next} f && /^  [^ #]/ {exit} f' "$wf"; }
code=$(grep -v '^ *#' "$wf")

awk '/^permissions:/{p=1; next} p&&/^[^ ]/{exit} p' "$wf" | grep -qx '  contents: read' || fail "the top-level permissions are not contents: read"
[ "$(awk '/^permissions:/{p=1; next} p&&/^[^ ]/{exit} p' "$wf" | grep -c .)" = 1 ] || fail "the top-level permissions grant more than contents: read"
writes=$(awk '/^  [a-z-]+:$/{j=$1} /contents: write/{print j}' "$wf")
[ "$writes" = "bar:" ] || fail "contents: write is on '$writes', not on the bar job alone"
! grep -qE 'BAYAN_RESULT_CACHE[=:] *.?on\b' <<< "$code" || fail "the workflow sets BAYAN_RESULT_CACHE to on"
[ "$(grep -cE 'BAYAN_RESULT_CACHE[=:] *.?record\b' <<< "$code")" = 1 ] || fail "BAYAN_RESULT_CACHE=record is not set exactly once"
job record | awk '/- name: Record the suite/{s=1} s' | grep -qE '^ +BAYAN_RESULT_CACHE: record$' || fail "record is not set on the record job's Record the suite step"
job bar | grep -q 'result-cache-bar.sh" tmp/bar-rows.txt origin dev' || fail "the bar job does not run result-cache-bar.sh on dev"
grep -qE '^lists=scripts/selfhost/result-cache.tsv$' "$bar" || fail "result-cache-bar.sh does not name result-cache.tsv"
[ "$(grep -cE '^[^#]*git (add|commit|rm|mv)\b' "$bar")" = 1 ] || fail "result-cache-bar.sh stages more than its one commit"
grep -qE '^[^#]*git commit -q -m .* -- "\$lists"' "$bar" || fail "result-cache-bar.sh does not commit the lists file alone"
grep -qE '^[^#]*git commit|git push|git add' <<< "$(job record; job verify-golden; job verify-others; job gate; job done)" && fail "a job other than bar commits or pushes"
ups=$(grep -c 'uses: actions/upload-artifact@' "$wf"); keeps=$(grep -cx '          retention-days: 14' "$wf")
[ "$ups" -gt 0 ] && [ "$ups" = "$keeps" ] && [ "$(grep -c 'retention-days:' "$wf")" = "$ups" ] || fail "$ups uploads, $keeps of them kept 14 days"
grep -qE "^    - cron: '[0-9]+ [0-9]+ \* \* \*'" "$wf" || fail "no nightly schedule"
! grep -qE "^    - cron: '0 3 " "$wf" || fail "the schedule collides with bench-nightly's 03:00"
grep -qx '  workflow_dispatch:' "$wf" || fail "no workflow_dispatch"
job gate | grep -q 'sha.txt' && job done | grep -q 'sha.txt' || fail "the gate does not compare dev's tip with the state the done job saves"
n=$(job verify-golden | sed -n 's/^        shard: \[\(.*\)\]$/\1/p' | tr -d ' ')
[ -n "$n" ] && [ "$n" = "$(seq 1 "$(tr , '\n' <<< "$n" | wc -l | tr -d ' ')" | paste -sd , -)" ] || fail "the golden shard matrix is not 1..N: '$n'"
count=$(tr , '\n' <<< "$n" | wc -l | tr -d ' ')
job verify-golden | grep -q -- "result-record.byn -- golden . --shard \${{ matrix.shard }}/$count " || fail "result-record does not get --shard i/$count"
for j in verify-golden verify-others record; do
  t=$(job "$j" | sed -n 's/^    timeout-minutes: \([0-9]*\)$/\1/p'); [ -n "$t" ] && [ "$t" -lt 360 ] || fail "$j's timeout-minutes '$t' is not under 6 h"
  job "$j" | grep -q 'tools/selfhost/result-canary.byn -- prove' || fail "$j does not prove the recorder"
  job "$j" | grep -q 'command -v strace ||' || fail "$j does not install strace when it is absent"
done
job record | grep -qx '    needs: \[gate, verify-golden, verify-others\]' || fail "record does not need the verify jobs"
job record | grep -qE '^    if: always\(\) ' || fail "record does not run after a verify failure"
steps=$(job record | sed -n 's/^      - name: //p' | paste -sd '|' -)
[ "$steps" = "Checkout dev|Install strace|Install zig|Build from the bootstrap|Restore the store|Prove the recorder|Copy the store|Record the suite|Shadow the copy|Save the store|Upload the bar rows|Upload the logs" ] || fail "the record job's steps are out of order: $steps"
job record | awk '/- name: Save the store/{s=1; next} s&&/- name:/{exit} s' > "${TMPDIR:-/tmp}/rcn.$$"
grep -qx '        if: always()' "${TMPDIR:-/tmp}/rcn.$$" && grep -q 'uses: actions/cache/save@v4' "${TMPDIR:-/tmp}/rcn.$$" || { rm -f "${TMPDIR:-/tmp}/rcn.$$"; fail "the store is not saved with actions/cache/save@v4 under if: always()"; }
rm -f "${TMPDIR:-/tmp}/rcn.$$"
job record | grep -q 'result-cache.byn -- shadow "$RUNNER_TEMP/store-snapshot"' || fail "shadow does not run on the copy"
for j in verify-golden verify-others record; do
  job "$j" | grep -qF "grep -qE '^(SOUNDNESS|UNDECLARED):'" || fail "$j does not fail on a SOUNDNESS: or UNDECLARED: line"
done
echo "result-cache-nightly workflow checks passed"
