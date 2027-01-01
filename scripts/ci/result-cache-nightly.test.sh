#!/usr/bin/env bash
# Static checks of .github/workflows/result-cache-nightly.yml (spec 020 T15; a workflow cannot be run here): contents: read at
# the top, contents: write on the bar job and actions: write on the prune job and no other write scope or write-all;
# BAYAN_RESULT_CACHE never on, record only on the record step; the bar step runs scripts/ci/result-cache-bar.sh, whose commit
# names result-cache.tsv alone; every artifact kept 14 days; the triggers; the golden shards, result-record's --shard and the
# record slices agree; record needs the verify jobs and runs after their failure; each slice's store restored and saved under
# its own key, saved only after a record step that passed or failed, its size printed; prune keeps the newest caches; every
# `| tee` pipeline in a run step keeps its status with `|| rc=${PIPESTATUS[0]}` (bash -eo pipefail would end the step there);
# the verify and record jobs point a local dev at the checked-out commit right after the checkout (scripts/pinned-bayan.sh pins
# dev, and a part's environment keeps only result-cache.tsv's env rows, so PINNED_BAYAN_REF never reaches it) and set no PINNED_BAYAN_REF; each verify job frees disk and prints df -h / before and after the traced run.
# The test timeout (ci.yml's 300000) is in the env of every step that runs scripts/test.sh or result-record.byn; the record step keeps
# units.tsv (BAYAN_TEST_KEEP_UNITS=1) and shadow fails without one; the alert job needs every other job and files the issue.
# No pipefail: a check is `<extract> | grep -q …` or an awk that stops reading early, and the writer it leaves then dies of SIGPIPE
# (exit 141), which pipefail turned into a random failure on CI (2026-12-18); each check passes on its last command alone.
set -eu
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
wf="${1:-$root/.github/workflows/result-cache-nightly.yml}"; bar="$root/scripts/ci/result-cache-bar.sh"
fail() { echo "FAIL: $1" >&2; exit 1; }
job() { awk -v j="  $1:" '$0 == j {f=1; next} f && /^  [^ #]/ {exit} f' "$wf"; }
step() { job "$1" | awk -v s="      - name: $2" '$0 == s {f=1; next} f && /^      - name:/ {exit} f'; }
code=$(grep -v '^ *#' "$wf")

