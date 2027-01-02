#!/usr/bin/env bash
# Tests scripts/ci/release-gates-green-for-tree.sh against a fake gh and scratch git repos:
# argument validation, gh query shape, event/conclusion/tree filtering, identical-tree different-commit match,
# shallow fetch of a missing headSha from origin, and skipping unfetchable headShas.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
s="$root/scripts/ci/release-gates-green-for-tree.sh"
mkdir -p "$root/tmp"; t="$(mktemp -d "$root/tmp/release-gates-green-test.XXXXXX")"
trap 'rm -rf "$t"' EXIT
export GIT_CEILING_DIRECTORIES="$root/tmp" GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
fail() { echo "FAIL: $1" >&2; exit 1; }

mkdir -p "$t/bin"
cat > "$t/bin/gh" <<'EOG'
#!/usr/bin/env bash
printf '%s\n' "$*" >> "$FAKE_LOG"
if [ "${1:-}" = "run" ] && [ "${2:-}" = "view" ]; then
  default_jobs='{"jobs":[{"name":"memory-gate (ubuntu-24.04)","conclusion":"success"},{"name":"memory-gate (macos-15)","conclusion":"success"},{"name":"leak-check","conclusion":"success"},{"name":"filc","conclusion":"success"},{"name":"editor-gate / editor-gate","conclusion":"success"},{"name":"coverage / coverage","conclusion":"success"},{"name":"laws / laws-green","conclusion":"success"},{"name":"ddc / reexport","conclusion":"success"},{"name":"docs","conclusion":"success"}]}'
  printf '%s\n' "${FAKE_JOBS_JSON:-$default_jobs}"
else
  printf '%s\n' "$FAKE_JSON"
fi
EOG
chmod +x "$t/bin/gh"

# Build a bare origin with three commits:
# - base (tree A)
# - pr_tip (tree B, on branch release)
# - merge_commit (tree B, on main — different commit SHA, identical tree to pr_tip)
# - dispatch_commit (tree B, on branch dry — fetched shallowly when missing in a depth-1 clone)
git init -q --bare -b main "$t/origin.git"
git -C "$t/origin.git" config uploadpack.allowAnySHA1InWant true
git clone -q "$t/origin.git" "$t/src"
g() { git -C "$t/src" -c user.name=t -c user.email=t@t -c commit.gpgsign=false -c core.hooksPath=/dev/null "$@"; }
echo "v1" > "$t/src/VERSION"
g add VERSION && g commit -qm "base"
base_sha="$(g rev-parse HEAD)"
g checkout -q -b release
echo "v2" > "$t/src/VERSION"
g add VERSION && g commit -qm "release"
pr_sha="$(g rev-parse HEAD)"
target_tree="$(g rev-parse 'HEAD^{tree}')"
g checkout -q -b dry "$pr_sha"
g commit -q --allow-empty -m "dispatch commit with same tree"
dispatch_sha="$(g rev-parse HEAD)"
g checkout -q main
g merge -q --no-ff release -m "merge release"
main_sha="$(g rev-parse HEAD)"
[ "$(g rev-parse "$main_sha^{tree}")" = "$target_tree" ] || fail "setup: merge tree differs from pr_tip"
g push -q origin main release dry

# Shallow depth-1 clone of main alone: knows main_sha, does NOT have pr_sha or dispatch_sha locally.
git init -q "$t/work"
git -C "$t/work" remote add origin "$t/origin.git"
git -C "$t/work" fetch -q --depth=1 --no-tags origin "$main_sha"
git -C "$t/work" checkout -q --detach FETCH_HEAD
! git -C "$t/work" cat-file -e "$dispatch_sha^{commit}" 2>/dev/null || fail "setup: dispatch_sha already in shallow clone"

run_in() {
  local dir=$1; shift
  : > "$t/log"; rc=0
  (cd "$dir" && env PATH="$t/bin:$PATH" FAKE_LOG="$t/log" "$@" > "$t/out" 2>&1) || rc=$?
}

# Usage errors
run_in "$t/src" FAKE_JSON='[]' bash "$s"
[ "$rc" = 2 ] || fail "0 args exited $rc"
run_in "$t/src" FAKE_JSON='[]' bash "$s" a b
[ "$rc" = 2 ] || fail "2 args exited $rc"
run_in "$t/src" FAKE_JSON='[]' bash "$s" ""
[ "$rc" = 2 ] || fail "empty arg exited $rc"

# Empty run list fails with diagnostic and checks exact gh invocation
run_in "$t/src" FAKE_JSON='[]' bash "$s" "$target_tree"
[ "$rc" = 1 ] || fail "empty runs exited $rc"
grep -q "no green release.yml run (pull_request or workflow_dispatch) matches tree $target_tree" "$t/out" || fail "missing diagnostic: $(cat "$t/out")"
grep -qx 'run list --workflow release.yml --json databaseId,headSha,conclusion,event,url --limit 50' "$t/log" || fail "wrong gh query: $(cat "$t/log")"

# Refuses push event, non-success conclusions (failure, cancelled, empty, null), and wrong tree
bad_runs="[
  {\"databaseId\":1,\"headSha\":\"$main_sha\",\"conclusion\":\"success\",\"event\":\"push\",\"url\":\"https://example/1\"},
  {\"databaseId\":2,\"headSha\":\"$pr_sha\",\"conclusion\":\"failure\",\"event\":\"pull_request\",\"url\":\"https://example/2\"},
  {\"databaseId\":3,\"headSha\":\"$pr_sha\",\"conclusion\":\"cancelled\",\"event\":\"pull_request\",\"url\":\"https://example/3\"},
  {\"databaseId\":4,\"headSha\":\"$pr_sha\",\"conclusion\":\"\",\"event\":\"workflow_dispatch\",\"url\":\"https://example/4\"},
  {\"databaseId\":5,\"headSha\":\"$pr_sha\",\"conclusion\":null,\"event\":\"pull_request\",\"url\":\"https://example/5\"},
  {\"databaseId\":6,\"headSha\":\"$base_sha\",\"conclusion\":\"success\",\"event\":\"pull_request\",\"url\":\"https://example/6\"}
]"
run_in "$t/src" FAKE_JSON="$bad_runs" bash "$s" "$target_tree"
[ "$rc" = 1 ] || fail "non-qualifying runs exited $rc: $(cat "$t/out")"

# Accepts pull_request run whose headSha is a different commit with the identical tree
pr_runs="[{\"databaseId\":42,\"headSha\":\"$pr_sha\",\"conclusion\":\"success\",\"event\":\"pull_request\",\"url\":\"https://example/runs/42\"}]"
run_in "$t/src" FAKE_JSON="$pr_runs" bash "$s" "$target_tree"
[ "$rc" = 0 ] || fail "matching pull_request exited $rc: $(cat "$t/out")"
grep -qF "trusted run #42 (pull_request, sha ${pr_sha:0:10}, https://example/runs/42) matches tree $target_tree" "$t/out" \
  || fail "unexpected success output: $(cat "$t/out")"

# Refuses a green run where a required gate job (e.g. laws) was skipped
skipped_jobs='{"jobs":[{"name":"memory-gate (ubuntu-24.04)","conclusion":"success"},{"name":"leak-check","conclusion":"success"},{"name":"filc","conclusion":"success"},{"name":"editor-gate / editor-gate","conclusion":"success"},{"name":"coverage / coverage","conclusion":"success"},{"name":"laws / laws-green","conclusion":"skipped"},{"name":"ddc / reexport","conclusion":"success"},{"name":"docs","conclusion":"success"}]}'
run_in "$t/src" FAKE_JSON="$pr_runs" FAKE_JOBS_JSON="$skipped_jobs" bash "$s" "$target_tree"
[ "$rc" = 1 ] || fail "green run with skipped laws gate exited $rc: $(cat "$t/out")"

# Refuses a green run missing a required gate job (e.g. ddc)
missing_jobs='{"jobs":[{"name":"memory-gate (ubuntu-24.04)","conclusion":"success"},{"name":"leak-check","conclusion":"success"},{"name":"filc","conclusion":"success"},{"name":"editor-gate / editor-gate","conclusion":"success"},{"name":"coverage / coverage","conclusion":"success"},{"name":"laws / laws-green","conclusion":"success"},{"name":"docs","conclusion":"success"}]}'
run_in "$t/src" FAKE_JSON="$pr_runs" FAKE_JOBS_JSON="$missing_jobs" bash "$s" "$target_tree"
[ "$rc" = 1 ] || fail "green run missing ddc gate exited $rc: $(cat "$t/out")"

# Shallow clone fetches missing workflow_dispatch headSha from origin (after skipping an unfetchable earlier SHA)
dispatch_runs="[
  {\"databaseId\":98,\"headSha\":\"0000000000000000000000000000000000000000\",\"conclusion\":\"success\",\"event\":\"pull_request\",\"url\":\"https://example/98\"},
  {\"databaseId\":99,\"headSha\":\"$dispatch_sha\",\"conclusion\":\"success\",\"event\":\"workflow_dispatch\",\"url\":\"\"}
]"
run_in "$t/work" FAKE_JSON="$dispatch_runs" bash "$s" "$target_tree"
[ "$rc" = 0 ] || fail "shallow-fetched workflow_dispatch exited $rc: $(cat "$t/out")"
grep -qF "trusted run #99 (workflow_dispatch, sha ${dispatch_sha:0:10}) matches tree $target_tree" "$t/out" \
  || fail "unexpected shallow success output: $(cat "$t/out")"

echo "release-gates-green-for-tree tests passed"