grep -qx '  contents: read' <<<"$(awk '/^permissions:/{p=1; next} p&&/^[^ ]/{exit} p' "$wf")" || fail "the top-level permissions are not contents: read"
[ "$(awk '/^permissions:/{p=1; next} p&&/^[^ ]/{exit} p' "$wf" | grep -c .)" = 1 ] || fail "the top-level permissions grant more than contents: read"
! grep -q 'write-all' <<< "$code" || fail "a permissions block is write-all"
writes=$(awk '/^  [a-z-]+:$/{j=$1} /^ *[a-z-]+: *write *$/{s=$1; print j s}' <<< "$code" | paste -sd ' ' -)
[ "$writes" = "prune:actions: bar:contents: bar:pull-requests: alert:issues:" ] || fail "the write scopes are '$writes', not contents and pull-requests: write on bar, actions: write on prune and issues: write on alert alone"
! grep -qE 'BAYAN_RESULT_CACHE[=:] *.?on\b' <<< "$code" || fail "the workflow sets BAYAN_RESULT_CACHE to on"
[ "$(grep -cE 'BAYAN_RESULT_CACHE[=:] *.?record\b' <<< "$code" || true)" = 1 ] || fail "BAYAN_RESULT_CACHE=record is not set exactly once"
grep -qE '^ +BAYAN_RESULT_CACHE: record$' <<<"$(step record "Record the suite")" || fail "record is not set on the record job's Record the suite step"
grep -q 'result-cache-bar.sh" tmp/bar-rows.txt origin dev' <<<"$(job bar)" || fail "the bar job does not run result-cache-bar.sh on dev"
! grep -qE 'x-access-token:[^ ]*@' <<<"$(job bar)" || fail "the bar job puts the token in the remote URL, so it stays in .git/config"
grep -q 'GIT_CONFIG_KEY_0=http[.]\$GITHUB_SERVER_URL/[.]extraheader' <<<"$(job bar)" || fail "the bar job does not pass the token as a URL-scoped extraheader through git's environment"
! grep -q 'GITHUB_ENV' <<<"$(grep -E 'extraheader|GIT_CONFIG_' <<< "$code")" || fail "a line writes extraheader or GIT_CONFIG_ to GITHUB_ENV"
[ "$(grep -c 'GIT_CONFIG_KEY_0=' <<< "$code" || true)" -gt 0 ] || fail "no extraheader key found, so the scope check saw nothing"
[ "$(grep -o 'http[^ "]*extraheader' <<< "$code" | grep -vc '^http[.]\$GITHUB_SERVER_URL/[.]extraheader$' || true)" = 0 ] || fail "an extraheader key in the workflow is not URL-scoped"
grep -qx '          GH_TOKEN: ${{ github.token }}' <<<"$(step bar "Commit the bar rows")" || fail "the Commit the bar rows step has no GH_TOKEN of its own"
grep -qE 'GIT_CONFIG_KEY_\$n=http[.]\$GITHUB_SERVER_URL/[.]extraheader' "$bar" || fail "result-cache-bar.sh does not set the URL-scoped extraheader itself"
grep -qE '^[^#]*gh pr create ([^#]* )?--base "\$branch" --head "\$pr"' "$bar" || fail "result-cache-bar.sh does not open a PR against the branch"
o1="$(step bar "Checkout dev")"; o2="$(step bar "Checkout dev")"; grep -q 'origin "\$TESTED"$' <<<"$o1" && grep -qx '          TESTED: ${{ needs.gate.outputs.sha }}' <<<"$o2" || fail "the bar job's checkout is not the tested commit the gate named"
! grep -q 'fetch.* dev$' <<<"$(step bar "Checkout dev")" || fail "the bar job's checkout is dev's tip, so result-cache-bar.sh runs from it"
grep -qE '^lists=scripts/selfhost/result-cache.tsv$' "$bar" || fail "result-cache-bar.sh does not name result-cache.tsv"
[ "$(grep -cE '^[^#]*git (add|commit|rm|mv)\b' "$bar" || true)" = 1 ] || fail "result-cache-bar.sh stages more than its one commit"
[ "$(grep -E '^[^#]*git push' "$bar" | grep -vc 'refs/heads/\$pr"' || true)" = 0 ] || fail "result-cache-bar.sh pushes to something other than its result-cache/bar branch"
grep -qE '^[^#]*git commit -q -m .* -- "\$lists"' "$bar" || fail "result-cache-bar.sh does not commit the lists file alone"
grep -qE '^[^#]*git commit|git push|git add' <<< "$(job compiler; job record; job verify-golden; job verify-others; job gate; job done; job prune)" && fail "a job other than bar commits or pushes"
ups=$(grep -c 'uses: actions/upload-artifact@' "$wf" || true); keeps=$(grep -cx '          retention-days: 14' "$wf" || true)
[ "$ups" -gt 0 ] && [ "$ups" = "$keeps" ] && [ "$(grep -c 'retention-days:' "$wf" || true)" = "$ups" ] || fail "$ups uploads, $keeps of them kept 14 days"
grep -qE "^    - cron: '[0-9]+ [0-9]+ \* \* \*'" "$wf" || fail "no nightly schedule"
! grep -qE "^    - cron: '0 3 " "$wf" || fail "the schedule collides with bench-nightly's 03:00"
grep -qx '  workflow_dispatch:' "$wf" || fail "no workflow_dispatch"
o1="$(job gate)"; o2="$(job done)"; grep -q 'sha.txt' <<<"$o1" && grep -q 'sha.txt' <<<"$o2" || fail "the gate does not compare dev's tip with the state the done job saves"

# Every `| tee` in a run step: under GitHub's `bash -eo pipefail` a failing command before it ends the step at that line, so
# the status must be taken with `|| rc=${PIPESTATUS[0]}` on the same line, or the step must have said `set +e` before it.
tees=$(awk '/^      - name:/{plus=0} /^ *set \+e/{plus=1} /\| *tee / && !/^ *#/ && !plus && !/\|\| rc=\$\{PIPESTATUS\[0\]\}$/ {print NR": "$0}' "$wf")
[ -z "$tees" ] || fail "a | tee pipeline ends its step on failure before its status is kept: $tees"

n=$(job verify-golden | sed -n 's/^        shard: \[\(.*\)\]$/\1/p' | tr -d ' ')
[ -n "$n" ] && [ "$n" = "$(seq 1 "$(tr , '\n' <<< "$n" | wc -l | tr -d ' ')" | paste -sd , -)" ] || fail "the golden shard matrix is not 1..N: '$n'"
count=$(tr , '\n' <<< "$n" | wc -l | tr -d ' ')
grep -q -- "result-record.byn -- golden . --shard \${{ matrix.shard }}/$count " <<<"$(job verify-golden)" || fail "result-record does not get --shard i/$count"
want=$(for i in $(seq 1 "$count"); do echo "- { slice: golden-$i, args: --only golden --shard $i/$count, shard: $i/$count }"; done
  echo "- { slice: others, args: --skip golden, shard: '' }")
[ "$(job record | sed -n 's/^          \(- { slice: .*\)$/\1/p')" = "$want" ] || fail "the record slices are not golden-1..$count with --only golden --shard i/$count and others with --skip golden"
grep -qF 'bash scripts/test.sh ${{ matrix.args }} ' <<<"$(step record "Record the suite")" || fail "the record step does not run the slice's arguments"
# Spec 039 R6-R7: single compiler job builds stage 1 once and shares nightly-stage1-linux-x64 with verify-* and record.
comp="$(job compiler)"
[ -n "$comp" ] || fail "result-cache-nightly.yml has no compiler job"
grep -qx '    needs: gate' <<<"$comp" || fail "compiler does not need gate"
grep -q 'name: nightly-stage1-linux-x64' <<<"$comp" || fail "compiler does not upload nightly-stage1-linux-x64"
grep -q 'bash scripts/bootstrap-build.sh' <<<"$comp" || fail "compiler does not build stage 1 with bootstrap-build.sh"
grep -q 'key: stage1-' <<<"$comp" && grep -q 'key: zig-' <<<"$comp" && grep -q 'key: zig-global-compiler-' <<<"$comp" \
  || fail "compiler lacks stage1/zig/zig-global caches"
grep -qE '^env	BAYAN_EXE	' "$root/scripts/selfhost/result-cache.tsv" || fail "result-cache.tsv lost env BAYAN_EXE row"
grep -qE '^input	tmp/bootstrap-build	' "$root/scripts/selfhost/result-cache.tsv" || fail "result-cache.tsv lost input tmp/bootstrap-build row"
for j in verify-golden verify-others record; do
  step "$j" "Checkout dev" | sed -n '/^ *git checkout -q --detach FETCH_HEAD$/,$p' | grep -qxE ' *git update-ref refs/heads/dev HEAD' || fail "$j does not point a local dev at the checkout right after it"
  t=$(job "$j" | sed -n 's/^    timeout-minutes: //p')
  for m in $(grep -oE '[0-9]+' <<< "$t"); do [ "$m" -lt 360 ] || fail "$j's timeout-minutes '$t' is not under 6 h"; done
  [ -n "$t" ] || fail "$j has no timeout-minutes"
  job "$j" | grep -q 'name: nightly-stage1-linux-x64' || fail "$j does not download nightly-stage1-linux-x64"
  job "$j" | grep -qF 'echo "BAYAN_EXE=$PWD/tmp/bootstrap-build/bayan-stage1" >> "$GITHUB_ENV"' || fail "$j does not unpack stage 1 into tmp/bootstrap-build/bayan-stage1"
  ! job "$j" | grep -q 'scripts/bootstrap-build.sh' || fail "$j still rebuilds stage 1 with bootstrap-build.sh"
  job "$j" | grep -q 'key: zig-' || fail "$j does not cache zig"
  job "$j" | grep -q 'tools/selfhost/result-canary.byn -- prove' || fail "$j does not prove the recorder"
  step "$j" "Strip PATH" | grep -qF 'zig_bin=$(command -v zig) && [ -n "$zig_bin" ] || exit 1; echo "PATH=/usr/local/bin:/usr/bin:/bin:$(dirname "$zig_bin")" >> "$GITHUB_ENV"' || fail "$j does not cut PATH to the system dirs and zig's (owner decision 2026-12-13)"
  job "$j" | awk '/- name: Install zig/{z=NR} /- name: Strip PATH/{s=NR} /- name: Prove the recorder/{p=NR} END{exit !(z && s>z && p>s)}' || fail "$j's Strip PATH step is not between Install zig and Prove the recorder"
  job "$j" | grep -q 'command -v strace ||' || fail "$j does not install strace when it is absent"
  job "$j" | grep -qF "grep -qE '^(SOUNDNESS|UNDECLARED):'" || fail "$j does not fail on a SOUNDNESS: or UNDECLARED: line"
done
! grep -q 'PINNED_BAYAN_REF' <<< "$code" || fail "the workflow sets PINNED_BAYAN_REF, which a part's environment drops"
grep -qx '    needs: \[gate, compiler, verify-golden, verify-others\]' <<<"$(job record)" || fail "record does not need gate, compiler and the verify jobs"
grep -qE '^    if: always\(\) ' <<<"$(job record)" || fail "record does not run after a verify failure"
grep -qF "needs.compiler.result == 'success'" <<<"$(job record)" || fail "record does not require compiler to succeed"
steps=$(job record | sed -n 's/^      - name: //p' | paste -sd '|' -)
[ "$steps" = "Checkout dev|Install strace|Cache zig|Install zig|Cache zig global|Download stage 1|Unpack stage 1|Restore the store|Strip PATH|Prove the recorder|Copy the store|Record the suite|Shadow the copy|Print the store size|Save the store|Upload the bar rows|Upload the failure status|Upload the logs" ] || fail "the record job's steps are out of order: $steps"
kept="        if: always() && (steps.record.outcome == 'success' || steps.record.outcome == 'failure')"
grep -qx '        id: record' <<<"$(step record "Record the suite")" || fail "the record step has no id: record"
o1="$(step record "Print the store size")"; o2="$(step record "Print the store size")"; grep -qxF "$kept" <<<"$o1" && grep -q 'du -sh "$BAYAN_RESULT_CACHE_DIR"' <<<"$o2" || fail "the store's size is not printed after a record step that ran"
grep -qxF "$kept" <<<"$(step record "Save the store")" || fail "the store is saved after a cancelled or timed-out record step, or never"
grep -q 'uses: actions/cache/save@v5' <<<"$(step record "Save the store")" || fail "the store is not saved with actions/cache/save@v5"
o1="$(step record "Save the store")"; o2="$(step record "Restore the store")"; grep -qF 'key: result-cache-nightly-store-${{ matrix.slice }}-${{ github.run_id }}-' <<<"$o1" && grep -qF 'restore-keys: result-cache-nightly-store-${{ matrix.slice }}-' <<<"$o2" || fail "a slice's store is not restored and saved under its own prefix"
grep -q 'result-cache.byn -- shadow "$RUNNER_TEMP/store-snapshot"' <<<"$(step record "Shadow the copy")" || fail "shadow does not run on the copy"
o1="$(job prune)"; o2="$(job prune)"; grep -qx '    needs: \[gate, record, done\]' <<<"$o1" && grep -qE '^    if: always\(\) ' <<<"$o2" || fail "prune does not run after every record slice and the state"
o1="$(job prune)"; o2="$(job prune)"; grep -q 'gh cache delete' <<<"$o1" && grep -qF '.[1:][]' <<<"$o2" || fail "prune does not delete all but the newest cache of each prefix"
[ "$(job prune | grep -c 'gh cache list ')" = "$(job prune | grep -c 'gh cache list .*--ref "\$GITHUB_REF"')" ] || fail "prune lists caches of every ref, so a run on one ref deletes another ref's caches"
for j in verify-golden verify-others; do
  step "$j" "Free disk space" | grep -q 'sudo rm -rf /usr/share/dotnet /usr/local/lib/android /opt/ghc' || fail "$j does not free disk first"
  job "$j" | awk '/result-record.byn --/{r=NR} /df -h \//{if (r) after=1; else before=1} END{exit !(before && after)}' || fail "$j does not print df -h / before and after the traced run"
done
# BAYAN_TEST_TIMEOUT_MS equals ci.yml's, and sits in the env of each step running scripts/test.sh or result-record.byn
ci="$root/.github/workflows/ci.yml"
cit=$(sed -n 's/^ *BAYAN_TEST_TIMEOUT_MS: *//p' "$ci" | sort -u)
[ "$cit" = 300000 ] || fail "ci.yml's BAYAN_TEST_TIMEOUT_MS is '$cit', not 300000"
for st in "verify-golden:Verify golden \${{ matrix.shard }}/4" "verify-others:Verify bayan, parity, scripts, runtime" "record:Record the suite"; do
  step "${st%%:*}" "${st#*:}" | grep -qx "          BAYAN_TEST_TIMEOUT_MS: $cit" || fail "${st%%:*} / ${st#*:} does not set BAYAN_TEST_TIMEOUT_MS: $cit"
done
# a part's environment keeps only result-cache.tsv's env rows (result-record.byn childEnv, test.sh scrubbed)
grep -qE '^env	BAYAN_TEST_TIMEOUT_MS	' "$root/scripts/selfhost/result-cache.tsv" || fail "result-cache.tsv has no env row for BAYAN_TEST_TIMEOUT_MS, so the scrub drops it"
runs=$(awk '/^      - name:/{n=$0} /scripts\/test.sh|result-record.byn --/ && !/^ *#/ {print n}' "$wf" | sort -u | wc -l | tr -d ' ')
[ "$runs" = 3 ] || fail "$runs steps run scripts/test.sh or result-record.byn, not the 3 whose env is checked"
grep -qx '          BAYAN_TEST_KEEP_UNITS: 1' <<<"$(step record "Record the suite")" || fail "the record step does not keep units.tsv (BAYAN_TEST_KEEP_UNITS: 1)"
o1="$(step record "Shadow the copy")"; o2="$(step record "Shadow the copy")"; grep -qx '          RECORD: ${{ steps.record.outcome }}' <<<"$o1" && grep -q 'exit 1 ;;' <<<"$o2" || fail "shadow does not fail on a missing units.tsv after record ran"
! grep -q 'every part passed, nothing to compare' <<<"$(step record "Shadow the copy")" || fail "shadow still exits 0 when every part passed"
# alert
a=$(job alert)
grep -qx "    needs: \[gate, compiler, verify-golden, verify-others, record, prune, bar, done\]" <<< "$a" || fail "alert does not need every other job"
others=$(awk '/^  [a-z-]+:$/{gsub(/[ :]/,""); print}' <<< "$(sed -n '/^jobs:/,$p' "$wf")" | grep -vx alert | sort | paste -sd ' ' -)
[ "$others" = "bar compiler done gate prune record verify-golden verify-others" ] || fail "the jobs are '$others': alert's needs list is stale"
grep -qxF "    if: always() && contains(needs.*.result, 'failure') && (github.event_name == 'schedule' || github.event_name == 'workflow_dispatch')" <<< "$a" || fail "alert's condition is wrong"
grep -qx '      issues: write' <<< "$a" && grep -qx '          GH_TOKEN: ${{ github.token }}' <<< "$a" || fail "alert lacks issues: write or GH_TOKEN"
grep -qF 'pattern: nightly-status-*' <<< "$a" || fail "alert does not download nightly-status-* artifacts"
grep -q 'scripts/ci/nightly-alert.sh "$GITHUB_WORKFLOW" "$RUN_URL" "$failed" --suite "$suite_failures" --tracking "$tracking_failures"' <<< "$a" || fail "alert does not pass separate --suite and --tracking buckets to nightly-alert.sh"
echo "result-cache-nightly workflow checks passed"
